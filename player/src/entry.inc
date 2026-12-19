// ---- clean-up of text and objects scripts no longer reach ----
static u32 liveText;
static void mark(Base *b);
static inline void mark(const Var &v){
    if(v.t==DYN&&v.s)liveText+=(len(v.s)+4)&~3u;
    else if(v.t==OBJ&&v.p){Base *b=(Base*)v.p;if(b->kind==K_OBJECT&&!b->mark)mark(b);}}
static void mark(Base *b){
    b->mark=1;if(b->vals)for(u32 i=0;i<S->nsym;++i)mark(b->vals[i]);
    for(Prop *p=b->props;p;p=p->next)mark(p->v);}
static void markTree(Inst *i){mark(i);if(i->text)liveText+=(len(i->text)+4)&~3u;for(Inst *c=i->child;c;c=c->next)markTree(c);}
static inline void move(Var &v){if(v.t==DYN&&v.s)v.s=keep(v.s);}
static void moveAll(Base *b){if(b->vals)for(u32 i=0;i<S->nsym;++i)move(b->vals[i]);for(Prop *p=b->props;p;p=p->next)move(p->v);}
static bool inArena(Arena *a,const char *s){for(;a;a=a->next)if((u32)(s-(const char*)(a+1))<a->size)return true;return false;}
static void moveTree(Inst *i,Arena *old){moveAll(i);if(i->text&&inArena(old,i->text))i->text=keep(i->text);for(Inst *c=i->child;c;c=c->next)moveTree(c,old);}
static void collectGarbage(){
    if(S->text<S->maxText&&S->liveObj<S->maxObj)return;
    liveText=0;S->math.mark=1;mark(&S->global);markTree(S->root);
    for(ObjChunk *c=S->objChunks;c;c=c->next)for(int i=0;i<32;++i){Object *o=&c->o[i];
        if(o->kind==K_OBJECT&&!o->mark){freeProps(o);o->kind=K_DEAD;o->next=S->freeObj;S->freeObj=o;--S->liveObj;}}
    Arena *old=S->arena;u32 z=liveText+4096;Arena *a=(Arena*)take(sizeof(Arena)+z);a->next=0;a->used=0;a->size=z;S->arena=a;S->text=0;
    moveAll(&S->global);moveTree(S->root,old);
    for(ObjChunk *c=S->objChunks;c;c=c->next)for(int i=0;i<32;++i){Object *o=&c->o[i];if(o->kind==K_OBJECT){o->mark=0;moveAll(o);}}
    while(old){Arena *n=old->next;give(old);old=n;}
    S->maxObj=2*S->liveObj+96;S->maxText=S->text+3072;}

// ---- entry points, called by the game in place of the old player's ----
extern "C" {
static void fileGone(File *f,int){ // the textures go back to the game
    if(f->magic!=MAGIC)return;
    void **t=(void**)((u8*)f+f->textures)+f->ntex;for(u32 i=0;i<f->nunique;++i)cb_release(t[i]);}
static const void *const fileTable[4]={0,0,(const void*)fileGone,0}; // the game destroys a file through slot 2
File *uiPlace(File *f,u32 *dat){
    if(f->magic!=MAGIC){f->vtable=fileTable;++stats[2];return f;}
    if(f->vtable==fileTable)return f;
    f->vtable=fileTable;++stats[1];
    u32 *slot=(u32*)((u8*)f+f->textures),*uniq=slot+f->ntex;u32 va=(u32)f-dat[1];
    for(u32 i=0;i<f->ntex;++i){u32 k=0;while(uniq[k]!=slot[i])++k;slot[i]=k;}
    for(u32 k=0;k<f->nunique;++k){uniq[k]+=va;cb_fix(dat,&uniq[k]);}
    for(u32 i=0;i<f->ntex;++i)slot[i]=uniq[slot[i]];
    return f;}
Context *uiOpen(Context *c,File *f,int clips,int values,int objects,int names){ // the sizes of the old player's four pools
    c->clock=0;c->file=f;c->s=0;if(f->magic!=MAGIC)return c;
    u32 room=clips*128+values*16+objects*8+names/12*16+f->nsym*24; // the tables by name come on top; the files are smaller by more than that
    State *s=(State*)game_new(room);zero(s,sizeof *s);S=s;
    s->room=room;s->free=(Free*)(((u32)(s+1)+15)&~15u);s->free->next=0;s->free->size=((u32)s+room-(u32)s->free)&~15u;s->file=f;s->base=(u8*)f;s->tex=(void*const*)(s->base+f->textures);
    const u32 EXTRA=416;u32 cap=f->nsym+EXTRA,hs=f->hashMask+1; // EXTRA: names only the game uses
    s->nsym=f->nsym;s->cap=cap;s->maxObj=96;s->maxText=3072;
    u8 *m=(u8*)chunk(cap*(2*sizeof(Var)+4+2)+hs*2);
    s->globals=(Var*)m;m+=cap*sizeof(Var);s->roots=(Var*)m;m+=cap*sizeof(Var);s->names=(const char**)m;m+=cap*4;s->chain=(u16*)m;m+=cap*2;s->bucket=(u16*)m;
    for(u32 i=0;i<cap;++i)s->globals[i].t=s->roots[i].t=NONE;
    const u32 *n=(const u32*)(s->base+f->symbols);for(u32 i=0;i<f->nsym;++i)s->names[i]=(const char*)s->base+n[i];
    copy(s->bucket,s->base+f->buckets,hs*2);copy(s->chain,s->base+f->chain,f->nsym*2);
    s->global.kind=K_GLOBAL;s->global.vals=s->globals;s->math.kind=K_OBJECT;s->math.cls=C_MATH;
    Inst *r=newInst();r->vals=s->roots;r->obj=s->base+f->root;r->flags|=ALIVE;s->root=r;S=0;c->s=s;++stats[3];return c;}
void uiClose(Context *c,int flags){
    State *s=c->s;
    if(s){S=s;for(Arena *a=s->arena;a;){Arena *n=a->next;give(a);a=n;}for(Chunk *k=s->chunks;k;){Chunk *n=k->next;give(k);k=n;}S=0;game_delete(s);c->s=0;--stats[3];}
    if(flags&1)game_delete(c);}
__attribute__((noinline)) void uiInputUpdate(Input *in); // the PC test replaces this call
static inline float period(const Context *c){return 256.0f/(float)(int)c->file->rate;}
static void tick(Context *c){if(!c->s)return;S=c->s;updateFocus(S->root);update(S->root);S=0;}
// The FPSDT mod limits the old player to one movie frame per call so a slow screen cannot fall behind forever. It does so by
// patching this old instruction; when the patch is there, the same limit applies here.
#define ONE_FRAME (*(volatile u32*)0x20AD7C==0x45030001)
#ifdef MODULE
static inline u32 ticks(){u32 t;__asm__ __volatile__("mfc0 %0,$9":"=r"(t));return t;}
#else
static inline u32 ticks(){return 0;}
#endif
static void advance(Context **c,int n,float dt){
    for(int i=0;i<n;++i)c[i]->clock+=dt;
    if(c[0]->file->magic!=MAGIC)return;
    while(period(c[0])<=c[0]->clock){uiInputUpdate(uiInput);for(int i=0;i<n;++i){u32 t=ticks();tick(c[i]);stats[6]=ticks()-t;++stats[4];c[i]->clock-=period(c[i]);}
        if(ONE_FRAME&&period(c[0])<=c[0]->clock){c[0]->clock=period(c[0]);return;}}}
// The game passes floats in the first float register whatever comes before them; this compiler numbers them by position.
#define FIRST_FLOAT(v) float v;__asm__ __volatile__("mov.s %0,$f12":"=f"(v))
void uiAdvance(Context *c){FIRST_FLOAT(dt);advance(&c,1,dt);}
void uiAdvanceTwo(Context *a,Context *b){FIRST_FLOAT(dt);Context *c[2]={a,b};advance(c,2,dt);}
void uiAdvanceMany(Context **c,int n){FIRST_FLOAT(dt);advance(c,n,dt);}
void uiDraw(Context *c){
    if(!c->s)return;
    u32 began=ticks();S=c->s;u32 view=*(u32*)0x70E50C;viewX=(float)*(s32*)(view+372)/S->file->w;viewY=(float)*(s32*)(view+376)/S->file->h;
    boundAny=false;outN=0;outTex=0;
    Look k;k.m.a=k.m.d=1;k.m.b=k.m.c=k.m.x=k.m.y=0;*(u32*)k.t.mul=0x40404040;*(u32*)k.t.add=0;k.alpha=k.red=k.green=k.blue=255;k.text=0;
    if(*(volatile u32*)0x20B6A8==0x0C0602E7&&*(volatile u32*)0x180DA8)k.m.x+=100; // what the widescreen mod adds to the old player through this patch
    draw(S->root,k);flush();S=0;++stats[5];stats[7]=ticks()-began;}
void uiClean(Context *c){if(!c->s)return;S=c->s;collectGarbage();S=0;}
static u32 gameName(const char *name,bool create){ // letter case never matters among global variables, not even in the names that are special in a clip
    u32 s=create?addName(name,false):findName(name);
    if(s<S_EXACT&&S->globals[s].t==NONE)for(u32 k=S_EXACT;k<S->nsym;++k)if(same(S->names[k],S->names[s]))return k;
    return s;}
Var *uiGet(Context *c,const char *name){
    if(!c->s)return 0;S=c->s;u32 s=gameName(name,false);Var *v=s==S_NOTHING?0:find(&S->global,s);S=0;return v;}
Var *uiSlot(Context *c,const char *name){
    static Var lost;if(!c->s)return &lost;
    S=c->s;u32 s=gameName(name,true);Var *v=s==S_NOTHING?&lost:find(&S->global,s);if(!v){put(&S->global,s,ZERO);v=find(&S->global,s);}S=0;return v;}
void uiSetInt(Context *c,const char *name,int x){Var *v=uiSlot(c,name);v->i=x;v->t=INT;}
void uiSetFloat(Context *c,const char *name){FIRST_FLOAT(x);Var *v=uiSlot(c,name);v->f=x;v->t=FLOAT;}
void uiSetBool(Context *c,const char *name,u8 x){Var *v=uiSlot(c,name);v->u=x;v->t=BOOL;}
void uiSetText(Context *c,const char *name,const char *x){Var *v=uiSlot(c,name);v->s=x;v->t=CONST;} // the caller keeps the text alive
int uiGetInt(Context *c,const char *name,int *x){Var *v=uiGet(c,name);if(!v)return 0;*x=asInt(v);return 1;}
int uiGetBool(Context *c,const char *name,u8 *x){Var *v=uiGet(c,name);if(!v)return 0;*x=asBool(v);return 1;}
int uiGetText(Context *c,const char *name,char *out,int size){
    Var *v=uiGet(c,name);if(!v)return 0;char b[64];const char *s=asText(v,b);if(size<=0)return 1;
    while(--size&&*s)*out++=*s++;*out=0;return 1;}
int uiAsInt(const Var *v){return asInt(v);}
// ---- what VIP2CORE uses of the old player's insides ----
// It selects a screen, finds an array by name and reads or writes its items through the array's method table, making the array when
// there is none. It holds one array at a time, so one stand-in with the old layout serves them all.
static struct Stand{u32 methods;Base *real;}stand;
static State *chosen;
static const u32 OLD_OBJECT=0x6248B8; // the game's method table; install.cpp points its two item methods here
void uiSelect(Context *c,int){chosen=c->s;}
void uiUnselect(Context*){}
Var *uiFind(Context *c,const char *name){
    static Var v;Var *f=uiGet(c,name);if(!f||f->t!=OBJ||!f->p)return f;
    chosen=c->s;stand.methods=OLD_OBJECT;stand.real=(Base*)f->p;v.p=&stand;v.t=OBJ;return &v;}
static Base *chosenBase(void *o){if(!chosen)return 0;S=chosen;return o==&stand?stand.real:S->root;} // anything else is the root clip, read at context+8
void uiMember(void *o,const char *name,Var *out){Base *b=chosenBase(o);if(b)get(b,findName(name),out);S=0;}
void uiSetMember(void *o,const char *name,const Var *v){Base *b=chosenBase(o);if(b)set(b,addName(name,true),*v);S=0;}
void *uiNewObject(int){stand.real=0;return &stand;}
void uiAddGlobal(void*,const char *name,const Var*){
    if(!chosen)return;S=chosen;Var v;v.p=stand.real=newObject();v.t=OBJ;put(&S->global,gameName(name,true),v);S=0;}
static Base *array(Context *c,const char *name,int i){ // leaves the screen selected when it finds the element
    Var *v=uiGet(c,name);if(!v||v->t!=OBJ||!v->p||i<0)return 0;
    S=c->s;Var n=UNDEFINED;get((Base*)v->p,S_length,&n);if(i<asInt(&n))return (Base*)v->p;S=0;return 0;}
int uiGetItem(Context *c,const char *name,int i,Var *out){Base *o=array(c,name,i);if(!o)return 0;int r=get(o,S_NUMBER+i,out);S=0;return r;}
int uiSetItem(Context *c,const char *name,int i,const Var *v){Base *o=array(c,name,i);if(!o)return 0;set(o,S_NUMBER+i,*v);S=0;return 1;}

// ---- pads ----
struct KeyMap{s32 key,pad,value;};
#include "keys.inc"
Input *uiInputOpen(Input *in,int count,int any){
    zero(in,301);uiInput=in;in->count=count;in->anyPad=any;
    for(int i=0;i<count;++i){
        u32 *m=GAME(u32*,0x234C88,void*)(game_new(0x308));in->mapper[i]=m;m[1]=i;
        u8 *v=GAME(u8*,0x3B1630,u32)(64);in->value[i]=v;zero(v,64);
        for(u32 k=0;VALUES[k].value!=-1;++k)GAME(void,0x234C98,void*,int,int,void*)(m,VALUES[k].key,VALUES[k].pad,v+4*VALUES[k].value);}
    in->map=KEYS;return in;}
void uiInputClose(Input *in,int flags){
    uiInput=0;for(int i=0;i<in->count;++i){game_delete(in->mapper[i]);if(in->value[i])GAME(void,0x3B16E8,void*)(in->value[i]);}
    if(flags&1)game_delete(in);}
#define PAD_READY(i) (*(s32*)(0x6BB574+448*(i))==4)
void uiInputUpdate(Input *in){
    if(!in)return;
    for(int i=0;i<128;++i){in->key[2*i+1]=in->key[2*i];in->key[2*i]=0;}
    for(int i=0;i<in->count;++i)if(PAD_READY(i))GAME(void,READ_PAD,void*)(in->mapper[i]);
    for(const KeyMap *m=KEYS;m->pad!=-1;++m){
        if(in->key[2*m->key]||(in->anyPad&&m->pad))continue;
        int first=in->anyPad?0:m->pad,last=in->anyPad?4:m->pad+1;
        for(int p=first;p<last;++p)if(PAD_READY(p)&&in->value[p]){const u8 *v=in->value[p]+4*m->value;if((v[0]^v[3])>>7){in->key[2*m->key]=1;break;}}}}
}
// ---- array lengths ----
extern "C" int uiLength(const u32 *screen,const char *name){ // the game read array objects directly here; screen[1] is the context
    Context *c=(Context*)screen[1];Var *v=c?uiGet(c,name):0;if(!v||v->t!=OBJ||!v->p)return -1;
    S=c->s;Var n=UNDEFINED;bool found=get((Base*)v->p,S_length,&n);S=0;return found?asInt(&n):-1;}
// Not part of the old player. At the tightest moment of a race load the game takes five 67 KB pages for the cars' textures from its main
// heap. With large opponents they did not fit ("Heap overrun", also with the old player), while the loading screen holds a 1.1 MB heap
// and uses half of it. The pages live for about 150 ms, well within the life of that heap, so they go there when there is room.
#ifdef MODULE
extern "C" void *uiCarPages(int bytes,int count,int align){
    volatile u32 *current=(volatile u32*)0x70E500;const u32 *spare=*(const u32**)0x6144C0;const u32 MAIN=0x677740;
    if(*current!=MAIN||!spare||spare[2]-spare[3]<count*(bytes+256u)+0x10000)return GAME(void*,0x42E998,int,int,int)(bytes,count,align);
    __asm__ volatile("di\n\tsync.p"); // no other thread may allocate meanwhile
    *current=(u32)spare;void *pages=GAME(void*,0x42E998,int,int,int)(bytes,count,align);*current=MAIN;
    __asm__ volatile("ei");return pages;}
#endif
