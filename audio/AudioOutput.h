#pragma once

#include <cstdint>
#include <vector>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <mmsystem.h>
#endif

namespace conetbook {
namespace audio {

class AudioOutput {
public:
    AudioOutput() = default;
    ~AudioOutput() { close(); }

    bool open(uint16_t sampleRate, uint8_t channels) {
        close();
        sampleRate_ = sampleRate;
        channels_ = channels;
#ifdef _WIN32
        WAVEFORMATEX wfx{};
        wfx.wFormatTag = WAVE_FORMAT_PCM;
        wfx.nChannels = channels;
        wfx.nSamplesPerSec = sampleRate;
        wfx.wBitsPerSample = 16;
        wfx.nBlockAlign = (wfx.nChannels * wfx.wBitsPerSample) / 8;
        wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
        if (waveOutOpen(&hWaveOut_, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            hWaveOut_ = nullptr;
            return false;
        }
#endif
        opened_ = true;
        return true;
    }

    void writeSamples(const int16_t* pcm, size_t numSamples) {
        if (!opened_ || !pcm || numSamples == 0) return;
        samplesPlayed_ += numSamples;
#ifdef _WIN32
        if (!hWaveOut_) return;
        // Ring of 4 headers for minimal buffering on Windows 7
        WAVEHDR& hdr = headers_[hdrIdx_];
        if (hdr.dwFlags & WHDR_PREPARED) {
            waveOutUnprepareHeader(hWaveOut_, &hdr, sizeof(WAVEHDR));
        }
        auto& buf = buffers_[hdrIdx_];
        buf.assign(pcm, pcm + numSamples);
        hdr = {};
        hdr.lpData = reinterpret_cast<LPSTR>(buf.data());
        hdr.dwBufferLength = static_cast<DWORD>(buf.size() * sizeof(int16_t));
        waveOutPrepareHeader(hWaveOut_, &hdr, sizeof(WAVEHDR));
        waveOutWrite(hWaveOut_, &hdr, sizeof(WAVEHDR));
        hdrIdx_ = (hdrIdx_ + 1) % NUM_BUFFERS;
#endif
    }

    void close() {
#ifdef _WIN32
        if (hWaveOut_) {
            waveOutReset(hWaveOut_);
            for (int i = 0; i < NUM_BUFFERS; ++i) {
                if (headers_[i].dwFlags & WHDR_PREPARED) {
                    waveOutUnprepareHeader(hWaveOut_, &headers_[i], sizeof(WAVEHDR));
                }
            }
            waveOutClose(hWaveOut_);
            hWaveOut_ = nullptr;
        }
#endif
        opened_ = false;
    }

    bool isOpen() const { return opened_; }
    uint64_t samplesPlayed() const { return samplesPlayed_; }

private:
    bool opened_ = false;
    uint16_t sampleRate_ = 24000;
    uint8_t channels_ = 2;
    uint64_t samplesPlayed_ = 0;
#ifdef _WIN32
    static constexpr int NUM_BUFFERS = 4;
    HWAVEOUT hWaveOut_ = nullptr;
    WAVEHDR headers_[NUM_BUFFERS]{};
    std::vector<int16_t> buffers_[NUM_BUFFERS];
    int hdrIdx_ = 0;
#endif
};

} // namespace audio
} // namespace conetbook
