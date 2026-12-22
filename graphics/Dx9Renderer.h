#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <vector>
#include <algorithm>
#include "../shared/Timing.h"

namespace conetbook { namespace graphics {

class Dx9Renderer {
public:
    Dx9Renderer() = default;
    ~Dx9Renderer() { shutdown(); }

    bool init(HWND hwnd, uint16_t width, uint16_t height) {
        hwnd_ = hwnd; width_ = width; height_ = height;
        d3d_ = Direct3DCreate9(D3D_SDK_VERSION);
        if (!d3d_) return false;
        ZeroMemory(&pp_, sizeof(pp_));
        RECT rc{}; GetClientRect(hwnd_, &rc);
        pp_.Windowed = TRUE;
        pp_.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp_.BackBufferFormat = D3DFMT_UNKNOWN;
        pp_.BackBufferWidth = std::max<LONG>(1, rc.right - rc.left);
        pp_.BackBufferHeight = std::max<LONG>(1, rc.bottom - rc.top);
        pp_.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
        HRESULT hr = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd_,
            D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp_, &device_);
        if (FAILED(hr)) {
            hr = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd_,
                D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp_, &device_);
        }
        if (FAILED(hr)) return false;
        if (FAILED(device_->CreateTexture(width_, height_, 1, 0, D3DFMT_X8R8G8B8,
                                          D3DPOOL_MANAGED, &texture_, nullptr))) return false;
        device_->SetRenderState(D3DRS_LIGHTING, FALSE);
        device_->SetRenderState(D3DRS_ZENABLE, FALSE);
        device_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        initialized_ = true;
        return true;
    }

    bool renderFrame(const uint8_t* rgb, uint16_t width, uint16_t height,
                     int viewW, int viewH, const PerformanceStats& stats, bool showOverlay) {
        if (!initialized_ || !rgb || width != width_ || height != height_) return false;
        HRESULT coop = device_->TestCooperativeLevel();
        if (coop == D3DERR_DEVICELOST) return false;
        if (coop == D3DERR_DEVICENOTRESET) {
            RECT rc{}; GetClientRect(hwnd_, &rc);
            pp_.BackBufferWidth = std::max<LONG>(1, rc.right - rc.left);
            pp_.BackBufferHeight = std::max<LONG>(1, rc.bottom - rc.top);
            if (FAILED(device_->Reset(&pp_))) return false;
        }
        D3DLOCKED_RECT lock{};
        if (FAILED(texture_->LockRect(0, &lock, nullptr, 0))) return false;
        for (unsigned y=0; y<height_; ++y) {
            uint32_t* dst = reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(lock.pBits) + y*lock.Pitch);
            const uint8_t* src = rgb + static_cast<size_t>(y)*width_*3;
            for (unsigned x=0; x<width_; ++x)
                dst[x] = 0xFF000000u | (static_cast<uint32_t>(src[x*3])<<16) |
                         (static_cast<uint32_t>(src[x*3+1])<<8) | src[x*3+2];
        }
        texture_->UnlockRect(0);
        device_->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0,0,0), 1.0f, 0);
        if (SUCCEEDED(device_->BeginScene())) {
            struct V { float x,y,z,rhw,u,v; };
            const float va = static_cast<float>(width_)/height_;
            const float wa = static_cast<float>(std::max(1,viewW))/std::max(1,viewH);
            float x0=0,y0=0,x1=static_cast<float>(viewW),y1=static_cast<float>(viewH);
            if (wa > va) { float w=viewH*va; x0=(viewW-w)*0.5f; x1=x0+w; }
            else if (wa < va) { float h=viewW/va; y0=(viewH-h)*0.5f; y1=y0+h; }
            V q[]={{x0-0.5f,y0-0.5f,0,1,0,0},{x1-0.5f,y0-0.5f,0,1,1,0},
                   {x0-0.5f,y1-0.5f,0,1,0,1},{x1-0.5f,y1-0.5f,0,1,1,1}};
            device_->SetTexture(0, texture_);
            device_->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
            device_->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
            device_->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1);
            device_->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(V));
            if (showOverlay) {
                float fill=std::max(0.0f,std::min(1.0f,stats.fps/60.0f));
                V bar[]={{8,8,0,1,0,0},{8+static_cast<float>(viewW)*0.25f,8,0,1,0,0},
                         {8,24,0,1,0,0},{8+static_cast<float>(viewW)*0.25f,24,0,1,0,0}};
                device_->SetTexture(0,nullptr);
                device_->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
                device_->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
                device_->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
                device_->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
                device_->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
                struct C { float x,y,z,rhw; DWORD c; };
                C bg[]={{8,8,0,1,D3DCOLOR_ARGB(180,12,32,52)},
                        {8+viewW*0.25f,8,0,1,D3DCOLOR_ARGB(180,12,32,52)},
                        {8,24,0,1,D3DCOLOR_ARGB(180,12,32,52)},
                        {8+viewW*0.25f,24,0,1,D3DCOLOR_ARGB(180,12,32,52)}};
                C fg[]={{8,8,0,1,D3DCOLOR_ARGB(245,30,200,250)},
                        {8+viewW*0.25f*fill,8,0,1,D3DCOLOR_ARGB(245,30,200,250)},
                        {8,24,0,1,D3DCOLOR_ARGB(245,30,200,250)},
                        {8+viewW*0.25f*fill,24,0,1,D3DCOLOR_ARGB(245,30,200,250)}};
                device_->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE);
                device_->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,bg,sizeof(C));
                device_->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,fg,sizeof(C));
                device_->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);
            }
            device_->EndScene();
        }
        return SUCCEEDED(device_->Present(nullptr,nullptr,nullptr,nullptr));
    }

    void shutdown() {
        initialized_=false;
        if(texture_){texture_->Release();texture_=nullptr;}
        if(device_){device_->Release();device_=nullptr;}
        if(d3d_){d3d_->Release();d3d_=nullptr;}
    }
private:
    HWND hwnd_=nullptr; uint16_t width_=0,height_=0;
    IDirect3D9* d3d_=nullptr; IDirect3DDevice9* device_=nullptr;
    IDirect3DTexture9* texture_=nullptr; D3DPRESENT_PARAMETERS pp_{};
    bool initialized_=false;
};

}}
#endif
