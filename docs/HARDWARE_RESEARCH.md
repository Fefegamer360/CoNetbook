# Hardware & Compatibility Research — CoNetbook

## 1. Client Target: Exomate X355 Netbook

| Component | Specification | Key Constraints for CoNetbook |
|---|---|---|
| CPU | Intel Atom N455 (1 core / 2 threads, 1.66 GHz, 512 KB L2) | In-order execution (Pineview), SSE3 max (no AVX, no SSE4.1/4.2). Avoid lock contention and heavy multi-threading; keep decode+render on 1–2 lightweight threads. |
| Architecture | x86 (32-bit) | Compile with `-march=atom` or `-march=pentium4 -msse2 -mfpmath=sse` (safe across x86 Windows 7), static libgcc/libstdc++ to avoid missing DLLs. |
| RAM | 2 GB DDR3 | Keep client working set strictly under **64–96 MB** (target ~15–30 MB resident). Pre-allocate frame buffers; zero per-frame heap allocations. |
| GPU | Intel GMA 3150 (Pineview integrated) | **OpenGL 1.4** fixed-function only (no GLSL, no OpenGL 2.0+, no FBO guarantee, no NPOT guarantee on legacy drivers). Max texture size typically 2048x2048. |
| OS | Windows 7 x86 (32-bit, NT 6.1) | Define `_WIN32_WINNT 0x0601`. Use Winsock2, Win32 windowing, `opengl32`, `winmm` (WaveOut / `timeBeginPeriod(1)`). |
| Display | 1024x600 native LCD | Power-of-two texture allocation (`1024x1024` or `1024x512` scaled) with UV sub-rectangle `(0,0) -> (1024/1024, 600/1024)` for maximum GMA 3150 driver compatibility. |
| Storage | Slow HDD / eMMC | Zero disk I/O in hot path; portable single-folder distribution. |

### Intel GMA 3150 Graphics Capabilities
- **API Level**: Windows 7 Microsoft/Intel WDDM 1.1 driver exposes **OpenGL 1.4** (and Direct3D 9.0c / SM 2.0, though OpenGL 1.4 fixed-function is explicitly required here).
- **Power-of-Two (POT) Textures**: Legacy OpenGL 1.4 without `GL_ARB_texture_non_power_of_two` requires POT textures. For `1024x600`, we allocate a `1024x1024` texture and update only the active `1024x600` region via `glTexSubImage2D`.
- **Pixel Format**: `GL_RGBA` / `GL_RGB` with `GL_UNSIGNED_BYTE` (or `GL_BGRA_EXT` when detected at runtime). Avoid expensive CPU swizzles.
- **No Shaders**: All scaling uses fixed-function textured quad (`GL_QUADS`) with `GL_LINEAR` or `GL_NEAREST` filtering.
- **Runtime Detection**: `graphics::GlCapabilities` queries `GL_VERSION`, `GL_RENDERER`, `GL_VENDOR`, `GL_MAX_TEXTURE_SIZE`, and `GL_EXTENSIONS` at startup.

### DXVA / Hardware Video Decoding Investigation
- **GMA 3150** supports **MPEG-2 hardware acceleration (VLD/iDCT)** partially in some drivers via DXVA 1.0/2.0, and **does NOT** include hardware H.264/AVC decoding (unlike GMA X4500HD or Crystal HD).
- **Conclusion**: Never assume hardware decoding works. CoNetbook implements a modular `IVideoDecoder` interface with runtime fallback and explicit reporting. Until tested on the physical Exomate X355, DXVA is marked as *unavailable/unverified* in runtime status.

## 2. Host Target: Modern Desktop

| Component | Specification | Notes |
|---|---|---|
| CPU | AMD Ryzen 7 5700G (8c/16t) | Plenty of headroom for capture, encoding, audio, and networking. |
| RAM | 32 GB DDR4 | Ample memory for triple-buffered capture queues. |
| GPU | AMD Radeon Vega 8 | Supports DXGI/GDI capture and hardware H.264 (AMF) if an optional FFmpeg backend is enabled. |
| OS | Windows 11 64-bit | Target `_WIN32_WINNT 0x0601`+ compatible APIs. |
| Network | Wi-Fi 6 | Local LAN only; bind to private interfaces by default. |

## 3. Video Codec Evaluation

Because the Exomate X355 has a single-core Atom N455 without H.264 hardware decode, low **CPU decode complexity** is as important as bandwidth.

| Codec | CPU Decode (Atom N455) | Bandwidth @ 1024x600 30fps | Latency | Win7 x86 Deps | Status in CoNetbook |
|---|---|---|---|---|---|
| **Delta-RLE (CoNetbook FastFrame)** | Very Low (<1 ms/frame) | ~2–12 Mbps (scene-dependent) | Ultra-low (no B-frames) | **Zero external DLLs** | **Built-in default** (zero-dependency baseline & LAN-friendly) |
| **Raw RGB565 / RGB24** | Negligible (~0.1 ms/frame) | ~295 Mbps (RGB565 @ 30fps) | Ultra-low | Zero | Built-in diagnostic/benchmark codec |
| **MJPEG** | Low–Medium (2–6 ms/frame) | ~10–25 Mbps | Very low | Optional (libjpeg/FFmpeg) | Modular slot defined (`CodecId::MJPEG`) |
| **MPEG-2** | Low (1–4 ms/frame) | ~4–10 Mbps | Low (I/P only) | Optional (FFmpeg) | Modular slot defined (`CodecId::MPEG2`) |
| **H.264 (Baseline)** | Medium–High (5–15+ ms/frame) | ~1.5–5 Mbps | Low (zero-latency tune) | Optional (FFmpeg) | Modular slot defined (`CodecId::H264`) |

Our modular `codecs::IVideoEncoder` / `codecs::IVideoDecoder` architecture supports swapping in FFmpeg-backed MJPEG/MPEG-2/H.264 without changing networking or rendering code.

## 4. Audio Codec Evaluation

| Codec | CPU Cost | Bitrate | Latency | Status |
|---|---|---|---|---|
| **PCM16 (48/24 kHz stereo)** | Negligible | ~0.77–1.54 Mbps | Ultra-low (<5 ms) | **Built-in default** (zero deps, stable on Win7 WaveOut) |
| **IMA-ADPCM (4:1)** | Very Low | ~192–384 kbps | Ultra-low | **Built-in option** (ideal for Wi-Fi bandwidth reduction) |
| **Opus** | Low–Medium | 32–128 kbps | Low (5–20 ms) | Future optional backend |

## 5. Dependency Minimization Strategy

To guarantee zero DLL hell on Windows 7 x86 and fast, reproducible cross-compilation with MinGW-w64:
- Core binaries link **only** against standard Windows system libraries (`ws2_32`, `winmm`, `opengl32`, `gdi32`, `user32`, `comctl32`).
- C++ runtime is statically linked (`-static -static-libgcc -static-libstdc++`) on MinGW builds.
- No modern VC++ redistributable, .NET Framework, DirectX 11, or Vulkan runtime required.
