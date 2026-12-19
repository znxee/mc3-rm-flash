// Pad reading, original against native: same raw pad values in, same 256 key bytes out.
#define main compare_main
#include "main.cpp"
#undef main
int main(int c,char **v){ // ELF, native movie, native ELF, symbols
    static Native n;n.common(v[1]);n.load(v+2);EE &e=n.e;
    // undo the traps of the original input code only: it is what we compare with
    auto d=slurp(v[1]);u32 ph=*(u32*)&d[28];for(int i=0;i<*(u16*)&d[44];++i){u32 *p=(u32*)&d[ph+32*i];if(p[0]==1)for(u32 a=0x20b970;a<0x20be20;a+=4)if(a>=p[2]&&a<p[2]+p[4])e.at<u32>(a)=*(u32*)&d[a-p[2]+p[1]];}
    for(u32 a:{0x20ba88u,n.f("uiInputUpdate")})e.hooked[(a-0x100000)/4]=0;
    e.hook(0x234d58,[](EE &x){x.ret(0);}); // the hardware read: values are poked below
    Rng rng{77};int bad=0,pressed=0;
    for(int any=0;any<2;++any)for(int count=1;count<=4;count+=3){
        u32 a=n.alloc(304),b=n.alloc(304);e.call(0x20bcc8,{a,(u32)count,(u32)any});e.call(n.f("uiInputOpen"),{b,(u32)count,(u32)any});
        for(int i=0;i<300;++i)if(i<256||(i>=260&&i<264)||i>=300)if(e.at<u8>(a+i)!=e.at<u8>(b+i))++bad;
        for(int t=0;t<400;++t){
            for(int p=0;p<4;++p)e.at<u32>(0x6bb574+448*p)=rng(4)?4:1;
            for(int p=0;p<count;++p)for(int k=0;k<16;++k){u32 x=rng(3)?0:(rng(255)|rng(255)<<8|rng(255)<<16|rng(255)<<24);e.at<u32>(e.at<u32>(a+280+4*p)+4*k)=x;e.at<u32>(e.at<u32>(b+280+4*p)+4*k)=x;}
            e.call(0x20ba88,{a});e.call(n.f("uiInputUpdate"),{b});
            for(int i=0;i<256;++i){pressed+=e.at<u8>(a+i)!=0;if((e.at<u8>(a+i)!=0)!=(e.at<u8>(b+i)!=0)){if(bad++<8)printf("any %d count %d tick %d key %d.%d original %d native %d\n",any,count,t,i/2,i&1,e.at<u8>(a+i),e.at<u8>(b+i));}}}}
    printf("pads: %d key bytes set, %d different\n",pressed,bad);return bad!=0;}
