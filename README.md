# CoNetbook

Low-latency game streaming for legacy netbooks — targeting the Exomate X355 (Intel Atom N455, 2 GB RAM, Intel GMA 3150, Windows 7 x86).

## Beta GUI launcher

Run the matching `CoNetbookLauncher-x64.exe` or `CoNetbookLauncher-x86.exe` from the same folder as the Host or Client executable. The launcher provides:
- Host / Client mode selection.
- Host IP, pairing PIN and UDP port.
- Client renderer selection: **OpenGL 1.4** or **Software GDI**.
- Performance overlay toggle.

**Renderer availability:** DirectX is intentionally not listed because this repository does not yet contain a DirectX renderer. The selector exposes only implemented backends. OpenGL uses the existing fixed-function OpenGL 1.4 renderer; Software GDI is a compatibility fallback and may be slower on the Atom N455.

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
