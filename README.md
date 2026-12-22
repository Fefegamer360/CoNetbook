# CoNetbook

Low-latency game streaming for legacy netbooks — targeting the Exomate X355 (Intel Atom N455, 2 GB RAM, Intel GMA 3150, Windows 7 x86).

## Beta GUI launcher

Run the matching `CoNetbookLauncher-x64.exe` or `CoNetbookLauncher-x86.exe` from the same folder as the Host or Client executable. The launcher provides:
- Host / Client mode selection.
- Host IP, pairing PIN and UDP port.
- Client renderer selection: **OpenGL 1.4**, **DirectX 9 (fixed-function)**, or **Software GDI**.
- Performance overlay toggle.

**Renderer details:** OpenGL uses the fixed-function OpenGL 1.4 backend; DirectX uses Direct3D 9 fixed-function rendering; Software GDI is a compatibility fallback and may be slower on the Atom N455. Direct3D 9 is included as an optional Windows backend and should be tested on the target Intel GMA 3150 driver before choosing it as the default.

## Beta downloads

GitHub Actions builds and publishes the Windows executables individually (no ZIP packaging) for beta tags matching `v*-beta*`. The build artifacts include:
- `CoNetbookHost.exe` — Windows x64 host.
- `CoNetbookClient.exe` — Windows x86 client.
- `CoNetbookLauncher-x64.exe` — 64-bit launcher.
- `CoNetbookLauncher-x86.exe` — 32-bit launcher.

See [GitHub Releases](https://github.com/Fefegamer360/CoNetbook/releases).

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

See `docs/` for architecture and compatibility research.
