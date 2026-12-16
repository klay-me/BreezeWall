#include "reader.h"
#include <cassert>
#include <cstdio>
int main(int argc,char**argv){
 unsigned char truncated[]={0,0,0,10,2,4},one[]={0,0,0,2,6,4},two[]={0,0,0,2,6,4,0,0,0,2,6,1};
 assert(needed(truncated,sizeof truncated,4,2));assert(!needed(one,sizeof one,4,2));assert(needed(two,sizeof two,4,2));
 for(int i=1;i<argc;++i)for(int cap:{15,30,60}){
    Reader r;r.open(argv[i],cap);auto s=r.fmt->streams[r.idx];
    for(int j=0;j<2;j++){
        checked(av_seek_frame(r.fmt,r.idx,s->duration-(int64_t)(0.08/av_q2d(s->time_base)),AVSEEK_FLAG_BACKWARD),"seek");
        avcodec_flush_buffers(r.dec);double prev=-1;
        int n=0;
        while(r.next()){
            assert(r.frame->decode_error_flags==0&&r.seconds>prev);
            assert(++n<1000);prev=r.seconds;
        }
        assert(n>0);r.rewindVideo();assert(r.next()&&r.seconds==0);
        for(int k=1;k<=4;k++){assert(r.next());assert(fabs(r.seconds-k/double(cap))<.003);}
    }
    printf("%.6s: %d fps EOF and loop x2 OK\n",strrchr(argv[i],'/')+1,cap);fflush(stdout);
 }
}
