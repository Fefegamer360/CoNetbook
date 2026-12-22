#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "../audio/AudioOutput.h"
#include "../codecs/AudioCodec.h"
#include "../codecs/VideoCodec.h"
#include "../graphics/Gl14Renderer.h"
#include "../graphics/Dx9Renderer.h"
#include "../input/InputTracker.h"
#include "../networking/PacketReassembler.h"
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

#ifdef _WIN32
struct ClientWindowState {
    bool running = true;
    int width = 1024;
    int height = 600;
    HWND hwnd = nullptr;
    HHOOK kbHook = nullptr;
    net::UdpSocket* sock = nullptr;
    net::Endpoint hostEp;
    input::InputStateTracker* tracker = nullptr;
    uint32_t* seq = nullptr;
};

static ClientWindowState* g_winState = nullptr;

static void sendInputEvent(const protocol::InputEventPayload& ev) {
    if (!g_winState || !g_winState->sock || !g_winState->hostEp.valid) return;
    std::vector<uint8_t> pkt;
    protocol::encodePacket(pkt, protocol::PKT_INPUT_EVENT, (*g_winState->seq)++,
                           static_cast<uint32_t>(nowMs()), protocol::FLAG_NONE, &ev, sizeof(ev));
    g_winState->sock->sendTo(pkt.data(), pkt.size(), g_winState->hostEp);
}

static LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && g_winState && g_winState->hwnd && GetForegroundWindow() == g_winState->hwnd) {
        const KBDLLHOOKSTRUCT* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        bool isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
        bool isUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
        if (isDown || isUp) {
            protocol::InputEventPayload ev{};
            ev.eventType = isDown ? protocol::INPUT_KEY_DOWN : protocol::INPUT_KEY_UP;
            ev.keyCode = static_cast<uint32_t>(kb->vkCode);
            if (g_winState->tracker) {
                if (isDown) g_winState->tracker->onKeyDown(ev.keyCode);
                else g_winState->tracker->onKeyUp(ev.keyCode);
            }
            sendInputEvent(ev);
            return 1; // Block local Windows 7 handling (captures Win key, Alt+Tab, etc.)
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

static LRESULT CALLBACK ClientWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            if (g_winState) g_winState->running = false;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE:
            if (g_winState) {
                g_winState->width = LOWORD(lParam);
                g_winState->height = HIWORD(lParam);
            }
            return 0;
        case WM_KEYDOWN: {
            protocol::InputEventPayload ev{};
            ev.eventType = protocol::INPUT_KEY_DOWN;
            ev.keyCode = static_cast<uint32_t>(wParam);
            if (g_winState && g_winState->tracker) g_winState->tracker->onKeyDown(ev.keyCode);
            sendInputEvent(ev);
            return 0;
        }
        case WM_KEYUP: {
            protocol::InputEventPayload ev{};
            ev.eventType = protocol::INPUT_KEY_UP;
            ev.keyCode = static_cast<uint32_t>(wParam);
            if (g_winState && g_winState->tracker) g_winState->tracker->onKeyUp(ev.keyCode);
            sendInputEvent(ev);
            return 0;
        }
        case WM_KILLFOCUS: {
            if (g_winState && g_winState->tracker) {
                auto rels = g_winState->tracker->releaseAll();
                for (const auto& r : rels) sendInputEvent(r);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: {
            protocol::InputEventPayload ev{};
            ev.eventType = protocol::INPUT_MOUSE_DOWN;
            ev.button = (msg == WM_RBUTTONDOWN) ? 2 : (msg == WM_MBUTTONDOWN ? 3 : 1);
            if (g_winState && g_winState->tracker) g_winState->tracker->onMouseDown(ev.button);
            sendInputEvent(ev);
            return 0;
        }
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: {
            protocol::InputEventPayload ev{};
            ev.eventType = protocol::INPUT_MOUSE_UP;
            ev.button = (msg == WM_RBUTTONUP) ? 2 : (msg == WM_MBUTTONUP ? 3 : 1);
            if (g_winState && g_winState->tracker) g_winState->tracker->onMouseUp(ev.button);
            sendInputEvent(ev);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (g_winState && g_winState->width > 0 && g_winState->height > 0) {
                int mx = static_cast<int>(static_cast<short>(LOWORD(lParam)));
                int my = static_cast<int>(static_cast<short>(HIWORD(lParam)));
                float videoAspect = 1024.0f / 600.0f;
                float viewAspect = static_cast<float>(g_winState->width) / static_cast<float>(g_winState->height);
                float x0 = 0.0f, y0 = 0.0f, vw = static_cast<float>(g_winState->width), vh = static_cast<float>(g_winState->height);
                if (viewAspect > videoAspect) {
                    vw = static_cast<float>(g_winState->height) * videoAspect;
                    x0 = (static_cast<float>(g_winState->width) - vw) * 0.5f;
                } else if (viewAspect < videoAspect) {
                    vh = static_cast<float>(g_winState->width) / videoAspect;
                    y0 = (static_cast<float>(g_winState->height) - vh) * 0.5f;
                }
                float nx = (static_cast<float>(mx) - x0) / vw;
                float ny = (static_cast<float>(my) - y0) / vh;
                if (nx < 0.0f) nx = 0.0f; if (nx > 1.0f) nx = 1.0f;
                if (ny < 0.0f) ny = 0.0f; if (ny > 1.0f) ny = 1.0f;
                protocol::InputEventPayload ev{};
                ev.eventType = protocol::INPUT_MOUSE_MOVE;
                ev.x = static_cast<int16_t>(nx * 32767.0f);
                ev.y = static_cast<int16_t>(ny * 32767.0f);
                sendInputEvent(ev);
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            protocol::InputEventPayload ev{};
            ev.eventType = protocol::INPUT_MOUSE_WHEEL;
            ev.wheelDelta = GET_WHEEL_DELTA_WPARAM(wParam);
            sendInputEvent(ev);
            return 0;
        }
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
}
#endif

#ifdef _WIN32
static void renderSoftwareGdi(HDC hdc, const uint8_t* rgb24, uint16_t width, uint16_t height,
                              int viewW, int viewH, std::vector<uint8_t>& bgrScratch) {
    // Clear to black for letterbox/pillarbox bars
    RECT fullRect{0, 0, viewW, viewH};
    HBRUSH blackBrush = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    FillRect(hdc, &fullRect, blackBrush);
    if (!rgb24 || width == 0 || height == 0 || viewW <= 0 || viewH <= 0) return;

    float videoAspect = static_cast<float>(width) / static_cast<float>(height);
    float viewAspect = static_cast<float>(viewW) / static_cast<float>(viewH);
    int dstX = 0, dstY = 0, dstW = viewW, dstH = viewH;
    if (viewAspect > videoAspect) {
        dstW = static_cast<int>(viewH * videoAspect);
        dstX = (viewW - dstW) / 2;
    } else if (viewAspect < videoAspect) {
        dstH = static_cast<int>(viewW / videoAspect);
        dstY = (viewH - dstH) / 2;
    }

    size_t pxCount = static_cast<size_t>(width) * height;
    bgrScratch.resize(pxCount * 3);
    for (size_t i = 0; i < pxCount; ++i) {
        bgrScratch[i * 3]     = rgb24[i * 3 + 2];
        bgrScratch[i * 3 + 1] = rgb24[i * 3 + 1];
        bgrScratch[i * 3 + 2] = rgb24[i * 3];
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -static_cast<LONG>(height);
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    SetStretchBltMode(hdc, COLORONCOLOR);
    StretchDIBits(hdc, dstX, dstY, dstW, dstH, 0, 0, width, height,
                  bgrScratch.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
}
#endif

static void printUsage() {
    std::cout << "CoNetbook Client (v1.0 — OpenGL 1.4 / Software GDI / Windows 7 x86 target)\n"
              << "Usage: CoNetbookClient [options]\n"
              << "  --host <ip>          Host IP address (default 127.0.0.1)\n"
              << "  --port <num>         Host UDP port (default 47800)\n"
              << "  --pin <str>          Pairing PIN (default 123456)\n"
              << "  --renderer <mode>    opengl (default), dx9 (Direct3D 9), or gdi (software fallback)\n"
              << "  --no-overlay         Hide performance overlay\n"
              << "  --max-frames <n>     Exit after receiving N frames (0=unlimited)\n";
}

int main(int argc, char** argv) {
    std::string hostIp = "127.0.0.1";
    std::string rendererMode = "opengl";
    StreamConfig cfg;
    uint32_t maxFrames = 0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") { printUsage(); return 0; }
        else if (arg == "--host" && i + 1 < argc) hostIp = argv[++i];
        else if (arg == "--port" && i + 1 < argc) cfg.port = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (arg == "--pin" && i + 1 < argc) { std::strncpy(cfg.pairingPin, argv[++i], 15); cfg.pairingPin[15] = '\0'; }
        else if (arg == "--renderer" && i + 1 < argc) rendererMode = argv[++i];
        else if (arg == "--no-overlay") cfg.showOverlay = false;
        else if (arg == "--max-frames" && i + 1 < argc) maxFrames = static_cast<uint32_t>(std::atoi(argv[++i]));
    }
    const bool useGdi = (rendererMode == "gdi" || rendererMode == "software");
    const bool useDx9 = (rendererMode == "dx9" || rendererMode == "directx");

#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    net::UdpSocket::initNetwork();
    net::UdpSocket sock;
    if (!sock.open(0, "0.0.0.0")) {
        std::cerr << "[Client] Failed to open UDP socket\n";
        net::UdpSocket::shutdownNetwork();
        return 1;
    }

    net::Endpoint hostEp = net::UdpSocket::makeEndpoint(hostIp, cfg.port);
    if (!hostEp.valid) {
        std::cerr << "[Client] Invalid host IP: " << hostIp << "\n";
        net::UdpSocket::shutdownNetwork();
        return 1;
    }

#ifdef _WIN32
    WNDCLASSA wc{};
    wc.lpfnWndProc = ClientWndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = "CoNetbookClientWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowA(
        "CoNetbookClientWnd",
        useGdi ? "CoNetbook Client (Software GDI)" : (useDx9 ? "CoNetbook Client (DirectX 9)" : "CoNetbook Client (OpenGL 1.4)"),
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, cfg.width, cfg.height,
        nullptr, nullptr, wc.hInstance, nullptr);

    HDC hdc = GetDC(hwnd);
    HGLRC hglrc = nullptr;
    if (!useGdi && !useDx9) {
        PIXELFORMATDESCRIPTOR pfd{};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 24;
        int pf = ChoosePixelFormat(hdc, &pfd);
        SetPixelFormat(hdc, pf, &pfd);
        hglrc = wglCreateContext(hdc);
        wglMakeCurrent(hdc, hglrc);
    }
    std::vector<uint8_t> bgrScratch;
#endif

    graphics::Gl14Renderer renderer;
    graphics::Dx9Renderer dx9Renderer;
    if (useDx9) {
#ifdef _WIN32
        if (!dx9Renderer.init(hwnd, cfg.width, cfg.height)) {
            std::cerr << "[Client] Failed to initialize Direct3D 9 renderer\n";
            ReleaseDC(hwnd, hdc); DestroyWindow(hwnd);
            net::UdpSocket::shutdownNetwork();
            return 1;
        }
        std::cout << "[Client] Renderer: Direct3D 9 (fixed-function)\n";
#else
        std::cerr << "[Client] Direct3D 9 is available only on Windows\n";
        return 1;
#endif
    } else if (!useGdi) {
        renderer.init(cfg.width, cfg.height);
        std::cout << "[Client] OpenGL Renderer: " << renderer.capabilities().renderer
                  << " | Version: " << renderer.capabilities().version
                  << " | POT Tex: " << renderer.textureWidth() << "x" << renderer.textureHeight() << "\n";
    } else {
        std::cout << "[Client] Renderer: Software GDI (StretchDIBits)\n";
    }

    audio::AudioOutput audioOut;
    audioOut.open(cfg.audioSampleRate, cfg.audioChannels);

    net::VideoFrameReassembler reassembler;
    std::unique_ptr<codecs::IVideoDecoder> decoder;
    input::InputStateTracker tracker;
    uint32_t seq = 1;

#ifdef _WIN32
    ClientWindowState winState;
    winState.width = cfg.width;
    winState.height = cfg.height;
    winState.hwnd = hwnd;
    winState.sock = &sock;
    winState.hostEp = hostEp;
    winState.tracker = &tracker;
    winState.seq = &seq;
    g_winState = &winState;
    winState.kbHook = SetWindowsHookExA(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandle(nullptr), 0);
#endif

    std::vector<uint8_t> pktBuf;
    std::vector<uint8_t> recvBuf(2048);
    std::vector<uint8_t> rgbFrame;
    std::vector<int16_t> pcmBuf;

    // 1. Send PAIR_REQUEST
    protocol::PairRequestPayload pairReq{};
    std::strncpy(pairReq.pin, cfg.pairingPin, sizeof(pairReq.pin) - 1);
    std::strncpy(pairReq.clientName, "Exomate-X355", sizeof(pairReq.clientName) - 1);
    protocol::encodePacket(pktBuf, protocol::PKT_PAIR_REQUEST, seq++, static_cast<uint32_t>(nowMs()),
                           protocol::FLAG_RELIABLE, &pairReq, sizeof(pairReq));
    sock.sendTo(pktBuf.data(), pktBuf.size(), hostEp);
    std::cout << "[Client] Connecting to " << hostEp.toString() << "...\n";

    bool paired = false;
    bool streaming = false;
    bool keyframeRequestPending = false;
    uint32_t sessionToken = 0;
    PerformanceStats stats;
    uint64_t lastPingMs = 0;
    uint64_t lastStatMs = nowMs();
    uint64_t startMs = nowMs();
    uint32_t fpsFrames = 0;

    bool running = true;
    while (running) {
#ifdef _WIN32
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        running = winState.running;
#endif

        uint64_t now = nowMs();
        if (streaming && (now - lastPingMs) >= 500) {
            lastPingMs = now;
            protocol::encodePacket(pktBuf, protocol::PKT_PING, seq++, static_cast<uint32_t>(now),
                                   protocol::FLAG_NONE, nullptr, 0);
            sock.sendTo(pktBuf.data(), pktBuf.size(), hostEp);
        }

        // Poll UDP
        bool gotNewFrame = false;
        while (true) {
            net::Endpoint src;
            int n = sock.recvFrom(recvBuf.data(), recvBuf.size(), src);
            if (n <= 0) break;
            stats.bytesReceived += static_cast<uint64_t>(n);
            stats.packetsReceived++;

            protocol::PacketHeader hdr;
            const uint8_t* payload = nullptr;
            if (!protocol::decodeHeader(recvBuf.data(), static_cast<size_t>(n), hdr, payload)) continue;

            if (hdr.type == protocol::PKT_PAIR_RESPONSE && hdr.payloadSize == sizeof(protocol::PairResponsePayload)) {
                protocol::PairResponsePayload resp{};
                std::memcpy(&resp, payload, sizeof(resp));
                if (resp.accepted) {
                    paired = true;
                    sessionToken = resp.sessionToken;
                    protocol::HelloPayload hello{};
                    hello.sessionToken = sessionToken;
                    hello.width = cfg.width;
                    hello.height = cfg.height;
                    hello.targetFps = cfg.targetFps;
                    hello.videoCodec = cfg.videoCodec;
                    hello.audioCodec = cfg.audioCodec;
                    hello.audioChannels = cfg.audioChannels;
                    hello.audioSampleRate = cfg.audioSampleRate;
                    hello.bitrateKbps = cfg.bitrateKbps;
                    protocol::encodePacket(pktBuf, protocol::PKT_HELLO, seq++, static_cast<uint32_t>(nowMs()),
                                           protocol::FLAG_RELIABLE, &hello, sizeof(hello));
                    sock.sendTo(pktBuf.data(), pktBuf.size(), hostEp);
                    std::cout << "[Client] Paired! Negotiating stream...\n";
                } else {
                    std::cerr << "[Client] Pairing rejected: " << resp.message << "\n";
                    running = false;
                }
            } else if (hdr.type == protocol::PKT_HELLO_ACK && hdr.payloadSize == sizeof(protocol::HelloAckPayload)) {
                protocol::HelloAckPayload ack{};
                std::memcpy(&ack, payload, sizeof(ack));
                if (ack.accepted) {
                    streaming = true;
                    decoder = codecs::createVideoDecoder(ack.videoCodec);
                    std::cout << "[Client] Stream active: " << ack.width << "x" << ack.height
                              << "@" << static_cast<int>(ack.targetFps) << "fps | codec=" << decoder->name() << "\n";
                }
            } else if (hdr.type == protocol::PKT_PONG) {
                uint32_t rtt = static_cast<uint32_t>(nowMs()) - hdr.timestampMs;
                stats.rttMs = static_cast<float>(rtt);
            } else if (hdr.type == protocol::PKT_VIDEO_CHUNK && streaming && hdr.payloadSize >= sizeof(protocol::VideoChunkHeader)) {
                protocol::VideoChunkHeader ch{};
                std::memcpy(&ch, payload, sizeof(ch));
                net::VideoFrameReassembler::CompletedFrame cf;
                uint32_t dropped = 0;
                const bool frameComplete = reassembler.pushChunk(
                    ch, payload + sizeof(ch), hdr.payloadSize - sizeof(ch), cf, dropped);
                bool requestKeyframe = (dropped > 0);

                if (frameComplete) {
                    const uint64_t t0 = nowUs();
                    const bool decoded = decoder &&
                        decoder->decode(cf.data, cf.size, cf.isKeyframe, cf.width, cf.height, rgbFrame);
                    stats.decodeTimeMs = static_cast<float>(nowUs() - t0) / 1000.0f;
                    if (decoded) {
                        stats.framesReceived++;
                        fpsFrames++;
                        gotNewFrame = true;
                        if (cf.isKeyframe) keyframeRequestPending = false;
                    } else {
                        requestKeyframe = true;
                    }
                }

                if (requestKeyframe && !keyframeRequestPending) {
                    protocol::encodePacket(pktBuf, protocol::PKT_VIDEO_KEYFRAME_REQ, seq++,
                                           static_cast<uint32_t>(nowMs()), protocol::FLAG_NONE, nullptr, 0);
                    sock.sendTo(pktBuf.data(), pktBuf.size(), hostEp);
                    keyframeRequestPending = true;
                }
                stats.framesDropped += dropped;
            } else if (hdr.type == protocol::PKT_AUDIO_FRAME && streaming && hdr.payloadSize >= sizeof(protocol::AudioFrameHeader)) {
                protocol::AudioFrameHeader ah{};
                std::memcpy(&ah, payload, sizeof(ah));
                size_t expected = static_cast<size_t>(ah.numSamples) * ah.channels;
                codecs::decodeAudio(ah.codecId, payload + sizeof(ah), hdr.payloadSize - sizeof(ah), expected, pcmBuf);
                audioOut.writeSamples(pcmBuf.data(), pcmBuf.size());
            }
        }

        if (gotNewFrame) {
#ifdef _WIN32
            if (useGdi) {
                renderSoftwareGdi(hdc, rgbFrame.data(), cfg.width, cfg.height,
                                  winState.width, winState.height, bgrScratch);
            } else if (useDx9) {
                dx9Renderer.renderFrame(rgbFrame.data(), cfg.width, cfg.height,
                                        winState.width, winState.height, stats, cfg.showOverlay);
            } else {
                renderer.renderFrame(rgbFrame.data(), cfg.width, cfg.height,
                                     winState.width, winState.height, stats, cfg.showOverlay);
                SwapBuffers(hdc);
            }
#else
            renderer.renderFrame(rgbFrame.data(), cfg.width, cfg.height, cfg.width, cfg.height, stats, cfg.showOverlay);
#endif
        } else {
            sleepMs(1);
        }

        if (now - lastStatMs >= 1000) {
            stats.fps = static_cast<float>(fpsFrames) * 1000.0f / static_cast<float>(now - lastStatMs);
            fpsFrames = 0;
            lastStatMs = now;
        }

        if (maxFrames > 0 && stats.framesReceived >= maxFrames) {
            std::cout << "[Client] Received " << stats.framesReceived << " frames | avg decode="
                      << stats.decodeTimeMs << "ms | RTT=" << stats.rttMs << "ms\n";
            break;
        }
        if (!paired && (now - startMs) > 5000) {
            std::cerr << "[Client] Connection timeout.\n";
            break;
        }
    }

    // Clean disconnect & release all keys
    protocol::encodePacket(pktBuf, protocol::PKT_DISCONNECT, seq++, static_cast<uint32_t>(nowMs()),
                           protocol::FLAG_NONE, nullptr, 0);
    sock.sendTo(pktBuf.data(), pktBuf.size(), hostEp);
    audioOut.close();
    renderer.shutdown();
    dx9Renderer.shutdown();
#ifdef _WIN32
    if (winState.kbHook) {
        UnhookWindowsHookEx(winState.kbHook);
        winState.kbHook = nullptr;
    }
    if (hglrc) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(hglrc);
    }
    ReleaseDC(hwnd, hdc);
    DestroyWindow(hwnd);
    timeEndPeriod(1);
#endif
    net::UdpSocket::shutdownNetwork();
    return 0;
}
