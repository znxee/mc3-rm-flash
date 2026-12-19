// The 2D renderer. Everything becomes triangles in pixels; neighbours that share a texture go out together.
enum{MAXV=96};
struct Point{float x,y,z;};struct Coord{float u,v;};
// These two sit in gaps of the old player's entry points: see image.ld.
static Point outP[MAXV];static u32 outC[MAXV] __attribute__((section(".gap1,\"aw\",@nobits#")));static Coord outT[MAXV] __attribute__((section(".gap2,\"aw\",@nobits#")));
static int outN;static void *outTex,*boundTex;static float viewX,viewY;static bool boundAny;
#define VGL_P (*(Point**)0x70000760) // where the game's vertex stream wants positions, colours and texture coordinates
#define VGL_C (*(u32**)0x70000768)
#define VGL_T (*(Coord**)0x7000076C)
static void flush(){
    if(!outN)return;
    if(!boundAny||boundTex!=outTex){cb_bind(outTex);boundTex=outTex;boundAny=true;}
    int n=outN;game_begin(3,n);
    Point *p=VGL_P;u32 *c=VGL_C;Coord *t=VGL_T;
    for(int i=0;i<n;++i){p[i]=outP[i];c[i]=outC[i];t[i]=outT[i];}
    VGL_P=p+n;VGL_C=c+n;VGL_T=t+n;outN=0;}
static inline int room(void *tex,int n){if(tex!=outTex||outN+n>MAXV){flush();outTex=tex;}int k=outN;outN+=n;return k;}
static inline void *texture(u32 i){return i==0xFFFF?0:S->tex[i];}

static inline void dot(Matrix &o,const Matrix &m,const Matrix &n){
    float a=m.a*n.a+m.b*n.c,b=m.a*n.b+m.b*n.d,c=m.c*n.a+m.d*n.c,d=m.c*n.b+m.d*n.d,x=m.x*n.a+m.y*n.c+n.x,y=m.x*n.b+m.y*n.d+n.y;
    o.a=a;o.b=b;o.c=c;o.d=d;o.x=x;o.y=y;}
static inline void dot(Tint &o,const Tint &m,const Tint &n){
    for(int i=0;i<4;++i){int k=n.mul[i],a=n.add[i]+((k*m.add[i])>>6);o.mul[i]=(m.mul[i]*k)>>6;o.add[i]=a;}}
static u32 shade(const Tint &t,u32 c,u32 alpha){ // the result is in the GS range: 0x7F is opaque
    u32 o=0;
    if(LIKELY(*(const u32*)t.mul==0x40404040&&*(const u32*)t.add==0))o=c&0xFCFCFCFC;
    else for(int i=0;i<4;++i){int v=4*(((int)(c>>8*i&255)*t.mul[i]>>8)+t.add[i]);o|=(u32)(v<0?0:v>255?255:v)<<8*i;}
    if(alpha!=255)o=(o&0xFFFFFF)|(o>>24)*alpha/255<<24;
    return o>>1&0x7F7F7F7F;}
struct Look{Matrix m;Tint t;u32 alpha;u8 red,green,blue;const char *text;}; // what a parent hands down

static bool outside(const Matrix &m,float x0,float y0,float x1,float y1){ // m is already in pixels
    float ax=m.a*x0,bx=m.a*x1,cx=m.c*y0,dx=m.c*y1,ay=m.b*x0,by=m.b*x1,cy=m.d*y0,dy=m.d*y1;
    float l=(ax<bx?ax:bx)+(cx<dx?cx:dx)+m.x,r=(ax>bx?ax:bx)+(cx>dx?cx:dx)+m.x,t=(ay<by?ay:by)+(cy<dy?cy:dy)+m.y,b=(ay>by?ay:by)+(cy>dy?cy:dy)+m.y;
    return r<0||b<0||l>viewX*S->file->w||t>viewY*S->file->h;}
static inline void at(Coord &o,const Matrix &m,float x,float y){o.u=m.a*x+m.c*y+m.x;o.v=m.b*x+m.d*y+m.y;}
static void emit(void *tex,const Coord *p,const u8 *ix,int left,u32 flat,const u32 *c,const Coord *uv){ // triangles by index; c, uv: null when there are none
    while(left){
        if(tex!=outTex||outN>MAXV-3){flush();outTex=tex;}
        int take=MAXV-outN;if(take>left)take=left;left-=take;
        Point *op=outP+outN;u32 *oc=outC+outN;Coord *ot=outT+outN;outN+=take;
        for(;take--;++ix,++op){const Coord &v=p[*ix];op->x=v.u;op->y=v.v;op->z=0;*oc++=c?c[*ix]:flat;if(uv)*ot=uv[*ix];else ot->u=ot->v=0;++ot;}}}
static void drawLines(const Matrix &m,const s16 *q,int n,int w,u32 colour){ // each segment is a six-cornered fan, as the old player drew it
    static const u8 FAN[12]={0,1,2,0,2,3,0,3,4,0,4,5};const int h=w>>1,r=w-h;
    for(;--n>0;q+=2){
        int x0=q[0],y0=q[1],x1=q[2],y1=q[3],dx=x1-x0,dy=y1-y0;Coord p[6];
        if((dy<0?-dy:dy)>=(dx<0?-dx:dx)){at(p[0],m,x0-h,y0);at(p[1],m,x0,dy>0?y0-h:y0+h);at(p[2],m,x0+r,y0);at(p[3],m,x1+r,y1);at(p[4],m,x1,dy>0?y1+r:y1-r);at(p[5],m,x1-h,y1);}
        else{at(p[0],m,x0,y0-h);at(p[1],m,x1,y1-h);at(p[2],m,dx>0?x1+r:x1-r,y1);at(p[3],m,x1,y1+r);at(p[4],m,x0,y0+r);at(p[5],m,dx>0?x0-h:x0+h,y0);}
        emit(0,p,FAN,12,colour,0,0);}}
static void drawShape(const Shape *s,const Look &k){
    if(!s->count)return;
    Matrix m;const float X=0.05f*viewX,Y=0.05f*viewY;
    m.a=k.m.a*X;m.c=k.m.c*X;m.x=k.m.x*viewX;m.b=k.m.b*Y;m.d=k.m.d*Y;m.y=k.m.y*viewY;
    if(outside(m,s->x0,s->y0,s->x1,s->y1))return;
    const Batch *b=(const Batch*)(s+1);
    for(int n=s->count;n--;b=(const Batch*)((const u32*)b+b->words)){
        u32 flat=shade(k.t,b->colour,k.alpha);
        if(!b->shaded&&!(flat>>24))continue;
        int nv=b->nv;const s16 *q=(const s16*)(b+1);
        if(b->tex==LINES){drawLines(m,q,nv,b->ntri,flat);continue;}
        Coord p[256];for(int i=0;i<nv;++i,q+=2)at(p[i],m,q[0],q[1]);
        const Coord *uv=0;const u32 *col=0;if(b->tex!=0xFFFF){uv=(const Coord*)q;q+=4*nv;}
        u32 c[256];if(b->shaded){col=(const u32*)q;q+=2*nv;for(int i=0;i<nv;++i)c[i]=shade(k.t,col[i],k.alpha);}
        emit(texture(b->tex),p,(const u8*)q,b->ntri*3,flat,col?c:0,uv);}}
static void glyph(const Matrix &m,const Glyph *g,float x,float y,u32 colour,void *tex){
    float x0=x+g->x0,x1=x+g->x1,y0=y+g->y0,y1=y+g->y1;
    float ax=m.a*x0+m.x,bx=m.a*x1+m.x,ay=m.b*x0+m.y,by=m.b*x1+m.y,cx=m.c*y0,dx=m.c*y1,cy=m.d*y0,dy=m.d*y1;
    const float U=0.0078125f,H=0.00390625f;float u0=(int)g->u*U+H,u1=(g->u+g->w)*U+H,v0=(int)g->v*U+H,v1=(g->v+g->h)*U+H;
    int k=room(tex,6);Point *p=outP+k;Coord *t=outT+k;u32 *c=outC+k;
    p[0].x=bx+dx;p[0].y=by+dy;p[1].x=ax+dx;p[1].y=ay+dy;p[2].x=bx+cx;p[2].y=by+cy;p[5].x=ax+cx;p[5].y=ay+cy;
    p[0].z=p[1].z=p[2].z=p[5].z=0;p[3]=p[2];p[4]=p[1];
    t[0].u=u1;t[0].v=v1;t[1].u=u0;t[1].v=v1;t[2].u=u1;t[2].v=v0;t[3]=t[2];t[4]=t[1];t[5].u=u0;t[5].v=v0;
    c[0]=c[1]=c[2]=c[3]=c[4]=c[5]=colour;}
static void textMatrix(Matrix &o,const Matrix &m,float s){o.a=m.a*s*viewX;o.c=m.c*s*viewX;o.x=m.x*viewX;o.b=m.b*s*viewY;o.d=m.d*s*viewY;o.y=m.y*viewY;}
static void drawText(const Text *t,const Look &k){
    Matrix w,m;dot(w,k.m,t->m);const Run *r=(const Run*)(t+1); // the text's own matrix is applied last, as the original does
    for(int n=t->count;n--;){
        const Letter *g=(const Letter*)(r+1);const Glyph *rects=(const Glyph*)(S->base+r->rects);u32 c=shade(k.t,r->colour,k.alpha);
        if(c>>24){textMatrix(m,w,r->scale);void *tex=texture(r->tex);for(int i=0;i<r->n;++i)glyph(m,rects+g[i].glyph,r->x+g[i].x,r->y,c,tex);}
        r=(const Run*)(g+r->n);}}
static u32 letter(const u8 *&p){ // UTF-8; anything longer than three bytes is a blank
    u32 c=*p++;if(c<0x80)return c;
    if(c-0xC0<0x20){u32 v=(c&31)<<6|(p[0]&63);++p;return v;}
    if(c-0xE0<0x10){u32 v=(c&15)<<12|(p[0]&63)<<6|(p[1]&63);p+=2;return v;}
    return 32;}
static int glyphOf(const Font *f,u32 c){
    if(c<128)return f->ascii[c];
    if(!f->codes)return 0;
    const u16 *t=(const u16*)(S->base+f->codes);for(int i=0;i<f->count;++i)if(t[i]==c)return i;return 0;}
static int measure(const u8 *p,const Font *f,int width,bool *end,int *count){ // how much of the text fits on a line
    while(*p==32||*p==13)++p;
    int fit=0,w=0,n=0;*count=0;*end=false;
    const u16 *adv=f->advances?(const u16*)(S->base+f->advances):0;
    if(*p&&*p!=13)for(;;){
        ++n;if(*p==32){*count=n;fit=w;}
        int g=glyphOf(f,letter(p)),next=w+(adv?adv[g]:800);
        if(width<next){if(!fit){fit=w;*count=n-1;}return fit;}
        w=next;if(!*p||*p==13)break;}
    *count=n;*end=true;return w;}
static void drawField(const Field *d,const Look &k){
    const Font *f=(const Font*)(S->base+((const u32*)(S->base+S->file->objects))[d->font]);
    if(f->type!=T_FONT||d->sheet<0)return;
    u32 paint=k.red|k.green<<8|k.blue<<16;
    u32 c=shade(k.t,paint==0xFFFFFF?d->colour:paint|0xFF000000,k.alpha);if(!(c>>24))return;
    char buf[64];const char *s=(const char*)S->base+d->text;
    if(k.text)s=k.text;
    else if(d->var!=0xFFFF)if(Var *v=find(&S->global,d->var))s=asText(v,buf);
    const Sheet *sh=&f->sheets[d->sheet];const Glyph *rects=(const Glyph*)(S->base+sh->rects);
    const u8 *which=sh->texindex?S->base+sh->texindex:0;const u16 *texs=(const u16*)(S->base+sh->textures);
    const u16 *adv=f->advances?(const u16*)(S->base+f->advances):0;
    Matrix m;textMatrix(m,k.m,(float)(int)d->height*0.000048828126f);
    const u8 *p=(const u8*)s;int y=f->ascent,step=y+f->descent+d->leading;
    while(*p){
        int n;bool end;int w=measure(p,f,d->w,&end,&n);if(!w)break;
        int x=d->align==1?d->w-w:d->align==2?(d->w-w)>>1:0,gap=0;
        if(d->align==3&&!end&&n>=2)gap=(d->w-w)/(n-1);
        while(*p==32||*p==13)++p;
        for(;n>0;--n){
            int g=glyphOf(f,letter(p));const Glyph *q=&rects[g];
            if(q->w&&q->h)glyph(m,q,x,y,c,texture(texs[which?which[g]:0]));
            x+=(adv?adv[g]:800)+gap;}
        y+=step;}}
static void drawObject(const u8 *o,const Look &k,int state);
static void drawButton(const Button *b,const Look &k,int state){
    int on=state==3?4:state==2?2:1;Look n;n.alpha=255;n.red=n.green=n.blue=255;n.text=0;
    const Record *r=b->rec;
    for(int i=b->nrec;i--;++r)if(r->states&on){u32 o=((const u32*)(S->base+S->file->objects))[r->chr];if(!o)continue;
        dot(n.m,r->m,k.m);dot(n.t,r->t,k.t);drawObject(S->base+o,n,state);}}
static void drawObject(const u8 *o,const Look &k,int state){
    switch(*o){
    case T_SHAPE:drawShape((const Shape*)o,k);break;
    case T_BUTTON:drawButton((const Button*)o,k,state);break;
    case T_TEXT:drawText((const Text*)o,k);break;
    case T_FIELD:drawField((const Field*)o,k);break;}}
static void draw(Inst *i,const Look &up){
    if(!(i->flags&ALIVE))return;
    Look k;
    dot(k.t,i->tint,up.t);
    int a=(s8)(k.t.mul[3]*(int)up.alpha/255);k.t.mul[3]=a;
    if((up.red&up.green&up.blue)!=255){k.t.mul[0]=k.t.mul[0]*(int)up.blue/255;k.t.mul[1]=k.t.mul[1]*(int)up.green/255;k.t.mul[2]=k.t.mul[2]*(int)up.red/255;}
    if(a==0&&k.t.add[3]<=0&&!mayFocus(i))return; // nothing below can show, and no pad can go there
    dot(k.m,*(const Matrix*)i->m,up.m);
    if(i->x!=0||i->y!=0){float x=i->x*k.m.a+i->y*k.m.c+k.m.x,y=i->x*k.m.b+i->y*k.m.d+k.m.y;k.m.x=x;k.m.y=y;}
    if(i->rotation){float r=(float)(int)i->rotation*0.017453292f,c=game_cos(r),s=game_sin(r);Matrix q={c,s,-s,c,0,0};dot(k.m,q,k.m);}
    if(i->xs!=100.0f||i->ys!=100.0f){float x=i->xs/100.0f,y=i->ys/100.0f;k.m.a*=x;k.m.b*=x;k.m.c*=y;k.m.d*=y;}
    bool moved=i->wx!=k.m.x||i->wy!=k.m.y;i->wx=k.m.x;i->wy=k.m.y;
    k.alpha=i->alpha;k.red=i->red;k.green=i->green;k.blue=i->blue;k.text=i->text;
    if(i->child){for(Inst *c=i->child;c;c=c->next)draw(c,k);return;}
    drawObject(i->obj,k,S->focus==i?down(KEY_ENTER)?3:2:1);
    if(a==0x40&&!moved)i->flags|=FOCUSABLE;else i->flags&=~FOCUSABLE;}
