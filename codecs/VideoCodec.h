#pragma once

#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include "../protocol/Protocol.h"

namespace conetbook {
namespace codecs {

class IVideoEncoder {
public:
    virtual ~IVideoEncoder() = default;
    virtual uint8_t codecId() const = 0;
    virtual const char* name() const = 0;
    virtual void reset() = 0;
    virtual bool encode(const uint8_t* rgb24, uint16_t width, uint16_t height,
                        bool forceKeyframe, std::vector<uint8_t>& out, bool& isKeyframeOut) = 0;
};

class IVideoDecoder {
public:
    virtual ~IVideoDecoder() = default;
    virtual uint8_t codecId() const = 0;
    virtual const char* name() const = 0;
    virtual void reset() = 0;
    virtual bool decode(const uint8_t* data, size_t len, bool isKeyframe,
                        uint16_t width, uint16_t height, std::vector<uint8_t>& rgb24Out) = 0;
};

// Raw RGB24 baseline codec (zero CPU cost, high bandwidth; useful for benchmarking).
class RawRgb24Encoder final : public IVideoEncoder {
public:
    uint8_t codecId() const override { return protocol::VCODEC_RAW_RGB24; }
    const char* name() const override { return "RawRGB24"; }
    void reset() override {}
    bool encode(const uint8_t* rgb24, uint16_t width, uint16_t height,
                bool /*forceKeyframe*/, std::vector<uint8_t>& out, bool& isKeyframeOut) override {
        size_t bytes = static_cast<size_t>(width) * height * 3;
        out.resize(bytes);
        std::memcpy(out.data(), rgb24, bytes);
        isKeyframeOut = true;
        return true;
    }
};

class RawRgb24Decoder final : public IVideoDecoder {
public:
    uint8_t codecId() const override { return protocol::VCODEC_RAW_RGB24; }
    const char* name() const override { return "RawRGB24"; }
    void reset() override {}
    bool decode(const uint8_t* data, size_t len, bool /*isKeyframe*/,
                uint16_t width, uint16_t height, std::vector<uint8_t>& rgb24Out) override {
        size_t bytes = static_cast<size_t>(width) * height * 3;
        if (len != bytes) return false;
        rgb24Out.resize(bytes);
        std::memcpy(rgb24Out.data(), data, bytes);
        return true;
    }
};

// CoNetbook FastFrame Delta-RLE codec:
// Optimized for single-core Intel Atom N455 (zero external deps, sub-millisecond decode).
// Packet format: stream of commands until end of buffer:
//   tag = 0x00 | (count - 1)   [0..127]  -> skip `count` unchanged pixels (delta P-frame)
//   tag = 0x80 | (count - 1)   [128..255]-> repeat next 3-byte RGB pixel `count` times
// For 0x40..0x7F reserved future; this simple 2-op format keeps decode branch-light and fast.
class DeltaRleEncoder final : public IVideoEncoder {
public:
    uint8_t codecId() const override { return protocol::VCODEC_DELTA_RLE; }
    const char* name() const override { return "DeltaRLE"; }
    void setTolerance(uint8_t tol) { tolerance_ = tol; }
    uint8_t tolerance() const { return tolerance_; }

    void reset() override {
        prevFrame_.clear();
        hasPrev_ = false;
        prevW_ = prevH_ = 0;
    }

    bool encode(const uint8_t* rgb24, uint16_t width, uint16_t height,
                bool forceKeyframe, std::vector<uint8_t>& out, bool& isKeyframeOut) override {
        size_t numPixels = static_cast<size_t>(width) * height;
        size_t totalBytes = numPixels * 3;
        bool useDelta = hasPrev_ && !forceKeyframe && prevW_ == width && prevH_ == height &&
                        prevFrame_.size() == totalBytes;
        isKeyframeOut = !useDelta;

        out.clear();
        if (out.capacity() < totalBytes / 2 + 64) {
            out.reserve(totalBytes / 2 + 64);
        }

        const int tol = static_cast<int>(tolerance_);
        auto closePixel = [tol](const uint8_t* a, size_t oa, const uint8_t* b, size_t ob) -> bool {
            if (tol == 0) {
                return a[oa] == b[ob] && a[oa + 1] == b[ob + 1] && a[oa + 2] == b[ob + 2];
            }
            int dr = static_cast<int>(a[oa]) - static_cast<int>(b[ob]);
            int dg = static_cast<int>(a[oa + 1]) - static_cast<int>(b[ob + 1]);
            int db = static_cast<int>(a[oa + 2]) - static_cast<int>(b[ob + 2]);
            return (dr >= -tol && dr <= tol) && (dg >= -tol && dg <= tol) && (db >= -tol && db <= tol);
        };

        size_t i = 0;
        while (i < numPixels) {
            if (useDelta) {
                size_t skip = 0;
                while (i + skip < numPixels && skip < 128) {
                    size_t off = (i + skip) * 3;
                    if (closePixel(rgb24, off, prevFrame_.data(), off)) {
                        skip++;
                    } else {
                        break;
                    }
                }
                if (skip > 0) {
                    out.push_back(static_cast<uint8_t>(skip - 1));
                    i += skip;
                    continue;
                }
            }

            // Encode run of similar pixels (max 128)
            size_t off = i * 3;
            uint8_t r = rgb24[off];
            uint8_t g = rgb24[off + 1];
            uint8_t b = rgb24[off + 2];
            uint8_t ref[3] = {r, g, b};
            size_t run = 1;
            while (i + run < numPixels && run < 128) {
                size_t roff = (i + run) * 3;
                if (closePixel(rgb24, roff, ref, 0)) {
                    run++;
                } else {
                    break;
                }
            }
            out.push_back(static_cast<uint8_t>(0x80 | (run - 1)));
            out.push_back(r);
            out.push_back(g);
            out.push_back(b);
            i += run;
        }

        prevFrame_.resize(totalBytes);
        std::memcpy(prevFrame_.data(), rgb24, totalBytes);
        prevW_ = width;
        prevH_ = height;
        hasPrev_ = true;
        return true;
    }

private:
    std::vector<uint8_t> prevFrame_;
    bool hasPrev_ = false;
    uint16_t prevW_ = 0;
    uint16_t prevH_ = 0;
    uint8_t tolerance_ = 0;
};

class DeltaRleDecoder final : public IVideoDecoder {
public:
    uint8_t codecId() const override { return protocol::VCODEC_DELTA_RLE; }
    const char* name() const override { return "DeltaRLE"; }
    void reset() override { hasFrame_ = false; }

    bool decode(const uint8_t* data, size_t len, bool isKeyframe,
                uint16_t width, uint16_t height, std::vector<uint8_t>& rgb24Out) override {
        const size_t numPixels = static_cast<size_t>(width) * height;
        const size_t totalBytes = numPixels * 3;
        if (!data || width == 0 || height == 0 || len == 0 || numPixels > (SIZE_MAX / 3)) {
            hasFrame_ = false;
            return false;
        }

        if (isKeyframe) {
            // A keyframe must describe every pixel; it may never contain delta skips.
            rgb24Out.assign(totalBytes, 0);
        } else if (!hasFrame_ || rgb24Out.size() != totalBytes) {
            hasFrame_ = false;
            return false;
        }

        size_t pos = 0;
        size_t px = 0;
        while (pos < len) {
            const uint8_t tag = data[pos++];
            const size_t count = static_cast<size_t>(tag & 0x7F) + 1;
            if (count > numPixels - px) {
                hasFrame_ = false;
                return false;
            }

            if ((tag & 0x80) == 0) {
                if (isKeyframe) {
                    hasFrame_ = false;
                    return false;
                }
                px += count;
            } else {
                if (pos + 3 > len) {
                    hasFrame_ = false;
                    return false;
                }
                const uint8_t r = data[pos++];
                const uint8_t g = data[pos++];
                const uint8_t b = data[pos++];
                for (size_t end = px + count; px < end; ++px) {
                    const size_t off = px * 3;
                    rgb24Out[off] = r;
                    rgb24Out[off + 1] = g;
                    rgb24Out[off + 2] = b;
                }
            }
        }

        if (px != numPixels) {
            hasFrame_ = false;
            return false;
        }
        hasFrame_ = true;
        return true;
    }

private:
    bool hasFrame_ = false;
};

inline std::unique_ptr<IVideoEncoder> createVideoEncoder(uint8_t codecId) {
    switch (codecId) {
        case protocol::VCODEC_RAW_RGB24: return std::make_unique<RawRgb24Encoder>();
        case protocol::VCODEC_DELTA_RLE:
        default: return std::make_unique<DeltaRleEncoder>();
    }
}

inline std::unique_ptr<IVideoDecoder> createVideoDecoder(uint8_t codecId) {
    switch (codecId) {
        case protocol::VCODEC_RAW_RGB24: return std::make_unique<RawRgb24Decoder>();
        case protocol::VCODEC_DELTA_RLE:
        default: return std::make_unique<DeltaRleDecoder>();
    }
}

} // namespace codecs
} // namespace conetbook
