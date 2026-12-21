#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace conetbook {
namespace protocol {

static constexpr uint16_t PROTOCOL_MAGIC = 0x434E; // "CN"
static constexpr uint8_t PROTOCOL_VERSION = 1;
static constexpr uint16_t MAX_PAYLOAD_SIZE = 1360;
static constexpr uint16_t DEFAULT_PORT = 47800;

enum PacketType : uint8_t {
    PKT_PAIR_REQUEST      = 1,
    PKT_PAIR_RESPONSE     = 2,
    PKT_HELLO             = 3,
    PKT_HELLO_ACK         = 4,
    PKT_CONTROL_ACK       = 5,
    PKT_PING              = 6,
    PKT_PONG              = 7,
    PKT_VIDEO_CHUNK       = 8,
    PKT_VIDEO_KEYFRAME_REQ= 9,
    PKT_AUDIO_FRAME       = 10,
    PKT_INPUT_EVENT       = 11,
    PKT_STATS_REPORT      = 12,
    PKT_DISCONNECT        = 13
};

enum PacketFlags : uint16_t {
    FLAG_NONE     = 0,
    FLAG_RELIABLE = 1 << 0,
    FLAG_KEYFRAME = 1 << 1,
    FLAG_ACK_REQ  = 1 << 2
};

enum VideoCodecId : uint8_t {
    VCODEC_RAW_RGB24 = 0,
    VCODEC_DELTA_RLE = 1,
    VCODEC_MJPEG     = 2,
    VCODEC_MPEG2     = 3,
    VCODEC_H264      = 4
};

enum AudioCodecId : uint8_t {
    ACODEC_PCM16     = 0,
    ACODEC_IMA_ADPCM = 1,
    ACODEC_OPUS      = 2
};

enum InputEventType : uint8_t {
    INPUT_KEY_DOWN    = 1,
    INPUT_KEY_UP      = 2,
    INPUT_MOUSE_MOVE  = 3,
    INPUT_MOUSE_DOWN  = 4,
    INPUT_MOUSE_UP    = 5,
    INPUT_MOUSE_WHEEL = 6,
    INPUT_RELEASE_ALL = 7
};

#pragma pack(push, 1)

struct PacketHeader {
    uint16_t magic = PROTOCOL_MAGIC;
    uint8_t version = PROTOCOL_VERSION;
    uint8_t type = 0;
    uint32_t sequence = 0;
    uint32_t timestampMs = 0;
    uint16_t payloadSize = 0;
    uint16_t flags = FLAG_NONE;
};

struct PairRequestPayload {
    char pin[16];
    char clientName[32];
};

struct PairResponsePayload {
    uint8_t accepted;
    uint32_t sessionToken;
    char message[48];
};

struct HelloPayload {
    uint32_t sessionToken;
    uint16_t width;
    uint16_t height;
    uint8_t targetFps;
    uint8_t videoCodec;
    uint8_t audioCodec;
    uint8_t audioChannels;
    uint16_t audioSampleRate;
    uint32_t bitrateKbps;
};

struct HelloAckPayload {
    uint8_t accepted;
    uint16_t width;
    uint16_t height;
    uint8_t targetFps;
    uint8_t videoCodec;
    uint8_t audioCodec;
    uint16_t audioSampleRate;
    uint8_t audioChannels;
};

struct VideoChunkHeader {
    uint32_t frameId;
    uint16_t chunkIndex;
    uint16_t chunkCount;
    uint16_t width;
    uint16_t height;
    uint8_t codecId;
    uint8_t isKeyframe;
    uint32_t totalFrameBytes;
};

struct AudioFrameHeader {
    uint32_t frameId;
    uint16_t sampleRate;
    uint8_t channels;
    uint8_t codecId;
    uint16_t numSamples; // per channel
};

struct InputEventPayload {
    uint8_t eventType;
    uint8_t button;
    int16_t x;
    int16_t y;
    int16_t wheelDelta;
    uint32_t keyCode;
};

struct StatsReportPayload {
    uint32_t framesReceived;
    uint32_t framesDropped;
    uint32_t packetsLost;
    float fps;
    float rttMs;
    float decodeTimeMs;
};

#pragma pack(pop)

inline uint32_t computePinToken(const char* pin) {
    // Lightweight deterministic hash (FNV-1a 32-bit) for pairing verification
    uint32_t h = 2166136261u;
    for (const char* p = pin; *p != '\0'; ++p) {
        h ^= static_cast<uint8_t>(*p);
        h *= 16777619u;
    }
    return h ^ 0xA5C39E17u;
}

inline bool encodePacket(std::vector<uint8_t>& out,
                         uint8_t type,
                         uint32_t sequence,
                         uint32_t timestampMs,
                         uint16_t flags,
                         const void* payload,
                         uint16_t payloadSize) {
    if (payloadSize > MAX_PAYLOAD_SIZE) return false;
    PacketHeader hdr;
    hdr.magic = PROTOCOL_MAGIC;
    hdr.version = PROTOCOL_VERSION;
    hdr.type = type;
    hdr.sequence = sequence;
    hdr.timestampMs = timestampMs;
    hdr.payloadSize = payloadSize;
    hdr.flags = flags;

    out.resize(sizeof(PacketHeader) + payloadSize);
    std::memcpy(out.data(), &hdr, sizeof(PacketHeader));
    if (payloadSize > 0 && payload != nullptr) {
        std::memcpy(out.data() + sizeof(PacketHeader), payload, payloadSize);
    }
    return true;
}

inline bool decodeHeader(const uint8_t* data, size_t len, PacketHeader& hdr, const uint8_t*& payloadOut) {
    if (len < sizeof(PacketHeader)) return false;
    std::memcpy(&hdr, data, sizeof(PacketHeader));
    if (hdr.magic != PROTOCOL_MAGIC || hdr.version != PROTOCOL_VERSION) return false;
    if (sizeof(PacketHeader) + hdr.payloadSize > len) return false;
    payloadOut = data + sizeof(PacketHeader);
    return true;
}

} // namespace protocol
} // namespace conetbook
