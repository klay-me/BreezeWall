#pragma once
#include <cstdint>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <cmath>
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
}
inline void checked(int n, const char* op) {
    if(n<0){char msg[128]={}; av_strerror(n,msg,sizeof(msg));throw std::runtime_error(std::string(op)+": "+msg);}
}
// A MOV sample has big-endian lengths, followed by one or more HEVC NALs.
// Drop whole samples only if every VCL NAL belongs to a higher temporal layer.
// Keep all random-access points, in-band parameter changes and malformed samples.
inline bool needed(const uint8_t* p, size_t n, int ls, int layers) {
    bool vcl=false;
    while(n){
        if(n<(unsigned)ls || ls<1 || ls>4) return true;
        size_t len=0;
        for(int j=0;j<ls;j++)len=(len<<8)|*p++;
        n-=ls;
        if(len<2 || len>n || (p[0]&0x81) || (p[1]&0xf8))return true;
        int type=(p[0]>>1)&63;
        if(type<=31){
            if(type>=16 || (p[1]&7)<=layers)return true;
            vcl=true;
        } else if(type<=34)return true;
        p+=len;n-=len;
    }
    return !vcl;
}
struct Reader {
    AVFormatContext* fmt=nullptr;
    AVCodecContext* dec=nullptr;
    AVPacket* pkt=av_packet_alloc();
    AVFrame* frame=av_frame_alloc();
    int idx=-1,ls=0,layers=0,sourceLayers=0;
    int64_t count=0,kept=0;
    double fps=0, seconds=0;
    bool drain=false,compactPool=false;
    Reader()=default;
    Reader(const Reader&)=delete;
    ~Reader(){
        av_frame_free(&frame); av_packet_free(&pkt);
        avcodec_free_context(&dec); avformat_close_input(&fmt);
    }
    void open(const char* path, int cap, AVBufferRef* hw=nullptr,bool compact=true){
        if(!pkt||!frame)throw std::bad_alloc();
        AVDictionary* opt=nullptr;
        av_dict_set(&opt,"protocol_whitelist","file",0);
        av_dict_set(&opt,"enable_drefs","0",0);
        int rc=avformat_open_input(&fmt,path,av_find_input_format("mov"),&opt);
        av_dict_free(&opt);
        checked(rc,"open MOV/MP4");
        checked(avformat_find_stream_info(fmt,nullptr),"streams");
        const AVCodec* codec=nullptr;
        idx=av_find_best_stream(fmt,AVMEDIA_TYPE_VIDEO,-1,-1,&codec,0);
        checked(idx,"H264/HEVC video");
        auto s=fmt->streams[idx];auto c=s->codecpar;
        if(c->width<1||c->width>8192||c->height<1||c->height>8192)throw std::runtime_error("invalid dimensions");
        dec=avcodec_alloc_context3(codec);
        if(!dec)throw std::bad_alloc();
        checked(avcodec_parameters_to_context(dec,c),"parameters");
        dec->pkt_timebase=s->time_base;
        dec->thread_count=hw?1:4;
        dec->thread_type=hw?0:FF_THREAD_SLICE;
        if(hw){
            dec->hw_device_ctx=av_buffer_ref(hw);
            if(!dec->hw_device_ctx)throw std::bad_alloc();
            dec->opaque=compact?this:nullptr;
            dec->get_format=[](AVCodecContext* ctx,const AVPixelFormat* f){
                for(;*f!=AV_PIX_FMT_NONE;f++)if(*f==AV_PIX_FMT_D3D11){
                    auto self=static_cast<Reader*>(ctx->opaque);
                    if(self)self->compactPool=false;
                    // 5-layer aerials use six pictures at <=60 fps on the tested UHD.
                    // Leave two extra surfaces. Other streams retain the original sizes.
                    if(self && self->layers && ctx->width==3840 && ctx->height==2160 &&
                        ctx->has_b_frames<=4 && std::abs(self->fps-240)<1){
                        AVBufferRef* pool=nullptr;
                        if(avcodec_get_hw_frames_parameters(ctx,ctx->hw_device_ctx,*f,&pool)>=0){
                            auto params=(AVHWFramesContext*)pool->data;
                            const bool aerial=self->sourceLayers==5 && self->layers<=3 && ctx->has_b_frames==4;
                            params->initial_pool_size=aerial?8:10;
                            if(av_hwframe_ctx_init(pool)>=0){ctx->hw_frames_ctx=pool;self->compactPool=true;}
                            else av_buffer_unref(&pool);
                        }
                    }
                    return *f;
                }
                return AV_PIX_FMT_NONE;
            };
        }
        fps=av_q2d(s->avg_frame_rate);
        if(!(fps>0 && fps<1000))fps=30;
        auto ex=c->extradata;
        if(c->codec_id==AV_CODEC_ID_HEVC && fps>100 && ex && c->extradata_size>=23 && ex[0]==1){
            int nt=(ex[21]>>3)&7;
            ls=(ex[21]&3)+1;
            // Stop at the lowest decodable layer that still supplies the
            // requested rate. A 90 Hz output needs the 119.88 Hz layer.
            if(nt>=4 && nt<=7){
                sourceLayers=layers=nt;
                double rate=fps;
                while(layers>1 && rate/2>=cap-0.5){rate/=2; --layers;}
            }
        }
        checked(avcodec_open2(dec,codec,nullptr),"decoder");
    }
    double decodedRate()const{return fps/(1<<(sourceLayers-layers));}
    void rewindVideo(){
        auto s=fmt->streams[idx];
        checked(av_seek_frame(fmt,idx,s->start_time==AV_NOPTS_VALUE?0:s->start_time,AVSEEK_FLAG_BACKWARD),"loop");
        avcodec_flush_buffers(dec);drain=false;seconds=0;
    }
    bool sample(){
        for(;;){
            int r=av_read_frame(fmt,pkt);
            if(r==AVERROR_EOF)return false;
            checked(r,"read");
            if(pkt->stream_index==idx){
                ++count;
                if(!layers || (pkt->flags&AV_PKT_FLAG_KEY) || needed(pkt->data,pkt->size,ls,layers)){
                    ++kept;return true;
                }
            }
            av_packet_unref(pkt);
        }
    }
    bool next(){
        for(;;){
            int r=avcodec_receive_frame(dec,frame);
            if(!r){
                if(frame->best_effort_timestamp!=AV_NOPTS_VALUE)
                    seconds=frame->best_effort_timestamp*av_q2d(fmt->streams[idx]->time_base);
                else seconds+=1/fps;
                return true;
            }
            if(r==AVERROR_EOF)return false;
            if(r!=AVERROR(EAGAIN))checked(r,"decode");
            if(drain)return false;
            drain=!sample();
            int ret=avcodec_send_packet(dec,drain?nullptr:pkt);
            av_packet_unref(pkt);
            checked(ret,"packet");
        }
    }
};
