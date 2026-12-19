// Runs a UI movie with the retail engine (and later the native one) and records everything visible:
// texture binds, primitives, sounds and script globals. Usage: oracle ELF MOVIE FRAMES SEED [-v]
#include "ee.h"
#include <set>
#include <chrono>
#include <sstream>
#include <algorithm>
using std::string; using std::vector;
static vector<u8> slurp(const string &p){FILE *h=fopen(p.c_str(),"rb");if(!h){fprintf(stderr,"cannot open %s\n",p.c_str());exit(2);}
    fseek(h,0,SEEK_END);vector<u8> b(ftell(h));fseek(h,0,SEEK_SET);if(fread(b.data(),1,b.size(),h)!=b.size())exit(2);fclose(h);return b;}
struct Rng{u32 s;u32 operator()(u32 n){s=s*1664525u+1013904223u;return (s>>8)%n;}};
struct Vert{float x,y,u,v;u32 c;};
struct Prim{u32 mode,tex;vector<Vert> v;};
struct Side {
    EE e; u32 heap=0x1000000; u64 cost_update=0,cost_draw=0; u32 movie,ctx,input; vector<string> ev; vector<Prim> prims; bool text=false; u32 tex=0;
    u32 pmode=0,pcount=0,pv=0,pc_=0,pt=0; bool open=false; u32 allocs=0;
    static const u32 SPR=0x3f00000; // stands for the scratchpad
    u32 alloc(u32 n){u32 p=(heap+15)&~15u;heap=p+n;allocs+=n;if(heap>SPR)e.fail("heap",n);return p;}
    void flush(){
        if(!open)return; open=false;
        Prim q;q.mode=pmode&7;q.tex=look(tex);for(u32 i=0;i<pcount;++i)q.v.push_back({e.at<float>(pv+12*i),e.at<float>(pv+12*i+4),e.at<float>(pt+8*i),e.at<float>(pt+8*i+4),e.at<u32>(pc_+4*i)});
        prims.push_back(q);if(!text)return;
        string s="P "+std::to_string(pmode&7)+" t"+std::to_string(tex);
        char b[160];
        for(u32 i=0;i<pcount;++i){float *p=&e.at<float>(pv+12*i),*t=&e.at<float>(pt+8*i);
            if(tex)snprintf(b,160," [%.2f %.2f %08x %.3f %.3f]",p[0],p[1],e.at<u32>(pc_+4*i),t[0],t[1]);
            else snprintf(b,160," [%.2f %.2f %08x]",p[0],p[1],e.at<u32>(pc_+4*i)); s+=b;}
        ev.push_back(s);
    }
    std::unordered_map<u32,u32> ids;
    u32 look(u32 t){ // a texture is what it contains, wherever it was loaded
        if(!t)return 0;u32 &id=ids[t];if(id)return id;
        u64 h=1469598103934665603ull;auto mix=[&](u32 p,u32 n){for(u32 i=0;i<n;++i)h=(h^e.at<u8>(p+i))*1099511628211ull;};
        u32 pal=e.at<u32>(t+0x90)+movieDelta,mip=e.at<u32>(t+0x94)+movieDelta,px=e.at<u32>(mip+8)+movieDelta;
        mix(t,0x70);mix(pal+16,64);mix(px,64);return id=(u32)(h^h>>32)|1;}
    u32 movieDelta=0;
    void common(const char *elf){
        if(!e.load(elf)){fprintf(stderr,"cannot read ELF\n");exit(2);}
        e.r[29]=0x3e00000;
        auto al=[this](EE &c){c.ret(alloc(c.a(0)));};
        e.hook(0x3b14d0,al);e.hook(0x3b1630,al);
        auto nop=[](EE &c){c.ret(0);};
        e.hook(0x3b1588,nop);e.hook(0x3b16e8,nop);
        e.hook(0x398fe8,[](EE &c){c.fail(("FinalQuit: "+c.str(c.a(0))+" "+c.str(c.a(1))).c_str(),0);});
        e.hook(0x530208,[this](EE &c){flush();pmode=c.a(0);pcount=c.a(1);open=true;
            pv=SPR+0x1000;pc_=pv+12*pcount;pt=pc_+4*pcount;if(pcount>2000)c.fail("vglBegin count",pcount);
            c.at<u32>(0x70000760)=pv;c.at<u32>(0x70000768)=pc_;c.at<u32>(0x7000076c)=pt;});
        e.hook(0x120000,[this](EE &c){flush();tex=c.a(0);});
        e.hook(0x120004,[](EE &c){u32 p=c.a(1);if(c.at<u32>(p))c.at<u32>(p)+=c.at<u32>(c.a(0)+4);});
        e.hook(0x120008,[this](EE &c){ev.push_back("SND "+c.str(c.a(0))+" "+std::to_string(c.a(1)&255));});
        e.hook(0x12000c,[this](EE &c){ev.push_back("STOP "+c.str(c.a(0)));});
        e.hook(0x120010,nop); e.hook(0x398c80,[](EE &c){c.ret(1000);});
        e.at<u32>(0x70f1bc)=0x120000;e.at<u32>(0x70f1c0)=0x120004;e.at<u32>(0x615794)=0x120008;e.at<u32>(0x615798)=0x12000c;e.at<u32>(0x615790)=0x120010;
        u32 vp=alloc(512);e.at<u32>(0x70e50c)=vp;e.at<u32>(vp+372)=640;e.at<u32>(vp+376)=448;
        input=alloc(320);e.at<u32>(0x70f1d4)=input;e.at<u8>(0x61579c)=1;
        e.hook(0x20ba88,nop);
    }
    u32 cstr(const string &s){u32 p=alloc((u32)s.size()+1);memcpy(&e.ram[p],s.c_str(),s.size()+1);return p;}
};
struct Retail:Side{
    void load(const vector<u8> &b){
        u32 buf=(heap+127)&~127u;heap=buf+(u32)b.size();memcpy(&e.ram[buf],b.data(),b.size());
        u32 res=alloc(16);movie=buf+128;e.at<u32>(res)=movie;e.at<u32>(res+4)=movie-*(u32*)&b[0];e.at<u32>(res+8)=*(u32*)&b[12];movieDelta=e.at<u32>(res+4);
        e.call(0x20b890,{movie,res});
        ctx=alloc(72);e.call(0x20a9d8,{ctx,movie,500,16000,1000,60000});
    }
    void set(const string &k,int v){e.call(0x20b198,{ctx,key(k),(u32)v});}
    void set(const string &k,const string &v){e.call(0x20b2d8,{ctx,key(k),cstr(v)});}
    std::unordered_map<string,u32> keys;u32 key(const string &k){auto &x=keys[k];if(!x)x=cstr(k);return x;}
    void press(const vector<u8> &now){for(u32 i=0;i<128;++i){u8 &p=e.at<u8>(input+2*i),o=p;p=now[i];e.at<u8>(input+2*i+1)=o;}}
    void update(){u64 s=e.steps;e.call(0x20acd0,{ctx},{1.0f/60});cost_update+=e.steps-s;}
    void draw(){u64 s=e.steps;e.call(0x20af38,{ctx});flush();cost_draw+=e.steps-s;e.call(0x20b720,{ctx});}
    string globals(){ // sorted name=value of the _global object
        std::set<string> o;u32 obj=e.at<u32>(ctx+68);
        for(u32 s=e.at<u32>(obj+4);s;s=e.at<u32>(s+12)){u32 t=e.at<u32>(s+8),v=e.at<u32>(s+4);string n=e.str(e.at<u32>(s));char b[64];
            if(t==0){string x;for(u32 q=v;q;q=e.at<u32>(q+12)){x+=string((char*)&e.ram[q],strnlen((char*)&e.ram[q],12));}o.insert(n+"=\""+x+"\"");}
            else if(t==1)o.insert(n+"=\""+e.str(v)+"\"");
            else if(t==2)o.insert(n+(v&255?"=true":"=false"));
            else if(t==3)o.insert(n+"="+std::to_string((s32)v));
            else if(t==4){float f;memcpy(&f,&v,4);snprintf(b,64,"=%.4g",f);o.insert(n+b);}
            else o.insert(n+"=<"+std::to_string(t)+">");}
        string r;for(auto &x:o)r+=x+"\n";return r;}
};
#ifdef WITH_NATIVE
#include "native_side.h"
#endif
// Names that scripts mention: fuzz inputs for the globals the game would feed.
static vector<string> names(const vector<u8> &b){
    std::set<string> o;string cur;
    for(u8 c:b){if(isalnum(c)||c=='_'){cur+=(char)c;continue;}if(c==0&&cur.size()>3&&cur.size()<32&&(isalpha(cur[0])||cur[0]=='_'))o.insert(cur);cur.clear();}
    return vector<string>(o.begin(),o.end());}
int main(int c,char **v){
    if(c<5){puts("oracle ELF MOVIE FRAMES SEED [-v] [NATIVE_MOVIE NATIVE_ELF SYMBOLS]");return 2;}
    auto data=slurp(v[2]);int frames=atoi(v[3]);u32 seed=atoi(v[4]);bool verbose=c>5&&!strcmp(v[5],"-v");
    Retail a;a.common(v[1]);Rng rng{seed};auto keys=names(data);
#ifdef WITH_NATIVE
    static Native n;
#endif
    int rc=0;a.text=verbose;
    try{
        a.load(data);
#ifdef WITH_NATIVE
        n.common(v[1]);n.load(v+c-3);
#endif
        if(const char *w=getenv("WIDE"))for(EE *e:{&a.e
#ifdef WITH_NATIVE
            ,&n.e
#endif
            }){auto b=slurp(w);memcpy(&e->ram[0x180b9c],b.data(),b.size());e->at<u32>(0x180da8)=1;e->at<u32>(0x20b6a8)=0x0C0602E7;} // the widescreen mod's shift
        static int now=0;if(const char *w=getenv("WATCH")){ // every write of one clip variable, in both players
            string W=w;a.e.watch[0x20c668]=[W](EE &e){if(e.str(e.a(1))==W){u32 p=e.at<u32>(e.a(0)+112);printf("%d O clip %x depth %d in %x depth %d frame %d value %x type %x ra %x\n",now,e.a(0),e.at<u16>(e.a(0)+106),p,p?e.at<u16>(p+106):0,p?e.at<u16>(p+76):0,e.at<u32>(e.a(2)),e.at<u32>(e.a(2)+4),(u32)e.r[31]);}};
#ifdef WITH_NATIVE
            n.e.watch[n.f("_ZL7setInstP4InstjRK3Var")]=[&,W](EE &e){u32 s=n.state(),c=e.a(1);if(c<0x8000&&e.str(e.at<u32>(e.at<u32>(s+36)+4*c))==W){u32 i=e.a(0),p=e.at<u32>(i+88);printf("%d N clip %x depth %d in %x depth %d frame %d value %x type %x\n",now,i,e.at<u16>(i+20),p,p?e.at<u16>(p+20):0,p?e.at<u16>(p+18):0,e.at<u32>(e.a(2)),e.at<u32>(e.a(2)+4));}};
#endif
        }
        if(getenv("GOTO")){ // every jump to a frame, in both players
            a.e.watch[0x20c190]=[](EE &e){u32 i=e.a(0);printf("%d O goto depth %d from %d to %d\n",now,e.at<u16>(i+106),e.at<u16>(i+104),e.a(1)&0xffff);};
#ifdef WITH_NATIVE
            n.e.watch[n.f("_ZL9gotoFrameP4Instj")]=[](EE &e){u32 i=e.a(0);printf("%d N goto depth %d from %d to %d\n",now,e.at<u16>(i+20),e.at<u16>(i+18),e.a(1)&0xffff);};
#endif
        }
        vector<u8> pad(128);u32 prims=0;
        for(int f=0;f<frames;++f){now=f;
            if(seed && f%7==0){int count=rng(4);for(int i=0;i<count&&!keys.empty();++i){string k=keys[rng((u32)keys.size())];if(getenv("NOSET")&&(string(getenv("NOSET"))+",").find(k+",")!=string::npos)k="nobody_reads_this";
                if(rng(4)){int x=rng(3)?(int)rng(6):(int)rng(2000)-100;a.set(k,x);if(getenv("SETS"))printf("%d %s=%d\n",f,k.c_str(),x);
#ifdef WITH_NATIVE
                    n.set(k,x);
#endif
                }else{static const char *t[]={"","0","1","12","Hello world","A long line of text that has to wrap somewhere","$1,500","2.5"};string x=t[rng(8)];a.set(k,x);if(getenv("SETS"))printf("%d %s=\"%s\"\n",f,k.c_str(),x.c_str());
#ifdef WITH_NATIVE
                    n.set(k,x);
#endif
                }}}
            if(const char *w=getenv("KEYS")){for(auto &x:pad)x=0;int at,key,k;for(;sscanf(w,"%d:%d%n",&at,&key,&k)==2;w+=k+(w[k]==','))if(f>=at&&f<at+(getenv("HOLD")?atoi(getenv("HOLD")):4))pad[key]=1;} // FRAME:KEY,... each held HOLD frames
            else if(f%5==0){static const u8 ks[]={1,2,14,15,13,8,3,4,5,6};for(auto &x:pad)x=0;if(seed&&rng(3)==0)pad[ks[rng(10)]]=1;}
            if(const char *w=getenv("ARRAY")){EE &e=a.e;bool seen=false;for(u32 s=e.at<u32>(e.at<u32>(a.ctx+68)+4);s;s=e.at<u32>(s+12))if(e.str(e.at<u32>(s))==w){seen=true;
                u32 o=e.at<u32>(s+4),k=0;string l="?";for(u32 q=e.at<u32>(o+4);q;q=e.at<u32>(q+12),++k)if(e.str(e.at<u32>(q))=="length")l=std::to_string(e.at<u32>(q+4))+" type "+std::to_string(e.at<u32>(q+8));printf("%d O %s type %d object %x: %u properties, length %s\n",f,w,e.at<u32>(s+8),o,k,l.c_str());}if(!seen)printf("%d O no %s\n",f,w);}
#ifdef WITH_NATIVE
            if(const char *w=getenv("SHOW")){static int was[2];u32 o=n.alloc(16),q=a.alloc(16);n.e.call(n.f("uiGetInt"),{n.ctx,n.key(w),o});a.e.call(0x20B1D0,{a.ctx,a.key(w),q});int v[2]={a.e.at<int>(q),n.e.at<int>(o)};if(v[0]!=was[0]||v[1]!=was[1])printf("%d %s=%d native %d\n",f,w,v[0],v[1]);was[0]=v[0];was[1]=v[1];}
            if(const char *w=getenv("ARRAY")){u32 out=n.alloc(16);int k=0;while(k<5000&&(n.e.call(n.f("uiGetItem"),{n.ctx,n.key(w),(u32)k,out})&255))++k;printf("%d N %s: %d items\n",f,w,k);}
#endif
            if(getenv("SETS")&&f%5==0)for(int i=0;i<128;++i)if(pad[i])printf("%d pad %d\n",f,i);a.press(pad);a.ev.clear();a.prims.clear();a.update();a.draw();prims+=(u32)a.prims.size();
            if(verbose)for(auto &s:a.ev)printf("%d %s\n",f,s.c_str());
#ifdef WITH_NATIVE
            n.press(pad);n.ev.clear();n.prims.clear();n.update();n.draw();
            if(int d=compare(a,n,f,verbose)){rc=d;break;}
#endif
        }
        if(verbose)fputs(a.globals().c_str(),stdout);
        printf("%s frames=%d prims=%u retail_update=%llu retail_draw=%llu",v[2],frames,prims,a.cost_update/frames,a.cost_draw/frames);
#ifdef WITH_NATIVE
        printf(" values=%u",n.e.at<u32>(n.f("_ZL9vmDeepest")));printf(" peak=%u spilled=%u",n.e.at<u32>(n.f("_ZL5stats")+32),n.e.at<u32>(n.f("_ZL5stats")+36));printf(" native_update=%llu native_draw=%llu rc=%d",n.cost_update/frames,n.cost_draw/frames,rc);
#endif
        puts("");
    }catch(int){printf("%s CRASH\n",v[2]);return 3;}
    return rc;
}
