# CoNetbook Architecture

## 1. Overview

CoNetbook consists of three layers:

1. **CoNetbook Protocol** (`protocol/`): Fixed-header binary wire protocol over UDP (video/audio/input/telemetry) with reliable control messages (ack/retry) and PIN-based challenge/response pairing.
2. **CoNetbook Host** (`host/`): Windows 11 x64 application (also builds on Linux for automated testing) that captures frames/audio, encodes them, streams over LAN, injects received keyboard/mouse events, and hosts a lightweight Win32 UI.
3. **CoNetbook Client** (`client/`): Windows 7 x86 application (also builds on Linux for automated testing) that connects over LAN, decodes frames with minimal allocations, renders via **OpenGL 1.4 fixed-function** using power-of-two textures, plays low-latency stereo audio via **WaveOut**, forwards input events safely, and displays a lightweight performance overlay.

```mermaid
flowchart LR
    subgraph Host["CoNetbook Host (Win11 x64)"]
        CAP["Screen Capture"] --> ENC["Video Encoder"]
        ACAP["Audio Capture"] --> AENC["Audio Encoder"]
        ENC --> NET_H["UDP Transport + Control"]
        AENC --> NET_H
        NET_H --> INJ["Input Injector"]
    end

    subgraph Client["CoNetbook Client (Win7 x86 / Atom N455)"]
        NET_C["UDP Transport + Control"] --> DEC["Video Decoder"]
        DEC --> GL["OpenGL 1.4 Renderer (POT Texture)"]
        NET_C --> ADEC["Audio Decoder"]
        ADEC --> WO["WinMM WaveOut"]
        WIN["Win32 Input"] --> NET_C
    end

    NET_H <-->|"LAN (UDP Video/Audio/Input + Pairing)"| NET_C
```

## 2. Wire Protocol (`protocol/Protocol.h`)

All multi-byte integers are **little-endian** (matching both x86 and x64 natively with zero byte-swapping overhead).

### Packet Header (16 bytes)

| Offset | Size | Field | Description |
|---|---|---|---|
| 0 | 2 | `magic` | `0x434E` (`"CN"`) |
| 2 | 1 | `version` | Protocol version (`1`) |
| 3 | 1 | `type` | `PacketType` enum |
| 4 | 4 | `sequence` | Monotonic packet sequence number |
| 8 | 4 | `timestampMs` | Sender timestamp in milliseconds |
| 12 | 2 | `payloadSize` | Payload bytes following header (<= 1400) |
| 14 | 2 | `flags` | Control flags (`FLAG_RELIABLE`, `FLAG_KEYFRAME`, `FLAG_ACK_REQ`) |

### Packet Types
- `PAIR_REQUEST` / `PAIR_RESPONSE`: PIN/token handshake (prevents unauthorized LAN connections).
- `HELLO` / `HELLO_ACK`: Negotiate resolution, FPS target, video codec, audio codec, bitrate.
- `CONTROL_ACK`: Reliable acknowledgment for control messages.
- `PING` / `PONG`: Round-trip time (RTT) measurement and keepalive.
- `VIDEO_CHUNK`: Fragmented video frame (`frameId`, `chunkIndex`, `chunkCount`, `codecId`, `width`, `height`, `isKeyframe`).
- `VIDEO_KEYFRAME_REQ`: Request immediate I-frame after packet loss or reconnect.
- `AUDIO_FRAME`: Audio packet (`codecId`, `sampleRate`, `channels`, `frameSamples`).
- `INPUT_EVENT`: Keyboard, mouse move, button, wheel, or `INPUT_RELEASE_ALL`.
- `STATS_REPORT`: Periodic bitrate/loss/FPS telemetry.
- `DISCONNECT`: Clean shutdown (triggers key-release safety on Host).

## 3. Single-Core Friendly Design (Atom N455)

- **No thread explosion**: Client runs a single main loop (network poll -> decode -> OpenGL render -> input pump) with a tiny sleep/yield only when ahead of frame pacing target (`timeBeginPeriod(1)` on Windows).
- **Zero per-frame heap allocation**: `FrameBuffer` and `PacketReassembler` reuse pre-allocated contiguous vectors.
- **Stuck-key prevention**: Client tracks pressed virtual keys; on disconnect, focus loss, or timeout, `ReleaseAll` is sent and Host also automatically releases all held keys if no heartbeat arrives within 1500 ms.
- **Dynamic adaptation**: If packet loss exceeds 5% or decode time exceeds budget, Client requests lower bitrate/FPS (60 -> 30 FPS) or keyframe recovery.

## 4. OpenGL 1.4 Renderer (`graphics/`)

- Uses `glMatrixMode(GL_PROJECTION)` / `glOrtho` / `GL_MODELVIEW`.
- Allocates power-of-two texture (`1024x1024` for `1024x600`).
- Uploads via `glTexSubImage2D`.
- Renders a single textured `GL_QUADS` primitive with fixed-function pipeline.
- Renders a lightweight bitmap-font performance overlay directly using GL quads/lines (no FreeType dependency, negligible CPU overhead).

## 5. Module Layout

```
CoNetbook/
  shared/      - Platform abstractions, logging, config, ring buffer, timing
  protocol/    - Wire header, packet types, serialization, pairing token check
  networking/  - Cross-platform UDP socket, packet reassembler, RTT/loss tracker
  codecs/      - Modular IVideoEncoder/IVideoDecoder (Raw, Delta-RLE), IAudioCodec (PCM16, IMA-ADPCM)
  audio/       - Cross-platform stereo audio player (WinMM WaveOut on Windows, stub on Linux)
  input/       - Input event model & stuck-key state tracker
  graphics/    - OpenGL 1.4 capability detection & POT texture renderer + overlay
  host/        - CoNetbook Host (CLI + Win32 UI + GDI capture + input injection)
  client/      - CoNetbook Client (CLI + Win32/OpenGL 1.4 window + WaveOut)
  tests/       - Automated unit & integration tests (loopback streaming, packet loss, codecs, input)
  scripts/     - Build and packaging scripts
  docs/        - Hardware research, architecture, compatibility checklist, user guide, devlog
```
