#include "reader.h"
#include <cstdio>
#include <cstring>
#include <cassert>
static void compare(AVFrame* a,AVFrame* b){
    assert(a->width==3840 && b->width==3840 && a->height==2160 && b->height==2160);
    assert(a->format==b->format && a->format==AV_PIX_FMT_YUV420P10LE);
    assert(a->pts==b->pts && !a->decode_error_flags && !b->decode_error_flags);
    for(int j=0;j<3;j++)for(int y=0;y<(j?1080:2160);++y)
        assert(!memcmp(a->data[j]+y*a->linesize[j],b->data[j]+y*b->linesize[j],j?3840:7680));
}
int main(int argc,char** argv){
 for(int i=1;i<argc;++i){
    Reader a,b;a.open(argv[i],30);b.open(argv[i],1000);b.layers=0;
    int n=0;
    for(double pos:{0.,.55,.995}){
        for(auto r:{&a,&b}){
            auto s=r->fmt->streams[r->idx];
            checked(av_seek_frame(r->fmt,r->idx,int64_t(pos*s->duration),AVSEEK_FLAG_BACKWARD),"seek");
            avcodec_flush_buffers(r->dec);r->drain=false;
        }
        for(int k=0;k<6;k++){
            assert(a.next());
            do{assert(b.next());}while(b.frame->pts<a.frame->pts);
            compare(a.frame,b.frame);++n;
        }
    }
    printf("%.6s PASS %d identical reference frames\n",strrchr(argv[i],'/')+1,n);fflush(stdout);
 }
}
