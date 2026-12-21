#include <cassert>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <vector>

#include "../codecs/AudioCodec.h"
#include "../codecs/VideoCodec.h"
#include "../graphics/Gl14Renderer.h"
#include "../input/InputTracker.h"
#include "../networking/PacketReassembler.h"
#include "../networking/UdpSocket.h"
#include "../protocol/Protocol.h"
#include "../shared/Timing.h"

using namespace conetbook;

static void testProtocol() {
    std::vector<uint8_t> buf;
    protocol::PairRequestPayload req{};
    std::strncpy(req.pin, "123456", sizeof(req.pin) - 1);
    std::strncpy(req.clientName, "Exomate-X355", sizeof(req.clientName) - 1);

    assert(protocol::encodePacket(buf, protocol::PKT_PAIR_REQUEST, 42, 1000, protocol::FLAG_RELIABLE, &req, sizeof(req)));
    protocol::PacketHeader hdr;
    const uint8_t* payload = nullptr;
    assert(protocol::decodeHeader(buf.data(), buf.size(), hdr, payload));
    assert(hdr.magic == protocol::PROTOCOL_MAGIC);
    assert(hdr.type == protocol::PKT_PAIR_REQUEST);
    assert(hdr.sequence == 42);
    assert(hdr.payloadSize == sizeof(req));
    assert(protocol::computePinToken("123456") == protocol::computePinToken("123456"));
    assert(protocol::computePinToken("123456") != protocol::computePinToken("654321"));
    std::cout << "[PASS] Protocol serialization & pairing token\n";
}

static void testVideoCodecs() {
    const uint16_t w = 1024, h = 600;
    std::vector<uint8_t> frame1(static_cast<size_t>(w) * h * 3, 20);
    std::vector<uint8_t> frame2 = frame1;
    // Modify a small rectangle to simulate P-frame delta
    for (uint16_t y = 100; y < 180; ++y) {
        for (uint16_t x = 200; x < 320; ++x) {
            size_t off = (static_cast<size_t>(y) * w + x) * 3;
            frame2[off] = 40;
            frame2[off + 1] = 220;
            frame2[off + 2] = 255;
        }
    }

    auto enc = codecs::createVideoEncoder(protocol::VCODEC_DELTA_RLE);
    auto dec = codecs::createVideoDecoder(protocol::VCODEC_DELTA_RLE);
    std::vector<uint8_t> compressed, decoded;
    bool isKf = false;

    assert(enc->encode(frame1.data(), w, h, true, compressed, isKf));
    assert(isKf);
    size_t iFrameSize = compressed.size();
    uint64_t t0 = nowUs();
    assert(dec->decode(compressed.data(), compressed.size(), isKf, w, h, decoded));
    uint64_t iDecUs = nowUs() - t0;
    assert(decoded == frame1);

    assert(enc->encode(frame2.data(), w, h, false, compressed, isKf));
    assert(!isKf);
    size_t pFrameSize = compressed.size();
    t0 = nowUs();
    assert(dec->decode(compressed.data(), compressed.size(), isKf, w, h, decoded));
    uint64_t pDecUs = nowUs() - t0;
    assert(decoded == frame2);

    std::cout << "[PASS] DeltaRLE 1024x600 | I-frame=" << iFrameSize << "B (" << (iDecUs / 1000.0)
              << "ms dec) | P-frame=" << pFrameSize << "B (" << (pDecUs / 1000.0) << "ms dec)\n";
}

static void testAudioCodecs() {
    const size_t n = 960;
    std::vector<int16_t> pcm(n), out;
    for (size_t i = 0; i < n; ++i) {
        pcm[i] = static_cast<int16_t>(12000.0 * std::sin(2.0 * 3.14159 * 440.0 * i / 24000.0));
    }
    std::vector<uint8_t> encoded;
    codecs::encodeAudio(protocol::ACODEC_IMA_ADPCM, pcm.data(), n, encoded);
    assert(encoded.size() == n / 2); // 4:1 compression
    codecs::decodeAudio(protocol::ACODEC_IMA_ADPCM, encoded.data(), encoded.size(), n, out);
    assert(out.size() == n);
    std::cout << "[PASS] Audio IMA-ADPCM 4:1 compression (" << (n * 2) << "B -> " << encoded.size() << "B)\n";
}

static void testInputTracker() {
    input::InputStateTracker tracker;
    tracker.onKeyDown('W');
    tracker.onKeyDown('A');
    tracker.onMouseDown(1);
    assert(tracker.pressedCount() == 3);
    auto rel = tracker.releaseAll();
    assert(rel.size() == 3);
    assert(tracker.pressedCount() == 0);
    std::cout << "[PASS] InputStateTracker stuck-key prevention\n";
}

static void testReassembler() {
    net::VideoFrameReassembler r;
    const size_t maxChunk = protocol::MAX_PAYLOAD_SIZE - sizeof(protocol::VideoChunkHeader);
    std::vector<uint8_t> data(maxChunk * 2 + 100, 0xAB);
    net::VideoFrameReassembler::CompletedFrame out;
    uint32_t dropped = 0;

    protocol::VideoChunkHeader h{};
    h.frameId = 1; h.chunkCount = 3; h.width = 64; h.height = 64;
    h.codecId = protocol::VCODEC_DELTA_RLE; h.isKeyframe = 1;
    h.totalFrameBytes = static_cast<uint32_t>(data.size());

    // Deliver out of order: 2, 0, duplicate 0, 1
    h.chunkIndex = 2; assert(!r.pushChunk(h, data.data() + maxChunk * 2, 100, out, dropped));
    h.chunkIndex = 0; assert(!r.pushChunk(h, data.data(), maxChunk, out, dropped));
    h.chunkIndex = 0; assert(!r.pushChunk(h, data.data(), maxChunk, out, dropped));
    h.chunkIndex = 1; assert(r.pushChunk(h, data.data() + maxChunk, maxChunk, out, dropped));
    assert(out.frameId == 1 && out.size == data.size() && dropped == 0);
    std::cout << "[PASS] VideoFrameReassembler out-of-order & duplicate handling\n";
}

static void testPotSizing() {
    assert(graphics::nextPowerOfTwo(1024) == 1024);
    assert(graphics::nextPowerOfTwo(600) == 1024);
    assert(graphics::nextPowerOfTwo(512) == 512);
    std::cout << "[PASS] OpenGL 1.4 POT texture sizing (1024x600 -> 1024x1024)\n";
}

int main() {
    testProtocol();
    testVideoCodecs();
    testAudioCodecs();
    testInputTracker();
    testReassembler();
    testPotSizing();
    std::cout << "\nALL UNIT TESTS PASSED.\n";
    return 0;
}
