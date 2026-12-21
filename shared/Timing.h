#pragma once

#include <cstdint>
#include <chrono>
#include <thread>

namespace conetbook {

inline uint64_t nowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

inline uint64_t nowUs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

inline void sleepMs(uint32_t ms) {
    if (ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }
}

struct StreamConfig {
    uint16_t width = 1024;
    uint16_t height = 600;
    uint8_t targetFps = 30;
    uint32_t bitrateKbps = 4000;
    uint8_t videoCodec = 1; // 0 = RawRGB24, 1 = DeltaRLE
    uint8_t audioCodec = 1; // 0 = PCM16, 1 = IMA-ADPCM
    uint16_t audioSampleRate = 24000;
    uint8_t audioChannels = 2;
    uint16_t port = 47800;
    char pairingPin[16] = "123456";
    bool showOverlay = true;
    bool enableAudio = true;
};

struct PerformanceStats {
    float fps = 0.0f;
    float frameTimeMs = 0.0f;
    float decodeTimeMs = 0.0f;
    float rttMs = 0.0f;
    float packetLossPct = 0.0f;
    float bitrateMbps = 0.0f;
    float cpuUsagePct = 0.0f;
    uint32_t framesReceived = 0;
    uint32_t framesDropped = 0;
    uint32_t packetsSent = 0;
    uint32_t packetsReceived = 0;
    uint32_t packetsLost = 0;
    uint64_t bytesReceived = 0;
    uint64_t bytesSent = 0;
};

} // namespace conetbook
