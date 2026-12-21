# CoNetbook

Low-latency game streaming for legacy netbooks — specifically engineered for the **Exomate X355** (Intel Atom N455, 2 GB RAM, Intel GMA 3150, **OpenGL 1.4**, Windows 7 x86).

## Key Features
- **OpenGL 1.4 Fixed-Function Renderer**: Zero shaders, power-of-two (`1024x1024`) texture allocation for `1024x600`, runtime capability detection, lightweight Aero-inspired status overlay.
- **Zero-Dependency Core**: Compiles with standard system libraries only (`ws2_32`, `winmm`, `opengl32`, `gdi32`, `user32`). Static MinGW-w64 runtime avoids DLL issues on Windows 7.
- **Custom Low-Latency UDP Protocol**: Binary little-endian header, PIN-based pairing, RTT ping/pong, packet reassembly with out-of-order & duplicate handling.
- **Modular Codecs**:
  - Video: `DeltaRLE` (FastFrame, sub-millisecond decode, default) and `RawRGB24` (benchmark baseline); modular slots for MJPEG / MPEG-2 / H.264.
  - Audio: `IMA-ADPCM` (4:1 compression, default) and `PCM16` stereo via WinMM `waveOut`.
- **Stuck-Key Prevention**: Tracks held keys/buttons; releases all on focus loss, disconnect, or >1.5 s heartbeat timeout.

## Quick Start (Build & Test on Linux)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

## Cross-Compile for Windows (Host x64 & Client x86)
```bash
sudo apt-get install gcc-mingw-w64-i686 g++-mingw-w64-i686 gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64
chmod +x scripts/build_windows.sh
./scripts/build_windows.sh
```
Output:
- `dist/win11-x64-host/CoNetbookHost.exe`
- `dist/win7-x86-client/CoNetbookClient.exe`

## Usage
**Host (Windows 11 desktop):**
```cmd
CoNetbookHost.exe --port 47800 --pin 123456 --fps 30
```
**Client (Windows 7 x86 netbook):**
```cmd
CoNetbookClient.exe --host 192.168.1.100 --port 47800 --pin 123456
```

## Documentation
- [Hardware Research](docs/HARDWARE_RESEARCH.md)
- [Architecture & Protocol](docs/ARCHITECTURE.md)
- [Exomate X355 Compatibility Checklist](docs/COMPATIBILITY_CHECKLIST.md)
- [Development Log](docs/DEVLOG.md)
