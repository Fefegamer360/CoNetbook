#pragma once

#include <cstdint>
#include <cstring>
#include <vector>
#include "../protocol/Protocol.h"

namespace conetbook {
namespace net {

// Single-slot pre-allocated video frame reassembler (minimal RAM & zero per-frame allocs for Atom N455).
class VideoFrameReassembler {
public:
    struct CompletedFrame {
        uint32_t frameId = 0;
        uint16_t width = 0;
        uint16_t height = 0;
        uint8_t codecId = 0;
        bool isKeyframe = false;
        const uint8_t* data = nullptr;
        size_t size = 0;
    };

    VideoFrameReassembler() {
        frameBuf_.reserve(1024 * 600 * 3);
        chunkReceived_.reserve(2048);
    }

    // Returns true if adding this chunk completed the frame.
    bool pushChunk(const protocol::VideoChunkHeader& hdr,
                   const uint8_t* chunkData,
                   size_t chunkLen,
                   CompletedFrame& out,
                   uint32_t& droppedFramesOut) {
        const size_t maxChunkPayload = protocol::MAX_PAYLOAD_SIZE - sizeof(protocol::VideoChunkHeader);
        if (hdr.chunkCount == 0 || hdr.chunkIndex >= hdr.chunkCount ||
            hdr.width == 0 || hdr.height == 0 || hdr.totalFrameBytes == 0 ||
            hdr.totalFrameBytes > static_cast<uint64_t>(hdr.width) * hdr.height * 4u + 64u) return false;
        const size_t requiredChunks = (static_cast<size_t>(hdr.totalFrameBytes) + maxChunkPayload - 1) / maxChunkPayload;
        if (requiredChunks != hdr.chunkCount) return false;
        const size_t expectedChunkLen = (hdr.chunkIndex + 1u < hdr.chunkCount)
            ? maxChunkPayload
            : static_cast<size_t>(hdr.totalFrameBytes) - static_cast<size_t>(hdr.chunkIndex) * maxChunkPayload;
        if (chunkLen != expectedChunkLen) return false;

        if (!active_ || hdr.frameId > currentFrameId_) {
            if (active_ && receivedCount_ < expectedChunks_) {
                droppedFramesOut++;
            }
            active_ = true;
            currentFrameId_ = hdr.frameId;
            expectedChunks_ = hdr.chunkCount;
            receivedCount_ = 0;
            width_ = hdr.width;
            height_ = hdr.height;
            codecId_ = hdr.codecId;
            isKeyframe_ = (hdr.isKeyframe != 0);
            totalBytes_ = hdr.totalFrameBytes;

            if (frameBuf_.capacity() < totalBytes_) {
                frameBuf_.reserve(totalBytes_);
            }
            frameBuf_.resize(totalBytes_);
            chunkReceived_.assign(expectedChunks_, 0);
        } else if (hdr.frameId < currentFrameId_) {
            return false; // stale chunk
        } else if (hdr.chunkCount != expectedChunks_ || hdr.width != width_ ||
                   hdr.height != height_ || hdr.codecId != codecId_ ||
                   (hdr.isKeyframe != 0) != isKeyframe_ ||
                   hdr.totalFrameBytes != totalBytes_) {
            return false; // inconsistent metadata: never mix chunks from different frames
        }

        if (hdr.chunkIndex >= chunkReceived_.size()) return false;
        if (chunkReceived_[hdr.chunkIndex] != 0) return false; // duplicate

        size_t maxChunkPayload = protocol::MAX_PAYLOAD_SIZE - sizeof(protocol::VideoChunkHeader);
        size_t offset = static_cast<size_t>(hdr.chunkIndex) * maxChunkPayload;
        if (offset + chunkLen <= frameBuf_.size()) {
            std::memcpy(frameBuf_.data() + offset, chunkData, chunkLen);
        }
        chunkReceived_[hdr.chunkIndex] = 1;
        receivedCount_++;

        if (receivedCount_ == expectedChunks_) {
            active_ = false;
            out.frameId = currentFrameId_;
            out.width = width_;
            out.height = height_;
            out.codecId = codecId_;
            out.isKeyframe = isKeyframe_;
            out.data = frameBuf_.data();
            out.size = totalBytes_;
            return true;
        }
        return false;
    }

    void reset() {
        active_ = false;
        currentFrameId_ = 0;
        receivedCount_ = 0;
        expectedChunks_ = 0;
    }

private:
    bool active_ = false;
    uint32_t currentFrameId_ = 0;
    uint16_t expectedChunks_ = 0;
    uint16_t receivedCount_ = 0;
    uint16_t width_ = 0;
    uint16_t height_ = 0;
    uint8_t codecId_ = 0;
    bool isKeyframe_ = false;
    size_t totalBytes_ = 0;
    std::vector<uint8_t> frameBuf_;
    std::vector<uint8_t> chunkReceived_;
};

} // namespace net
} // namespace conetbook
