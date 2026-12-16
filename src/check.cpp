#include "reader.h"
#include <cstdio>
int main(int argc,char**argv){
 for(int i=1;i<argc;i++){
    Reader r;r.open(argv[i],30);
    int n=0;double last=-1;
    while(n<45&&r.next()){
        if(r.seconds<=last||r.frame->decode_error_flags)return 2;
        last=r.seconds;++n;
    }
    while(r.sample())av_packet_unref(r.pkt);
    auto total=r.count,kept=r.kept;
    r.rewindVideo(); if(!r.next()||r.seconds>0.1)return 3;
    printf("%.6s %.2f %d layers %lld/%lld = %.2f fps, 45 frames %.3fs, loop %.3fs\n",strrchr(argv[i],'/')+1,r.fps,r.layers,(long long)kept,(long long)total,r.fps*kept/total,last,r.seconds);
    fflush(stdout);
 }
}
