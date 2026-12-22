#pragma once

#include <cstdint>
#include <string>
#include <cstdio>
#include "../shared/Timing.h"

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <GL/gl.h>
#endif

namespace conetbook {
namespace graphics {

struct GlCapabilities {
    std::string vendor;
    std::string renderer;
    std::string version;
    int maxTextureSize = 2048;
    bool supportsNpot = false;
    bool openGl14OrBetter = false;
    bool dxvaVerified = false; // Explicitly false until verified on physical GMA 3150
};

inline uint32_t nextPowerOfTwo(uint32_t v) {
    if (v == 0) return 1;
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return v + 1;
}

class Gl14Renderer {
public:
    Gl14Renderer() = default;
    ~Gl14Renderer() { shutdown(); }

    bool init(uint16_t videoW, uint16_t videoH) {
        videoW_ = videoW;
        videoH_ = videoH;
        texW_ = static_cast<uint16_t>(nextPowerOfTwo(videoW));
        texH_ = static_cast<uint16_t>(nextPowerOfTwo(videoH));

#ifdef _WIN32
        const char* v = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
        const char* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        const char* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const char* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        caps_.vendor = v ? v : "Unknown";
        caps_.renderer = r ? r : "Unknown";
        caps_.version = ver ? ver : "1.1";
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &caps_.maxTextureSize);
        if (ext && std::string(ext).find("GL_ARB_texture_non_power_of_two") != std::string::npos) {
            caps_.supportsNpot = true;
        }
        int glMajor = 0, glMinor = 0;
        if (std::sscanf(caps_.version.c_str(), "%d.%d", &glMajor, &glMinor) == 2) {
            caps_.openGl14OrBetter = (glMajor > 1) || (glMajor == 1 && glMinor >= 4);
        } else {
            caps_.openGl14OrBetter = false;
        }

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_BLEND);
        glEnable(GL_TEXTURE_2D);

        glGenTextures(1, &texId_);
        glBindTexture(GL_TEXTURE_2D, texId_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        // Allocate POT texture (1024x1024 for 1024x600 on Intel GMA 3150)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, texW_, texH_, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
#else
        caps_.vendor = "Headless";
        caps_.renderer = "Software-Stub";
        caps_.version = "1.4 (simulated)";
        caps_.maxTextureSize = 2048;
#endif
        initialized_ = true;
        return true;
    }

    void renderFrame(const uint8_t* rgb24, uint16_t width, uint16_t height,
                     int viewW, int viewH, const PerformanceStats& stats, bool showOverlay) {
        if (!initialized_) return;
#ifdef _WIN32
        if (rgb24 && width <= texW_ && height <= texH_) {
            glBindTexture(GL_TEXTURE_2D, texId_);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb24);
        }

        glViewport(0, 0, viewW, viewH);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0.0, 1.0, 1.0, 0.0, -1.0, 1.0);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        float uMax = static_cast<float>(width) / static_cast<float>(texW_);
        float vMax = static_cast<float>(height) / static_cast<float>(texH_);

        // Aspect-ratio preserving fit with centered black bars (letterbox/pillarbox)
        float videoAspect = (height > 0) ? (static_cast<float>(width) / static_cast<float>(height)) : 1.0f;
        float viewAspect = (viewH > 0) ? (static_cast<float>(viewW) / static_cast<float>(viewH)) : videoAspect;
        float x0 = 0.0f, y0 = 0.0f, x1 = 1.0f, y1 = 1.0f;
        if (viewAspect > videoAspect) {
            // Pillarbox (bars on left/right)
            float normW = videoAspect / viewAspect;
            x0 = (1.0f - normW) * 0.5f;
            x1 = x0 + normW;
        } else if (viewAspect < videoAspect) {
            // Letterbox (bars on top/bottom)
            float normH = viewAspect / videoAspect;
            y0 = (1.0f - normH) * 0.5f;
            y1 = y0 + normH;
        }

        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, texId_);
        glColor3f(1.0f, 1.0f, 1.0f);
        glBegin(GL_QUADS);
            glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
            glTexCoord2f(uMax, 0.0f); glVertex2f(x1, y0);
            glTexCoord2f(uMax, vMax); glVertex2f(x1, y1);
            glTexCoord2f(0.0f, vMax); glVertex2f(x0, y1);
        glEnd();

        if (showOverlay) {
            // Lightweight Win7 Aero-inspired cyan/blue status bar at top-left
            glDisable(GL_TEXTURE_2D);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glColor4f(0.05f, 0.14f, 0.24f, 0.72f);
            glBegin(GL_QUADS);
                glVertex2f(0.01f, 0.01f);
                glVertex2f(0.28f, 0.01f);
                glVertex2f(0.28f, 0.055f);
                glVertex2f(0.01f, 0.055f);
            glEnd();
            // Health indicator bar (cyan -> amber -> red based on RTT/loss)
            float r = (stats.packetLossPct > 5.0f) ? 0.95f : 0.12f;
            float g = (stats.packetLossPct > 5.0f) ? 0.35f : 0.78f;
            float b = (stats.packetLossPct > 5.0f) ? 0.25f : 0.98f;
            float fill = (stats.fps > 60.0f) ? 1.0f : (stats.fps / 60.0f);
            glColor4f(r, g, b, 0.95f);
            glBegin(GL_QUADS);
                glVertex2f(0.015f, 0.022f);
                glVertex2f(0.015f + 0.25f * fill, 0.022f);
                glVertex2f(0.015f + 0.25f * fill, 0.043f);
                glVertex2f(0.015f, 0.043f);
            glEnd();
            glDisable(GL_BLEND);
        }
#else
        (void)rgb24; (void)width; (void)height; (void)viewW; (void)viewH; (void)stats; (void)showOverlay;
#endif
    }

    void shutdown() {
#ifdef _WIN32
        if (texId_ != 0) {
            glDeleteTextures(1, &texId_);
            texId_ = 0;
        }
#endif
        initialized_ = false;
    }

    const GlCapabilities& capabilities() const { return caps_; }
    uint16_t textureWidth() const { return texW_; }
    uint16_t textureHeight() const { return texH_; }

private:
    bool initialized_ = false;
    uint16_t videoW_ = 1024;
    uint16_t videoH_ = 600;
    uint16_t texW_ = 1024;
    uint16_t texH_ = 1024;
    GlCapabilities caps_;
#ifdef _WIN32
    GLuint texId_ = 0;
#endif
};

} // namespace graphics
} // namespace conetbook
