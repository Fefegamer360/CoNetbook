# Exomate X355 Hardware Compatibility Checklist

Use this checklist when validating CoNetbook on the physical Exomate X355 netbook.

> **Important**: Automated tests performed during development ran on a Linux x86_64 host (headless loopback). Hardware tests below MUST be marked PASS/FAIL on actual Exomate X355 hardware.

## Target System
- Model: Exomate X355
- CPU: Intel Atom N455 (1C/2T, 1.66 GHz, SSE3)
- RAM: 2 GB
- GPU: Intel GMA 3150
- OS: Windows 7 x86 (32-bit)
- Display: 1024x600

## Checklist

- [ ] `CoNetbookClient.exe` launches on Windows 7 x86 with no missing DLL errors.
- [ ] Runtime OpenGL capability detection logs `GL_VENDOR`, `GL_RENDERER`, `GL_VERSION` (`>= 1.4` or graceful 1.1 fixed-function fallback).
- [ ] `1024x1024` power-of-two texture uploads cleanly via `glTexSubImage2D`.
- [ ] Video displays correctly at native `1024x600` without aspect ratio distortion or black screen.
- [ ] Frame rate reaches target 30 FPS (test 60 FPS if CPU headroom permits).
- [ ] Audio plays cleanly via WinMM `waveOut` with minimal buffering / no severe crackling.
- [ ] Keyboard input (including held keys like `W`/`A`/`S`/`D`) forwards responsively.
- [ ] Mouse clicks and wheel forward responsively.
- [ ] Closing window / Alt-Tab / disconnecting triggers `ReleaseAll` with **zero stuck keys**.
- [ ] Memory usage remains under 64 MB resident during a 30-minute session.
- [ ] CPU usage and frame decode time measured on Atom N455.
- [ ] DXVA status verified on GMA 3150 driver (expected: MPEG-2 only or unavailable; H.264 unavailable).
