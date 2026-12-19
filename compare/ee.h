// Minimal R5900 interpreter: runs the retail game's own functions on the PC as a reference.
// Not a PS2 emulator. Unknown instructions stop the run.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <functional>
#include <unordered_map>
#include <string>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
struct EE {
    static const u32 SIZE=0x4000000, STOP=0x3fffff0;
    std::vector<u8> ram=std::vector<u8>(SIZE);
    u64 r[32]={},hiq[32]={},hi=0,lo=0,hi1=0,lo1=0; float f[32]={}; float acc=0; bool cc=false,eie=true;
    u32 pc=0; u64 steps=0; const char *who="original player";
    std::unordered_map<u32,std::function<void(EE&)>> hle;
    std::vector<u8> hooked=std::vector<u8>(0x700000); // one flag per word of text
    std::unordered_map<u32,std::function<void(EE&)>> watch; // seen on the way, not replaced
    std::vector<u32> trail=std::vector<u32>(64);
    template<class T> T &at(u32 a){
        if(a>>16==0x7000)a=0x3f80000+(a&0x3fff); a&=0x1fffffff; if(a<0x1000 || a+sizeof(T)>SIZE) fail("bad address",a);
        return *(T*)&ram[a];
    }
    [[noreturn]] void fail(const char *what,u32 v){
        fprintf(stderr,"%s: %s %08x at pc %08x ra %08x\n",who,what,v,pc,(u32)r[31]);
        for(int i=0;i<24;++i)fprintf(stderr," %x",trail[(steps-i)&63]);
        fprintf(stderr,"\n"); throw 1;
    }
    void hook(u32 a,std::function<void(EE&)> fn){hle[a]=fn;hooked[(a-0x100000)/4]=1;}
    u32 a(int i)const{return (u32)r[4+i];}
    void ret(u32 v){r[2]=(s64)(s32)v;}
    std::string str(u32 p){std::string s;if(!p)return s;while(at<u8>(p)){s+=(char)at<u8>(p++);}return s;}
    bool load(const char *path){
        FILE *h=fopen(path,"rb");if(!h)return false;
        std::vector<u8> b;fseek(h,0,SEEK_END);b.resize(ftell(h));fseek(h,0,SEEK_SET);fread(b.data(),1,b.size(),h);fclose(h);
        u32 ph=*(u32*)&b[28];u16 n=*(u16*)&b[44];
        for(int i=0;i<n;++i){u32 *p=(u32*)&b[ph+32*i];if(p[0]==1){memcpy(&ram[p[2]],&b[p[1]],p[4]);memset(&ram[p[2]+p[4]],0,p[5]-p[4]);}}
        return true;
    }
    u32 call(u32 fn,std::initializer_list<u32> args,std::initializer_list<float> fargs={}){
        u64 saved[32];memcpy(saved,r,sizeof r);u32 oldpc=pc;
        int i=4;for(u32 v:args)r[i++]=(s64)(s32)v;
        i=12;for(float v:fargs)f[i++]=v;
        r[31]=STOP;r[29]-=64;pc=fn;
        u64 limit=steps+400000000;while(pc!=STOP){step();if(steps>limit)fail("step limit",fn);}
        u32 v=(u32)r[2];memcpy(r,saved,sizeof r);pc=oldpc;return v;
    }
    void delay(u32 target){u32 d=pc+4;pc=d;exec(at<u32>(d));pc=target;}
    void step(){
        if(pc>=0x100000 && pc<0x1b00000 && hooked[(pc-0x100000)/4]){auto &fn=hle[pc];u32 ra=(u32)r[31];fn(*this);pc=ra;return;}
        if(!watch.empty()){auto i=watch.find(pc);if(i!=watch.end())i->second(*this);}
        trail[++steps&63]=pc;
        u32 old=pc;if(at<u32>(pc)==0xffffffff)fail("removed code was called",pc);exec(at<u32>(pc));if(pc==old)pc+=4;
        r[0]=hiq[0]=0;
    }
    static s64 sx(u32 v){return (s64)(s32)v;}
    static float clampf(double d){ // EE FPU has no inf/nan, results saturate and truncate toward zero.
        if(d!=d)return 0; const double m=3.4028234663852886e38; // close enough for UI values
        if(d>m)return (float)m; if(d<-m)return -(float)m;
        float v=(float)d; if(fabs((double)v)>fabs(d))v=nextafterf(v,0); if(fabsf(v)<1.17549435e-38f)v=copysignf(0,v); return v;
    }
    void branch(bool t,bool likely,u32 target){
        if(t)delay(target);else if(likely)pc+=8;else{u32 n=pc+8;delay(n);}
    }
    void exec(u32 w){
        const u32 op=w>>26,rs=w>>21&31,rt=w>>16&31,rd=w>>11&31,sa=w>>6&31,fn=w&63;
        const s32 im=(s16)w;const u32 ui=w&0xffff,ad=(u32)r[rs]+im,bt=pc+4+(im<<2);
        switch(op){
        case 0: switch(fn){
            case 0:r[rd]=sx((u32)r[rt]<<sa);break; case 2:r[rd]=sx((u32)r[rt]>>sa);break; case 3:r[rd]=(s32)r[rt]>>sa;break;
            case 4:r[rd]=sx((u32)r[rt]<<(r[rs]&31));break;case 6:r[rd]=sx((u32)r[rt]>>(r[rs]&31));break;case 7:r[rd]=(s64)((s32)r[rt]>>(r[rs]&31));break;
            case 8:delay((u32)r[rs]);break; case 9:{u32 t=(u32)r[rs];r[rd]=pc+8;delay(t);break;}
            case 10:if(!r[rt])r[rd]=r[rs];break;case 11:if(r[rt])r[rd]=r[rs];break;
            case 13:fail("break",w); case 12:fail("syscall",(u32)r[3]); case 15:break;
            case 16:r[rd]=hi;break;case 17:hi=r[rs];break;case 18:r[rd]=lo;break;case 19:lo=r[rs];break;
            case 20:r[rd]=r[rt]<<(r[rs]&63);break;case 22:r[rd]=r[rt]>>(r[rs]&63);break;case 23:r[rd]=(s64)r[rt]>>(r[rs]&63);break;
            case 24:{s64 p=(s64)(s32)r[rs]*(s32)r[rt];lo=sx((u32)p);hi=sx((u32)(p>>32));r[rd]=lo;break;}
            case 25:{u64 p=(u64)(u32)r[rs]*(u32)r[rt];lo=sx((u32)p);hi=sx((u32)(p>>32));r[rd]=lo;break;}
            case 26:{s32 x=(s32)r[rs],y=(s32)r[rt];if(!y){lo=x<0?1:-1;hi=(s64)x;}else if(y==-1){lo=sx(-(u32)x);hi=0;}else{lo=(s64)(x/y);hi=(s64)(x%y);}break;}
            case 27:{u32 x=(u32)r[rs],y=(u32)r[rt];if(!y){lo=-1;hi=sx(x);}else{lo=sx(x/y);hi=sx(x%y);}break;}
            case 32:case 33:r[rd]=sx((u32)r[rs]+(u32)r[rt]);break;case 34:case 35:r[rd]=sx((u32)r[rs]-(u32)r[rt]);break;
            case 36:r[rd]=r[rs]&r[rt];break;case 37:r[rd]=r[rs]|r[rt];break;case 38:r[rd]=r[rs]^r[rt];break;case 39:r[rd]=~(r[rs]|r[rt]);break;
            case 42:r[rd]=(s64)r[rs]<(s64)r[rt];break;case 43:r[rd]=r[rs]<r[rt];break;
            case 44:case 45:r[rd]=r[rs]+r[rt];break;case 46:case 47:r[rd]=r[rs]-r[rt];break;
            case 52:if(r[rs]==r[rt])fail("trap",w);break;
            case 56:r[rd]=r[rt]<<sa;break;case 58:r[rd]=r[rt]>>sa;break;case 59:r[rd]=(s64)r[rt]>>sa;break;
            case 60:r[rd]=r[rt]<<(sa+32);break;case 62:r[rd]=r[rt]>>(sa+32);break;case 63:r[rd]=(s64)r[rt]>>(sa+32);break;
            default:fail("special",w);}break;
        case 1:{s64 v=(s64)r[rs];switch(rt){case 0:branch(v<0,false,bt);break;case 1:branch(v>=0,false,bt);break;case 2:branch(v<0,true,bt);break;case 3:branch(v>=0,true,bt);break;
            case 17:r[31]=pc+8;branch(v>=0,false,bt);break;default:fail("regimm",w);}break;}
        case 2:delay((w&0x3ffffff)<<2);break;
        case 3:{u32 t=(w&0x3ffffff)<<2;r[31]=pc+8;delay(t);break;}
        case 4:branch(r[rs]==r[rt],false,bt);break;case 5:branch(r[rs]!=r[rt],false,bt);break;case 6:branch((s64)r[rs]<=0,false,bt);break;case 7:branch((s64)r[rs]>0,false,bt);break;
        case 20:branch(r[rs]==r[rt],true,bt);break;case 21:branch(r[rs]!=r[rt],true,bt);break;case 22:branch((s64)r[rs]<=0,true,bt);break;case 23:branch((s64)r[rs]>0,true,bt);break;
        case 8:case 9:r[rt]=sx((u32)r[rs]+im);break;case 10:r[rt]=(s64)r[rs]<im;break;case 11:r[rt]=r[rs]<(u64)(s64)im;break;
        case 12:r[rt]=r[rs]&ui;break;case 13:r[rt]=r[rs]|ui;break;case 14:r[rt]=r[rs]^ui;break;case 15:r[rt]=sx(ui<<16);break;
        case 24:case 25:r[rt]=r[rs]+(s64)im;break;
        case 16:if((w&0xffe007ff)==0x40006000)r[rt]=eie?0x10000:0;else if(w==0x42000039)eie=false;else if(w==0x42000038)eie=true;break; // di/ei only
        case 17:fpu(w,bt);break;
        case 28:mmi(w);break;
        case 26:{u32 b=ad&~7;int s=(ad&7)*8;u64 m=at<u64>(b);r[rt]=m<<(56-s)|(s==56?0:r[rt]&(~0ull>>(s+8)));break;}
        case 27:{u32 b=ad&~7;int s=(ad&7)*8;u64 m=at<u64>(b);r[rt]=m>>s|(s?r[rt]&(~0ull<<(64-s)):0);break;}
        case 44:{u32 b=ad&~7;int s=(ad&7)*8;u64 &m=at<u64>(b);m=r[rt]>>(56-s)|(s==56?0:m&(~0ull<<(s+8)));break;}
        case 45:{u32 b=ad&~7;int s=(ad&7)*8;u64 &m=at<u64>(b);m=r[rt]<<s|(s?m&(~0ull>>(64-s)):0);break;}
        case 34:{u32 b=ad&~3;int s=(ad&3)*8;u32 m=at<u32>(b);r[rt]=sx(m<<(24-s)|(s==24?0:(u32)r[rt]&(~0u>>(s+8))));break;}
        case 38:{u32 b=ad&~3;int s=(ad&3)*8;u32 m=at<u32>(b);u32 v=m>>s|(s?(u32)r[rt]&(~0u<<(32-s)):0);r[rt]=s?(r[rt]&~0xffffffffull)|v:sx(v);break;}
        case 42:{u32 b=ad&~3;int s=(ad&3)*8;u32 &m=at<u32>(b);m=(u32)r[rt]>>(24-s)|(s==24?0:m&(~0u<<(s+8)));break;}
        case 46:{u32 b=ad&~3;int s=(ad&3)*8;u32 &m=at<u32>(b);m=(u32)r[rt]<<s|(s?m&(~0u>>(32-s)):0);break;}
        case 32:r[rt]=(s64)at<s8>(ad);break;case 33:r[rt]=(s64)at<s16>(ad);break;case 35:r[rt]=(s64)at<s32>(ad);break;
        case 36:r[rt]=at<u8>(ad);break;case 37:r[rt]=at<u16>(ad);break;case 39:r[rt]=at<u32>(ad);break;case 55:r[rt]=at<u64>(ad);break;
        case 40:at<u8>(ad)=(u8)r[rt];break;case 41:at<u16>(ad)=(u16)r[rt];break;case 43:at<u32>(ad)=(u32)r[rt];break;case 63:at<u64>(ad)=r[rt];break;
        case 30:r[rt]=at<u64>(ad&~15);hiq[rt]=at<u64>((ad&~15)+8);break;case 31:at<u64>(ad&~15)=r[rt];at<u64>((ad&~15)+8)=hiq[rt];break;
        case 49:f[rt]=at<float>(ad);break;case 57:at<float>(ad)=f[rt];break;
        case 47:case 51:break;
        default:fail("opcode",w);}
    }
    void fpu(u32 w,u32 bt){
        const u32 fmt=w>>21&31,ft=w>>16&31,fs=w>>11&31,fd=w>>6&31,fn=w&63;
        if(fmt==0){s32 v;memcpy(&v,&f[fs],4);r[ft]=(s64)v;return;}
        if(fmt==4){u32 v=(u32)r[ft];memcpy(&f[fs],&v,4);return;}
        if(fmt==2||fmt==6)return;
        if(fmt==8){bool t=ft&1;branch(cc==t,ft&2,bt);return;}
        if(fmt==20){s32 v;memcpy(&v,&f[fs],4);f[fd]=clampf(v);return;}
        if(fmt!=16)fail("cop1",w);
        double x=f[fs],y=f[ft];
        switch(fn){
        case 0:f[fd]=clampf(x+y);break;case 1:f[fd]=clampf(x-y);break;case 2:f[fd]=clampf(x*y);break;
        case 3:f[fd]=y==0?copysignf(3.4028234663852886e38f,(float)x*copysignf(1,(float)y)):clampf(x/y);break;
        case 4:f[fd]=clampf(sqrt(fabs(y)));break;case 5:{u32 v;memcpy(&v,&f[fs],4);v&=0x7fffffff;memcpy(&f[fd],&v,4);break;}case 6:f[fd]=f[fs];break;
        case 7:{u32 v;memcpy(&v,&f[fs],4);v^=0x80000000;memcpy(&f[fd],&v,4);break;}
        case 24:acc=clampf(x+y);break;case 25:acc=clampf(x-y);break;case 26:acc=clampf(x*y);break;
        case 28:f[fd]=clampf(acc+(double)clampf(x*y));break;case 29:f[fd]=clampf(acc-(double)clampf(x*y));break;
        case 30:acc=clampf(acc+(double)clampf(x*y));break;case 31:acc=clampf(acc-(double)clampf(x*y));break;
        case 36:{s32 v=x>=2147483647.0?0x7fffffff:x<=-2147483648.0?(s32)0x80000000:(s32)x;memcpy(&f[fd],&v,4);break;}
        case 40:f[fd]=x>y?f[fs]:f[ft];break;case 41:f[fd]=x<y?f[fs]:f[ft];break;
        case 48:cc=false;break;case 50:cc=x==y;break;case 52:cc=x<y;break;case 54:cc=x<=y;break;
        default:fail("fpu",w);}
    }
    void mmi(u32 w){
        const u32 rs=w>>21&31,rt=w>>16&31,rd=w>>11&31,sa=w>>6&31,fn=w&63;
        switch(fn){
        case 16:r[rd]=hi1;return;case 18:r[rd]=lo1;return;
        case 0:{u64 p=((u64)(u32)hi<<32|(u32)lo)+(u64)((s64)(s32)r[rs]*(s32)r[rt]);lo=sx((u32)p);hi=sx((u32)(p>>32));if(rd)r[rd]=lo;return;} // madd
        case 24:{s64 p=(s64)(s32)r[rs]*(s32)r[rt];lo1=sx((u32)p);hi1=sx((u32)(p>>32));r[rd]=lo1;return;}
        case 26:{s32 x=(s32)r[rs],y=(s32)r[rt];if(y&&y!=-1){lo1=(s64)(x/y);hi1=(s64)(x%y);}else{lo1=sx(-(u32)x);hi1=0;}return;}
        case 27:{u32 x=(u32)r[rs],y=(u32)r[rt];if(y){lo1=sx(x/y);hi1=sx(x%y);}return;}
        case 8:{u64 s0=r[rs],t0=r[rt],s1=hiq[rs],t1=hiq[rt];switch(sa){
            case 0:{auto add=[](u64 x,u64 y){return (u64)(u32)((u32)x+(u32)y)|(u64)(u32)((u32)(x>>32)+(u32)(y>>32))<<32;};r[rd]=add(s0,t0);hiq[rd]=add(s1,t1);return;}
            case 9:{auto sub=[](u64 x,u64 y){u64 o=0;for(int i=0;i<64;i+=8)o|=(u64)(u8)((x>>i)-(y>>i))<<i;return o;};r[rd]=sub(s0,t0);hiq[rd]=sub(s1,t1);return;}
            case 18:{r[rd]=(t0&0xffffffff)|s0<<32;hiq[rd]=t0>>32|(s0>>32)<<32;return;} // pextlw
            case 22:{u64 a=0,b=0;for(int i=0;i<4;++i){a|=((t0>>(16*i))&0xffff)<<(32*(i&1))*1ull<<0*(i>1);}fail("pextlh",w);(void)b;return;}
            }break;}
        case 9:{u64 s0=r[rs],t0=r[rt],s1=hiq[rs],t1=hiq[rt];switch(sa){
            case 14:r[rd]=t0;hiq[rd]=s0;return; case 18:r[rd]=s0&t0;hiq[rd]=s1&t1;return; case 19:r[rd]=s0^t0;hiq[rd]=s1^t1;return;}break;}
        case 40:{u64 s0=r[rs],t0=r[rt],s1=hiq[rs],t1=hiq[rt];switch(sa){
            case 10:{auto eq=[](u64 x,u64 y){u64 o=0;for(int i=0;i<64;i+=8)if(((x>>i)&255)==((y>>i)&255))o|=255ull<<i;return o;};r[rd]=eq(s0,t0);hiq[rd]=eq(s1,t1);return;}
            case 16:{auto add=[](u64 x,u64 y){u64 o=0;for(int i=0;i<64;i+=32){u64 v=(x>>i&0xffffffff)+(y>>i&0xffffffff);if(v>0xffffffff)v=0xffffffff;o|=v<<i;}return o;};r[rd]=add(s0,t0);hiq[rd]=add(s1,t1);return;}}break;}
        case 41:{u64 s0=r[rs],t0=r[rt],s1=hiq[rs],t1=hiq[rt];switch(sa){
            case 14:r[rd]=s1;hiq[rd]=t1;return; case 18:r[rd]=s0|t0;hiq[rd]=s1|t1;return; case 19:r[rd]=~(s0|t0);hiq[rd]=~(s1|t1);return;
            case 27:{u64 h=(t0&0xffff)*0x0001000100010001ull,g=(t1&0xffff)*0x0001000100010001ull;r[rd]=h;hiq[rd]=g;return;}}break;}
        }
        fail("mmi",w);
    }
};
