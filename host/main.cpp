#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "../codecs/AudioCodec.h"
#include "../codecs/VideoCodec.h"
#include "../input/InputTracker.h"
#include "../networking/UdpSocket.h"
#include "../protocol/Protocol.h"
#include "../shared/Timing.h"

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <mmsystem.h>
#endif

using namespace conetbook;

static void generateTestPattern(std::vector<uint8_t>& rgb, uint16_t w, uint16_t h, uint32_t frameIdx) {
    rgb.resize(static_cast<size_t>(w) * h * 3);
    // Win7 Aero-inspired cyan/blue gradient with a moving block for Delta-RLE benchmarking
    uint32_t bx = (frameIdx * 12) % (w > 120 ? (w - 120) : 1);
    uint32_t by = (frameIdx * 6) % (h > 80 ? (h - 80) : 1);
    for (uint16_t y = 0; y < h; ++y) {
        uint8_t bgG = static_cast<uint8_t>(25 + (y * 65) / (h ? h : 1));
        uint8_t bgB = static_cast<uint8_t>(60 + (y * 120) / (h ? h : 1));
        for (uint16_t x = 0; x < w; ++x) {
            size_t off = (static_cast<size_t>(y) * w + x) * 3;
            if (x >= bx && x < bx + 120 && y >= by && y < by + 80) {
                rgb[off] = 40;
                rgb[off + 1] = 220;
                rgb[off + 2] = 255;
            } else {
                rgb[off] = 10;
                rgb[off + 1] = bgG;
                rgb[off + 2] = bgB;
            }
        }
    }
}

#ifdef _WIN32
static bool captureScreenGdi(std::vector<uint8_t>& rgb, uint16_t targetW, uint16_t targetH) {
    HDC hScreen = GetDC(nullptr);
    if (!hScreen) return false;
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    HDC hMem = CreateCompatibleDC(hScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hScreen, targetW, targetH);
    HGDIOBJ oldObj = SelectObject(hMem, hBmp);

    SetStretchBltMode(hMem, COLORONCOLOR);
    StretchBlt(hMem, 0, 0, targetW, targetH, hScreen, 0, 0, screenW, screenH, SRCCOPY);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = targetW;
    bmi.bmiHeader.biHeight = -static_cast<LONG>(targetH); // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    rgb.resize(static_cast<size_t>(targetW) * targetH * 3);
    int lines = GetDIBits(hMem, hBmp, 0, targetH, rgb.data(), &bmi, DIB_RGB_COLORS);

    SelectObject(hMem, oldObj);
    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);

    if (lines != targetH) return false;
    // Convert BGR -> RGB in place
    size_t pxCount = static_cast<size_t>(targetW) * targetH;
    for (size_t i = 0; i < pxCount; ++i) {
        std::swap(rgb[i * 3], rgb[i * 3 + 2]);
    }
    return true;
}

static void injectInputWindows(const protocol::InputEventPayload& ev, input::InputStateTracker& tracker) {
    INPUT inp{};
    switch (ev.eventType) {
        case protocol::INPUT_KEY_DOWN:
            inp.type = INPUT_KEYBOARD;
            inp.ki.wVk = static_cast<WORD>(ev.keyCode);
            SendInput(1, &inp, sizeof(INPUT));
            tracker.onKeyDown(ev.keyCode);
            break;
        case protocol::INPUT_KEY_UP:
            inp.type = INPUT_KEYBOARD;
            inp.ki.wVk = static_cast<WORD>(ev.keyCode);
            inp.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &inp, sizeof(INPUT));
            tracker.onKeyUp(ev.keyCode);
            break;
        case protocol::INPUT_MOUSE_MOVE:
            inp.type = INPUT_MOUSE;
            inp.mi.dx = static_cast<LONG>(ev.x) * 2;
            inp.mi.dy = static_cast<LONG>(ev.y) * 2;
            inp.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
            SendInput(1, &inp, sizeof(INPUT));
            break;
        case protocol::INPUT_MOUSE_DOWN:
            inp.type = INPUT_MOUSE;
            inp.mi.dwFlags = (ev.button == 2) ? MOUSEEVENTF_RIGHTDOWN :
                             (ev.button == 3) ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_LEFTDOWN;
            SendInput(1, &inp, sizeof(INPUT));
            tracker.onMouseDown(ev.button);
            break;
        case protocol::INPUT_MOUSE_UP:
            inp.type = INPUT_MOUSE;
            inp.mi.dwFlags = (ev.button == 2) ? MOUSEEVENTF_RIGHTUP :
                             (ev.button == 3) ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_LEFTUP;
            SendInput(1, &inp, sizeof(INPUT));
            tracker.onMouseUp(ev.button);
            break;
        case protocol::INPUT_MOUSE_WHEEL:
            inp.type = INPUT_MOUSE;
            inp.mi.mouseData = static_cast<DWORD>(ev.wheelDelta);
            inp.mi.dwFlags = MOUSEEVENTF_WHEEL;
            SendInput(1, &inp, sizeof(INPUT));
            break;
        case protocol::INPUT_RELEASE_ALL: {
            auto releases = tracker.releaseAll();
            for (const auto& r : releases) {
                injectInputWindows(r, tracker);
            }
            break;
        }
        default:
            break;
    }
}
#endif

static void printUsage() {
    std::cout << "CoNetbook Host (v1.0)\n"
              << "Usage: CoNetbookHost [options]\n"
              << "  --port <num>      UDP port (default 47800)\n"
              << "  --pin <str>       Pairing PIN (default 123456)\n"
              << "  --fps <num>       Target FPS (default 30)\n"
              << "  --width <num>     Stream width (default 1024)\n"
              << "  --height <num>    Stream height (default 600)\n"
              << "  --codec <0|1>     0=RawRGB24, 1=DeltaRLE (default 1)\n"
              << "  --test-pattern    Force synthetic test pattern\n"
              << "  --max-frames <n>  Stop after sending N frames (0=unlimited)\n";
}

int main(int argc, char** argv) {
    StreamConfig cfg;
    bool useTestPattern = false;
    uint32_t maxFrames = 0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") { printUsage(); return 0; }
        else if (arg == "--port" && i + 1 < argc) cfg.port = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (arg == "--pin" && i + 1 < argc) { std::strncpy(cfg.pairingPin, argv[++i], 15); cfg.pairingPin[15] = '\0'; }
        else if (arg == "--fps" && i + 1 < argc) cfg.targetFps = static_cast<uint8_t>(std::atoi(argv[++i]));
        else if (arg == "--width" && i + 1 < argc) cfg.width = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (arg == "--height" && i + 1 < argc) cfg.height = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (arg == "--codec" && i + 1 < argc) cfg.videoCodec = static_cast<uint8_t>(std::atoi(argv[++i]));
        else if (arg == "--test-pattern") useTestPattern = true;
        else if (arg == "--max-frames" && i + 1 < argc) maxFrames = static_cast<uint32_t>(std::atoi(argv[++i]));
    }

#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    net::UdpSocket::initNetwork();
    net::UdpSocket sock;
    if (!sock.open(cfg.port, "0.0.0.0")) {
        std::cerr << "[Host] Failed to bind UDP port " << cfg.port << "\n";
        net::UdpSocket::shutdownNetwork();
        return 1;
    }

    std::cout << "[Host] CoNetbook Host listening on UDP port " << sock.localPort()
              << " | PIN=" << cfg.pairingPin
              << " | " << cfg.width << "x" << cfg.height << "@" << static_cast<int>(cfg.targetFps) << "fps\n";

    const uint32_t expectedToken = protocol::computePinToken(cfg.pairingPin);
    auto encoder = codecs::createVideoEncoder(cfg.videoCodec);
    if (auto* drle = dynamic_cast<codecs::DeltaRleEncoder*>(encoder.get())) {
        drle->setTolerance(12);
    }
    input::InputStateTracker inputTracker;

    net::Endpoint clientEp;
    bool paired = false;
    bool streaming = false;
    uint32_t seq = 1;
    uint32_t frameId = 1;
    bool forceKeyframe = true;
    uint64_t lastClientHeardMs = nowMs();
    uint64_t lastFrameSendMs = 0;
    uint64_t frameIntervalMs = cfg.targetFps > 0 ? (1000 / cfg.targetFps) : 33;

    std::vector<uint8_t> recvBuf(2048);
    std::vector<uint8_t> pktBuf;
    std::vector<uint8_t> frameRgb;
    std::vector<uint8_t> encoded;
    std::vector<int16_t> audioPcm(480 * 2, 0);
    std::vector<uint8_t> audioEncoded;
    uint32_t audioFrameId = 1;
    uint32_t sentFrames = 0;

    while (true) {
        // Poll all incoming packets
        while (true) {
            net::Endpoint src;
            int n = sock.recvFrom(recvBuf.data(), recvBuf.size(), src);
            if (n <= 0) break;

            protocol::PacketHeader hdr;
            const uint8_t* payload = nullptr;
            if (!protocol::decodeHeader(recvBuf.data(), static_cast<size_t>(n), hdr, payload)) continue;

            if (hdr.type == protocol::PKT_PAIR_REQUEST && hdr.payloadSize == sizeof(protocol::PairRequestPayload)) {
                protocol::PairRequestPayload req{};
                std::memcpy(&req, payload, sizeof(req));
                req.pin[15] = '\0';
                protocol::PairResponsePayload resp{};
                if (std::strcmp(req.pin, cfg.pairingPin) == 0) {
                    paired = true;
                    clientEp = src;
                    lastClientHeardMs = nowMs();
                    resp.accepted = 1;
                    resp.sessionToken = expectedToken;
                    std::strncpy(resp.message, "Paired successfully", sizeof(resp.message) - 1);
                    std::cout << "[Host] Client paired from " << src.toString() << "\n";
                } else {
                    resp.accepted = 0;
                    resp.sessionToken = 0;
                    std::strncpy(resp.message, "Invalid PIN", sizeof(resp.message) - 1);
                    std::cout << "[Host] Rejected pairing from " << src.toString() << " (bad PIN)\n";
                }
                protocol::encodePacket(pktBuf, protocol::PKT_PAIR_RESPONSE, seq++, static_cast<uint32_t>(nowMs()),
                                       protocol::FLAG_RELIABLE, &resp, sizeof(resp));
                sock.sendTo(pktBuf.data(), pktBuf.size(), src);
            } else if (hdr.type == protocol::PKT_HELLO && hdr.payloadSize == sizeof(protocol::HelloPayload)) {
                protocol::HelloPayload hello{};
                std::memcpy(&hello, payload, sizeof(hello));
                protocol::HelloAckPayload ack{};
                if (paired && hello.sessionToken == expectedToken) {
                    clientEp = src;
                    streaming = true;
                    forceKeyframe = true;
                    lastClientHeardMs = nowMs();
                    ack.accepted = 1;
                    ack.width = cfg.width;
                    ack.height = cfg.height;
                    ack.targetFps = cfg.targetFps;
                    ack.videoCodec = cfg.videoCodec;
                    ack.audioCodec = cfg.audioCodec;
                    ack.audioSampleRate = cfg.audioSampleRate;
                    ack.audioChannels = cfg.audioChannels;
                    std::cout << "[Host] Streaming started to " << src.toString() << "\n";
                }
                protocol::encodePacket(pktBuf, protocol::PKT_HELLO_ACK, seq++, static_cast<uint32_t>(nowMs()),
                                       protocol::FLAG_RELIABLE, &ack, sizeof(ack));
                sock.sendTo(pktBuf.data(), pktBuf.size(), src);
            } else if (hdr.type == protocol::PKT_PING && paired) {
                lastClientHeardMs = nowMs();
                protocol::encodePacket(pktBuf, protocol::PKT_PONG, hdr.sequence, hdr.timestampMs,
                                       protocol::FLAG_NONE, nullptr, 0);
                sock.sendTo(pktBuf.data(), pktBuf.size(), src);
            } else if (hdr.type == protocol::PKT_VIDEO_KEYFRAME_REQ && paired) {
                forceKeyframe = true;
                lastClientHeardMs = nowMs();
            } else if (hdr.type == protocol::PKT_INPUT_EVENT && paired && hdr.payloadSize == sizeof(protocol::InputEventPayload)) {
                lastClientHeardMs = nowMs();
                protocol::InputEventPayload ev{};
                std::memcpy(&ev, payload, sizeof(ev));
#ifdef _WIN32
                injectInputWindows(ev, inputTracker);
#else
                if (ev.eventType == protocol::INPUT_KEY_DOWN) inputTracker.onKeyDown(ev.keyCode);
                else if (ev.eventType == protocol::INPUT_KEY_UP) inputTracker.onKeyUp(ev.keyCode);
                else if (ev.eventType == protocol::INPUT_RELEASE_ALL) inputTracker.releaseAll();
#endif
            } else if (hdr.type == protocol::PKT_DISCONNECT && paired) {
                std::cout << "[Host] Client disconnected cleanly\n";
                streaming = false;
                paired = false;
                inputTracker.releaseAll();
            }
        }

        uint64_t now = nowMs();
        // Safety timeout: release held keys if client disappears for >1500 ms
        if (streaming && (now - lastClientHeardMs) > 1500) {
            std::cout << "[Host] Client timeout; pausing stream & releasing held keys\n";
            streaming = false;
            inputTracker.releaseAll();
        }

        if (streaming && (now - lastFrameSendMs) >= frameIntervalMs) {
            lastFrameSendMs = now;
            bool captured = false;
#ifdef _WIN32
            if (!useTestPattern) {
                captured = captureScreenGdi(frameRgb, cfg.width, cfg.height);
            }
#endif
            if (!captured) {
                generateTestPattern(frameRgb, cfg.width, cfg.height, frameId);
            }

            bool isKf = false;
            if (encoder->encode(frameRgb.data(), cfg.width, cfg.height, forceKeyframe || (frameId % 60 == 1), encoded, isKf)) {
                forceKeyframe = false;
                const size_t maxChunkPayload = protocol::MAX_PAYLOAD_SIZE - sizeof(protocol::VideoChunkHeader);
                const uint16_t chunkCount = static_cast<uint16_t>((encoded.size() + maxChunkPayload - 1) / maxChunkPayload);

                std::vector<uint8_t> chunkPkt(protocol::MAX_PAYLOAD_SIZE);
                for (uint16_t ci = 0; ci < chunkCount; ++ci) {
                    size_t off = static_cast<size_t>(ci) * maxChunkPayload;
                    size_t len = (off + maxChunkPayload <= encoded.size()) ? maxChunkPayload : (encoded.size() - off);

                    protocol::VideoChunkHeader ch{};
                    ch.frameId = frameId;
                    ch.chunkIndex = ci;
                    ch.chunkCount = chunkCount;
                    ch.width = cfg.width;
                    ch.height = cfg.height;
                    ch.codecId = encoder->codecId();
                    ch.isKeyframe = isKf ? 1 : 0;
                    ch.totalFrameBytes = static_cast<uint32_t>(encoded.size());

                    std::memcpy(chunkPkt.data(), &ch, sizeof(ch));
                    std::memcpy(chunkPkt.data() + sizeof(ch), encoded.data() + off, len);

                    protocol::encodePacket(pktBuf, protocol::PKT_VIDEO_CHUNK, seq++, static_cast<uint32_t>(now),
                                           isKf ? protocol::FLAG_KEYFRAME : protocol::FLAG_NONE,
                                           chunkPkt.data(), static_cast<uint16_t>(sizeof(ch) + len));
                    sock.sendTo(pktBuf.data(), pktBuf.size(), clientEp);
                }

                // Send lightweight audio packet if enabled (silent heartbeat/tone in test pattern mode)
                if (cfg.enableAudio) {
                    size_t samplesPerCh = 480;
                    audioPcm.resize(samplesPerCh * cfg.audioChannels);
                    for (size_t s = 0; s < samplesPerCh; ++s) {
                        int16_t v = useTestPattern ? static_cast<int16_t>(2000.0 * std::sin(2.0 * 3.14159 * 440.0 * s / cfg.audioSampleRate)) : 0;
                        for (uint8_t c = 0; c < cfg.audioChannels; ++c) {
                            audioPcm[s * cfg.audioChannels + c] = v;
                        }
                    }
                    codecs::encodeAudio(cfg.audioCodec, audioPcm.data(), audioPcm.size(), audioEncoded);
                    protocol::AudioFrameHeader ah{};
                    ah.frameId = audioFrameId++;
                    ah.sampleRate = cfg.audioSampleRate;
                    ah.channels = cfg.audioChannels;
                    ah.codecId = cfg.audioCodec;
                    ah.numSamples = static_cast<uint16_t>(samplesPerCh);

                    size_t totalA = sizeof(ah) + audioEncoded.size();
                    if (totalA <= protocol::MAX_PAYLOAD_SIZE) {
                        chunkPkt.resize(totalA);
                        std::memcpy(chunkPkt.data(), &ah, sizeof(ah));
                        std::memcpy(chunkPkt.data() + sizeof(ah), audioEncoded.data(), audioEncoded.size());
                        protocol::encodePacket(pktBuf, protocol::PKT_AUDIO_FRAME, seq++, static_cast<uint32_t>(now),
                                               protocol::FLAG_NONE, chunkPkt.data(), static_cast<uint16_t>(totalA));
                        sock.sendTo(pktBuf.data(), pktBuf.size(), clientEp);
                    }
                }

                frameId++;
                sentFrames++;
                if (maxFrames > 0 && sentFrames >= maxFrames) {
                    std::cout << "[Host] Reached max-frames=" << maxFrames << ", exiting cleanly.\n";
                    break;
                }
            }
        } else {
            sleepMs(1);
        }
    }

    net::UdpSocket::shutdownNetwork();
#ifdef _WIN32
    timeEndPeriod(1);
#endif
    return 0;
}
