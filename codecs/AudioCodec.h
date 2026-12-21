#pragma once

#include <cstdint>
#include <cstring>
#include <vector>
#include "../protocol/Protocol.h"

namespace conetbook {
namespace codecs {

// Standard IMA-ADPCM tables (ultra-lightweight 4:1 audio compression for low-bandwidth Wi-Fi).
struct ImaAdpcmState {
    int32_t predictor = 0;
    int32_t stepIndex = 0;
};

namespace ima_detail {
static const int8_t INDEX_TABLE[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};
static const int16_t STEP_TABLE[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

inline uint8_t encodeSample(int16_t sample, ImaAdpcmState& state) {
    int32_t diff = sample - state.predictor;
    uint8_t nibble = 0;
    if (diff < 0) {
        nibble = 8;
        diff = -diff;
    }
    int32_t step = STEP_TABLE[state.stepIndex];
    int32_t vpdiff = step >> 3;
    if (diff >= step) { nibble |= 4; diff -= step; vpdiff += step; }
    step >>= 1;
    if (diff >= step) { nibble |= 2; diff -= step; vpdiff += step; }
    step >>= 1;
    if (diff >= step) { nibble |= 1; vpdiff += step; }

    if (nibble & 8) state.predictor -= vpdiff;
    else state.predictor += vpdiff;
    if (state.predictor > 32767) state.predictor = 32767;
    if (state.predictor < -32768) state.predictor = -32768;

    state.stepIndex += INDEX_TABLE[nibble];
    if (state.stepIndex < 0) state.stepIndex = 0;
    if (state.stepIndex > 88) state.stepIndex = 88;
    return nibble;
}

inline int16_t decodeSample(uint8_t nibble, ImaAdpcmState& state) {
    int32_t step = STEP_TABLE[state.stepIndex];
    int32_t vpdiff = step >> 3;
    if (nibble & 4) vpdiff += step;
    if (nibble & 2) vpdiff += step >> 1;
    if (nibble & 1) vpdiff += step >> 2;

    if (nibble & 8) state.predictor -= vpdiff;
    else state.predictor += vpdiff;
    if (state.predictor > 32767) state.predictor = 32767;
    if (state.predictor < -32768) state.predictor = -32768;

    state.stepIndex += INDEX_TABLE[nibble & 0x0F];
    if (state.stepIndex < 0) state.stepIndex = 0;
    if (state.stepIndex > 88) state.stepIndex = 88;
    return static_cast<int16_t>(state.predictor);
}
} // namespace ima_detail

inline void encodeAudio(uint8_t codecId, const int16_t* pcm, size_t totalSamples, std::vector<uint8_t>& out) {
    if (codecId == protocol::ACODEC_PCM16) {
        out.resize(totalSamples * sizeof(int16_t));
        std::memcpy(out.data(), pcm, out.size());
        return;
    }
    // IMA-ADPCM (independent per packet for packet-loss resilience)
    ImaAdpcmState state;
    out.resize((totalSamples + 1) / 2);
    for (size_t i = 0; i < totalSamples; i += 2) {
        uint8_t lo = ima_detail::encodeSample(pcm[i], state);
        uint8_t hi = (i + 1 < totalSamples) ? ima_detail::encodeSample(pcm[i + 1], state) : 0;
        out[i / 2] = static_cast<uint8_t>(lo | (hi << 4));
    }
}

inline void decodeAudio(uint8_t codecId, const uint8_t* data, size_t len,
                        size_t expectedSamples, std::vector<int16_t>& pcmOut) {
    if (codecId == protocol::ACODEC_PCM16) {
        size_t count = len / sizeof(int16_t);
        pcmOut.resize(count);
        std::memcpy(pcmOut.data(), data, count * sizeof(int16_t));
        return;
    }
    ImaAdpcmState state;
    pcmOut.resize(expectedSamples);
    size_t idx = 0;
    for (size_t i = 0; i < len && idx < expectedSamples; ++i) {
        uint8_t byte = data[i];
        pcmOut[idx++] = ima_detail::decodeSample(byte & 0x0F, state);
        if (idx < expectedSamples) {
            pcmOut[idx++] = ima_detail::decodeSample((byte >> 4) & 0x0F, state);
        }
    }
}

} // namespace codecs
} // namespace conetbook
