// The native UI in the same interpreter, with the old player's code replaced by traps, and the comparison.
static const u32 POISON[][2]={{0x20a9c0,0x20ad7c},{0x20ad80,0x20b6a8},{0x20b6ac,0x213460},{0x5ba268,0x5ba460}};
struct Native:Side{
    std::unordered_map<string,u32> sym,keys;
    u32 f(const char *n){auto i=sym.find(n);if(i==sym.end()){fprintf(stderr,"no symbol %s\n",n);throw 1;}return i->second;}
    u32 key(const string &k){auto &x=keys[k];if(!x)x=cstr(k);return x;}
    void load(char **v){ // movie, runtime ELF, its symbols
        heap=0x1a00000;e.who="NATIVE PLAYER";
        FILE *h=fopen(v[2],"r");if(!h)throw 1;char line[256],name[200],t;u32 a;while(fgets(line,256,h))if(sscanf(line,"%x %c %199s",&a,&t,name)==3)sym[name]=a;fclose(h);
        for(auto &p:POISON)for(u32 x=p[0];x<p[1];x+=4)e.at<u32>(x)=0xffffffff;
        if(!e.load(v[1])){fprintf(stderr,"cannot read %s\n",v[1]);throw 1;} // it goes where the old player was
        e.hle.erase(0x20ba88);e.hooked[(0x20ba88-0x100000)/4]=0;
        auto b=slurp(v[0]);u32 buf=(heap+127)&~127u;heap=buf+(u32)b.size();memcpy(&e.ram[buf],b.data(),b.size());
        u32 res=alloc(16);movie=buf+128;e.at<u32>(res)=movie;e.at<u32>(res+4)=movieDelta=movie-*(u32*)&b[0];e.at<u32>(res+8)=*(u32*)&b[12];
        if(e.at<u32>(movie)!=0x31564955){fprintf(stderr,"not a native movie\n");throw 1;}
        e.call(f("uiPlace"),{movie,res});
        ctx=alloc(72);e.call(f("uiOpen"),{ctx,movie,(u32)(getenv("ROOM")?atoi(getenv("ROOM")):500),410,205,5000});
        e.at<u32>(f("uiInput"))=input;e.hook(f("uiInputUpdate"),[](EE &c){c.ret(0);});}
    void set(const string &k,int v){e.call(f("uiSetInt"),{ctx,key(k),(u32)v});}
    void set(const string &k,const string &v){e.call(f("uiSetText"),{ctx,key(k),cstr(v)});}
    void press(const vector<u8> &now){for(u32 i=0;i<128;++i){u8 &p=e.at<u8>(input+2*i),o=p;p=now[i];e.at<u8>(input+2*i+1)=o;}}
    void update(){u64 s=e.steps;e.call(f("uiAdvance"),{ctx},{1.0f/60});cost_update+=e.steps-s;}
    void draw(){u64 s=e.steps;e.call(f("uiDraw"),{ctx});flush();cost_draw+=e.steps-s;e.call(f("uiClean"),{ctx});}
    void tree(u32 i,int d){for(;i;i=e.at<u32>(i+104)){u32 o=e.at<u32>(i+12);
        printf("%*s%08x depth %d char %d type %d frame %d flags %x alpha %d rgb %06x rot %d xy %g,%g scale %g,%g tint %08x %08x\n",d,"",i,e.at<u16>(i+20),e.at<u16>(i+16),e.at<u8>(o),e.at<u16>(i+18),e.at<u32>(i+24),e.at<u8>(i+63),e.at<u32>(i+60)&0xffffff,e.at<u16>(i+64),e.at<float>(i+68),e.at<float>(i+72),e.at<float>(i+76),e.at<float>(i+80),e.at<u32>(i+52),e.at<u32>(i+56));
        tree(e.at<u32>(i+100),d+2);}}
    u32 state(){return e.at<u32>(ctx+8);}
    void dump(){tree(e.at<u32>(e.at<u32>(ctx+8)+48),0);}
    string global(const string &name){
        u32 p=e.call(f("uiGet"),{ctx,key(name)});if(!p)return "(none)";u32 v=e.at<u32>(p),t=e.at<u32>(p+4);char b[64];
        if(t<2)return "\""+e.str(v)+"\"";if(t==2)return v&255?"true":"false";if(t==3)return std::to_string((s32)v);
        if(t==4){float x;memcpy(&x,&v,4);snprintf(b,64,"%.4g",x);return b;}return "<"+std::to_string(t)+">";}
};
enum{W=320,H=224};
struct Image{vector<float> p=vector<float>(W*H*3);
    void tri(const Vert &a,const Vert &b,const Vert &c,u32 tex){
        double x0=a.x/2,y0=a.y/2,x1=b.x/2,y1=b.y/2,x2=c.x/2,y2=c.y/2,area=(x1-x0)*(y2-y0)-(x2-x0)*(y1-y0);
        if(fabs(area)<1e-9||area!=area)return;
        auto in=[](double v,int n){return (int)std::max(0.0,std::min<double>(n,v));};int l=in(floor(std::min({x0,x1,x2})),W),r=in(ceil(std::max({x0,x1,x2})),W-1),t=in(floor(std::min({y0,y1,y2})),H),m=in(ceil(std::max({y0,y1,y2})),H-1);
        for(int y=t;y<=m;++y)for(int x=l;x<=r;++x){
            double px=x+.5013,py=y+.4987,w0=((x1-px)*(y2-py)-(x2-px)*(y1-py))/area,w1=((x2-px)*(y0-py)-(x0-px)*(y2-py))/area,w2=1-w0-w1;
            if(w0<0||w1<0||w2<0)continue;
            float k[4];for(int i=0;i<4;++i)k[i]=(float)(w0*(a.c>>8*i&255)+w1*(b.c>>8*i&255)+w2*(c.c>>8*i&255));
            if(tex){double u=w0*a.u+w1*b.u+w2*c.u,v=w0*a.v+w1*b.v+w2*c.v;float q=tex%97*.07f; // a smooth stand-in for the picture
                k[0]*=.5f+.5f*(float)sin(u*9+q);k[1]*=.5f+.5f*(float)sin(v*9+q*2);k[2]*=.5f+.5f*(float)sin(u*5+v*7+q*3);k[3]*=.6f+.4f*(float)sin(u*7-v*6+q*5);}
            float al=k[3]/127;if(al>1)al=1;float *o=&p[3*(y*W+x)];for(int i=0;i<3;++i)o[i]+=(k[i]-o[i])*al;}}
    void draw(const vector<Prim> &ps){
        for(auto &q:ps){u32 n=(u32)q.v.size();const auto &v=q.v;
            if(q.mode==3)for(u32 i=0;i+2<n;i+=3)tri(v[i],v[i+1],v[i+2],q.tex);
            else if(q.mode==4)for(u32 i=0;i+2<n;++i)tri(v[i],v[i+1],v[i+2],q.tex);
            else if(q.mode==5)for(u32 i=1;i+1<n;++i)tri(v[0],v[i],v[i+1],q.tex);}}
    void save(const char *f){FILE *h=fopen(f,"wb");fprintf(h,"P6 %d %d 255\n",W,H);for(float x:p){u8 c=(u8)std::min(255.f,x*2);fwrite(&c,1,1,h);}fclose(h);}
};
static int compare(Retail &a,Native &n,int frame,bool verbose){
    if(a.ev!=n.ev&&!verbose){printf("  frame %d sounds: original",frame);for(auto &s:a.ev)printf(" [%s]",s.c_str());printf(" native");for(auto &s:n.ev)printf(" [%s]",s.c_str());puts("");return 1;}
    if(getenv("PRIMS")&&frame==atoi(getenv("PRIMS")))for(auto *ps:{&a.prims,&n.prims}){puts(ps==&a.prims?"ORIGINAL":"NATIVE");for(auto &q:*ps){printf("%u t%x",q.mode,q.tex);for(auto &v:q.v)printf(" [%.1f %.1f %08x]",v.x,v.y,v.c);puts("");}}
    if(getenv("TREE")&&frame==atoi(getenv("TREE")))n.dump();
    Image x,y;x.draw(a.prims);y.draw(n.prims);int bad=0,l=W,r=0,t=H,b=0;
    for(int i=0;i<W*H;++i){float d=0;for(int c=0;c<3;++c)d=std::max(d,fabsf(x.p[3*i+c]-y.p[3*i+c]));if(d>6){++bad;l=std::min(l,i%W);r=std::max(r,i%W);t=std::min(t,i/W);b=std::max(b,i/W);}}
    static int limit=getenv("LIMIT")?atoi(getenv("LIMIT")):60;
    int wrong=0;
    std::istringstream g(a.globals());string line;
    if(bad>limit||frame%10==9||getenv("EVERY"))while(std::getline(g,line)){size_t e=line.find('=');string k=line.substr(0,e),v=line.substr(e+1),w=n.global(k);
        if(v!=w&&k.size()){++wrong;if(wrong<12)printf("  frame %d global %s original %s native %s\n",frame,k.c_str(),v.c_str(),w.c_str());}}
    if(bad>limit){printf("  frame %d picture: %d pixels in %d,%d-%d,%d\n",frame,bad,2*l,2*t,2*r,2*b);if(!getenv("NOIMAGE")){x.save("out/original.ppm");y.save("out/native.ppm");}return 2;}
    return wrong?3:0;}
