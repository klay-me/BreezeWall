#include <cstdio>
#include <cmath>
#include <algorithm>
void u16(int n){putchar(n&255);putchar(n>>8&255);}
void u32(int n){u16(n);u16(n>>16);}
int pixel(double x,double y){
 if(hypot(std::max(0.,fabs(x-.5)-.25),std::max(0.,fabs(y-.5)-.25))>.25)return -1;
 if(y>.76-.085*sin(5*x+3))return 0x124c61;
 if(y>.62-.1*sin(5*x+2))return 0x18a2a3;
 if(y>.49-.105*sin(6*x))return 0x7aedd5;
 if(hypot(x-.67,y-.305)<.145)return 0xffdd84;
 return 0x112b40;
}
int main(){
 int sizes[]={16,24,32,48,64,128,256};int start=6+16*7;
 u16(0);u16(1);u16(7);
 for(int n:sizes){int bytes=40+4*n*n+((n+31)/32)*4*n;u16((n%256)*257);u16(0);u16(1);u16(32);u32(bytes);u32(start);start+=bytes;}
 for(int n:sizes){u32(40);u32(n);u32(2*n);u16(1);u16(32);u32(0);u32(n*n*4);for(int j=0;j<4;j++)u32(0);
  for(int j=n-1;j>=0;j--)for(int i=0;i<n;i++){
    int c[3]={},a=0;
    for(int k=0;k<16;k++){int p=pixel((i+(k%4+.5)/4)/n,(j+(k/4+.5)/4)/n);if(p==-1)continue;
      ++a;for(int z=0;z<3;z++)c[z]+=(p>>(8*z))&255;
    }
    for(int z:c)putchar(a?z/a:0);putchar(a*255/16);
  }
  for(int i=0;i<n*((n+31)/32);i++)u32(0);
 }
}
