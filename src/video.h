#pragma once
#include "reader.h"
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include <memory>
#include <chrono>
extern "C" {
#include <libavutil/hwcontext_d3d11va.h>
#include <libswscale/swscale.h>
}
using Microsoft::WRL::ComPtr;
namespace rates {
inline constexpr int options[]={30,60,90,120};
inline constexpr int low=options[0],normal=options[1];
static inline int saved(const std::wstring& value){
    for(int rate:options)if(value==std::to_wstring(rate))return rate;
    return normal;
}
}
inline void dx(HRESULT r,const char* what) {
    if(FAILED(r)){char buf[128];snprintf(buf,sizeof buf,"%s [%08lX]",what,(unsigned long)r);throw std::runtime_error(buf);}
}
inline RECT crop(int sw,int sh,int dw,int dh){
    double scale=std::min(double(sw)/dw,double(sh)/dh);
    int x=std::max(0,(sw-int(dw*scale+0.5))/2)&~1;
    int y=std::max(0,(sh-int(dh*scale+0.5))/2)&~1;
    return {x,y,sw-x,sh-y};
}
struct Device {
    AVBufferRef* ref=nullptr;
    ~Device(){av_buffer_unref(&ref);}
};
struct Player {
    HWND wnd;
    Device gpu;
    Reader r;
    AVD3D11VADeviceContext* d=nullptr;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11VideoProcessorEnumerator> formats;
    ComPtr<ID3D11VideoProcessor> proc;
    ComPtr<ID3D11VideoProcessorOutputView> out;
    ComPtr<ID3D11Texture2D> back,intermediate;
    // D3D11VA usually hands us slices of a single decoder texture array.
    // Keep views, never AVFrames, so reference pictures can be reused immediately.
    ComPtr<ID3D11Texture2D> inputTexture;
    std::vector<ComPtr<ID3D11VideoProcessorInputView>> inputs;
    SwsContext* scaler=nullptr;
    std::vector<uint8_t> rgb;
    int w,h,softW=0,softH=0,limit;
    unsigned number=0;
    bool ready=false,dimmed=false;
    double start=0,when=0,last=-1,base=0;
    double presented=0,scheduled=0;
    Player(HWND win,int cap):wnd(win),limit(cap){
        RECT rc{};GetClientRect(win,&rc);w=rc.right;h=rc.bottom;
        if(w<1||h<1)throw std::runtime_error("Empty desktop");
    }
    ~Player(){sws_freeContext(scaler);}
    void open(const char* file,bool hw,double pos=0,bool compact=true){
        if(hw){
            checked(av_hwdevice_ctx_create(&gpu.ref,AV_HWDEVICE_TYPE_D3D11VA,nullptr,nullptr,0),"D3D11VA");
            d=(AVD3D11VADeviceContext*)((AVHWDeviceContext*)gpu.ref->data)->hwctx;
            if(!d->video_device||!d->video_context)throw std::runtime_error("No video processor");
        }
        r.open(file,limit,gpu.ref,compact);
        if(pos>1){
            auto s=r.fmt->streams[r.idx];
            if(av_seek_frame(r.fmt,r.idx,(int64_t)(pos/av_q2d(s->time_base)),AVSEEK_FLAG_BACKWARD)>=0)avcodec_flush_buffers(r.dec);
        }
        if(!r.next())throw std::runtime_error("Empty video");
        if(hw){
            setupDX();
        }
        // Display first frame immediately, then schedule by original presentation times.
        base=r.seconds;render();last=presented=scheduled=base;ready=false;
    }
    void setupDX(){
        auto f=r.frame;
        if(f->format!=AV_PIX_FMT_D3D11)throw std::runtime_error("Not a D3D11 surface");
        ComPtr<IDXGIDevice> dev;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
        dx(d->device->QueryInterface(IID_PPV_ARGS(&dev)),"DXGI");
        dx(dev->GetAdapter(&adapter),"GPU");
        dx(adapter->GetParent(IID_PPV_ARGS(&factory)),"Factory");
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferDesc.Width=w;sd.BufferDesc.Height=h;
        sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;sd.SampleDesc.Count=1;
        sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=1;
        sd.OutputWindow=wnd;sd.Windowed=TRUE;sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        dx(factory->CreateSwapChain(d->device,&sd,&swap),"Swap chain");
        factory->MakeWindowAssociation(wnd,DXGI_MWA_NO_ALT_ENTER|DXGI_MWA_NO_WINDOW_CHANGES);
        dx(swap->GetBuffer(0,IID_PPV_ARGS(&back)),"Buffer");
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC cd{};
        cd.InputFrameFormat=D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        cd.InputFrameRate=cd.OutputFrameRate={UINT(limit),1};
        cd.InputWidth=f->width;cd.InputHeight=f->height;
        cd.OutputWidth=w;cd.OutputHeight=h;cd.Usage=D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
        dx(d->video_device->CreateVideoProcessorEnumerator(&cd,&formats),"Video modes");
        dx(d->video_device->CreateVideoProcessor(formats.Get(),0,&proc),"Video processor");
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC od{};
        od.ViewDimension=D3D11_VPOV_DIMENSION_TEXTURE2D;
        if(FAILED(d->video_device->CreateVideoProcessorOutputView(back.Get(),formats.Get(),&od,&out))){
            D3D11_TEXTURE2D_DESC desc{};back->GetDesc(&desc);desc.MiscFlags=0;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
            dx(d->device->CreateTexture2D(&desc,nullptr,&intermediate),"Output texture");
            dx(d->video_device->CreateVideoProcessorOutputView(intermediate.Get(),formats.Get(),&od,&out),"Output view");
        }
        auto ctx=d->video_context;auto vp=proc.Get();
        RECT src=crop(f->width,f->height,w,h),dst={0,0,w,h};
        ctx->VideoProcessorSetStreamFrameFormat(vp,0,D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
        ctx->VideoProcessorSetStreamAutoProcessingMode(vp,0,FALSE);
        ctx->VideoProcessorSetStreamSourceRect(vp,0,TRUE,&src);
        ctx->VideoProcessorSetStreamDestRect(vp,0,TRUE,&dst);
        ctx->VideoProcessorSetOutputTargetRect(vp,TRUE,&dst);
        D3D11_VIDEO_PROCESSOR_COLOR_SPACE color{};
        color.YCbCr_Matrix=1;color.Nominal_Range=f->color_range==AVCOL_RANGE_JPEG?2:1;
        ctx->VideoProcessorSetStreamColorSpace(vp,0,&color);
        color.Nominal_Range=2;
        ctx->VideoProcessorSetOutputColorSpace(vp,&color);
    }
    ID3D11VideoProcessorInputView* inputView(AVFrame* f){
        auto texture=reinterpret_cast<ID3D11Texture2D*>(f->data[0]);
        UINT slice=UINT(uintptr_t(f->data[1]));
        if(inputTexture.Get()!=texture){
            inputs.clear();
            inputTexture=texture;
        }
        if(slice>=D3D11_REQ_TEXTURE2D_ARRAY_AXIS_DIMENSION)throw std::runtime_error("Invalid decoder slice");
        if(inputs.size()<=slice)inputs.resize(slice+1);
        auto& view=inputs[slice];
        if(!view){
            D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC desc{};
            desc.ViewDimension=D3D11_VPIV_DIMENSION_TEXTURE2D;
            desc.Texture2D.ArraySlice=slice;
            dx(d->video_device->CreateVideoProcessorInputView(texture,formats.Get(),&desc,&view),"Input view");
        }
        return view.Get();
    }
    void render(){
        auto f=r.frame;
        if(d){
            if(f->format!=AV_PIX_FMT_D3D11)throw std::runtime_error("Format change");
            D3D11_VIDEO_PROCESSOR_STREAM s{};s.Enable=TRUE;s.pInputSurface=inputView(f);
            dx(d->video_context->VideoProcessorBlt(proc.Get(),out.Get(),number++,1,&s),"Video blit");
            if(intermediate)d->device_context->CopyResource(back.Get(),intermediate.Get());
            dx(swap->Present(0,0),"Present");
        }else{
            // On a 4K display the fallback should not shrink a 4K movie to
            // 1080p and then stretch it back. Frame pacing is independent.
            const double fit=std::max(double(w)/f->width,double(h)/f->height);
            double k=std::min({1.,fit,3840./f->width,2160./f->height});
            softW=int(f->width*k)&~1;softH=int(f->height*k)&~1;
            if(!softW||!softH)throw std::runtime_error("Bad source");
            scaler=sws_getCachedContext(scaler,f->width,f->height,(AVPixelFormat)f->format,softW,softH,AV_PIX_FMT_BGRA,SWS_FAST_BILINEAR,nullptr,nullptr,nullptr);
            if(!scaler)throw std::runtime_error("Software scaler");
            rgb.resize(softW*softH*4+64);
            uint8_t* pixels[4]={rgb.data()};int strides[4]={softW*4};
            checked(sws_scale(scaler,f->data,f->linesize,0,f->height,pixels,strides),"Scale");
            HDC dc=GetDC(wnd);paint(dc);ReleaseDC(wnd,dc);
        }
    }
    void paint(HDC dc){
        if(rgb.empty())return;
        BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=softW;
        bi.bmiHeader.biHeight=-softH;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
        auto a=crop(softW,softH,w,h);
        StretchDIBits(dc,0,0,w,h,a.left,a.top,a.right-a.left,a.bottom-a.top,rgb.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
    }
    void resume(){start=0;}
    int displayCap() const {return dimmed?std::min(limit,rates::low):limit;}
    // Returns seconds to next wake. Never decode in a busy loop to catch up after sleep.
    double tick(double now){
        if(!start)start=now-(presented-base);
        if(!ready){
            using Clock=std::chrono::steady_clock;
            const auto before=Clock::now();
            const int cap=displayCap();
            const double interval=1./cap;
            // For a non-integral ratio (notably 119.88 -> 90), accumulate
            // presentation deadlines independently of the chosen source PTS.
            // Pick the nearest real frame and keep the original media speed.
            const double decoded=r.decodedRate();
            const bool sample=decoded>cap+.5;
            const double halfStep=.5/decoded;
            const double target=presented+interval;
            int skipped=0;
            do{
                if(!r.next()){
                    r.rewindVideo();
                    if(!r.next())throw std::runtime_error("Loop failed");
                    base=r.seconds;start=now+interval;last=base-1;scheduled=base;
                    break;
                }
                if(++skipped>500)throw std::runtime_error("Bad timestamps");
                scheduled=sample&&std::abs(r.seconds-target)<=halfStep+.0001?target:r.seconds;
            }while(r.seconds>=last && (sample?r.seconds<target-halfStep-.0001:r.seconds-last<interval-.0006));
            // Packet reads, decoding and seeking are part of the frame budget.
            now+=std::chrono::duration<double>(Clock::now()-before).count();
            ready=true;
        }
        when=start+scheduled-base;
        if(now<when-.0003)return when-now;
        if(now-when>.12)start+=now-when;
        render();last=r.seconds;presented=scheduled;ready=false;
        return 0;
    }
};
