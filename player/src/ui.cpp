// Native front-end UI: plays the files made by uic.py. Replaces the game's old movie player completely:
// resource setup, timelines, scripts, focus, pad input and 2D drawing. See FORMAT.md for the file layout.
#include "ui.h"

static State *S;             // the screen being updated or drawn
static s32 randomSeed=1;
Input *uiInput;              // the pad state, one for the whole game
static inline bool down(int k){return uiInput&&uiInput->key[2*k];}
static inline bool hit(int k){return uiInput&&uiInput->key[2*k]&&!uiInput->key[2*k+1];}
static inline bool freed(int k){return uiInput&&!uiInput->key[2*k]&&uiInput->key[2*k+1];}
enum{KEY_LEFT=1,KEY_RIGHT,KEY_ENTER=13,KEY_UP,KEY_DOWN};

// ---- memory ----
static u32 stats[10]={0x54534955}; // "UIST", files placed, files refused, screens open, movie frames, draws, last movie frame cost, last draw cost (CPU ticks), largest use of a screen's memory, requests that did not fit in it
// A screen takes all its memory when it opens, as the old player did. While the game loads, its own heap is being switched and
// emptied by another thread, so nothing may be taken from it between opening and closing a screen.
static void *take(u32 n){
    n=((n+15)&~15u)+16;
    for(Free **f=&S->free;*f;f=&(*f)->next){Free *b=*f;if(b->size<n)continue;
        if(b->size>n){Free *r=(Free*)((u8*)b+n);r->next=b->next;r->size=b->size-n;*f=r;}else *f=b->next;
        b->size=n;S->used+=n;if(S->used>stats[8])stats[8]=S->used;return (u8*)b+16;}
    ++stats[9];return game_new(n-16);}
static void give(void *p){
    if((u32)p-(u32)S>=S->room){game_delete(p);return;}
    Free *b=(Free*)((u8*)p-16),**f=&S->free,*before=0;S->used-=b->size;
    while(*f&&*f<b){before=*f;f=&before->next;}
    b->next=*f;*f=b;
    if(b->next==(Free*)((u8*)b+b->size)){b->size+=b->next->size;b->next=b->next->next;}
    if(before&&b==(Free*)((u8*)before+before->size)){before->size+=b->size;before->next=b->next;}}
static void *chunk(u32 n){Chunk *c=(Chunk*)take(n+16);c->next=S->chunks;S->chunks=c;zero(c+1,n);return c+1;}
static Prop *newProp(){
    Prop *p=S->freeProp;
    if(UNLIKELY(!p)){p=(Prop*)chunk(32*sizeof(Prop));for(int i=0;i<31;++i)p[i].next=p+i+1;}
    S->freeProp=p->next;return p;}
static void freeProps(Base *b){for(Prop *p=b->props;p;){Prop *n=p->next;p->next=S->freeProp;S->freeProp=p;p=n;}b->props=0;}
static Object *newObject(){
    Object *o=S->freeObj;
    if(UNLIKELY(!o)){ObjChunk *c=(ObjChunk*)chunk(sizeof(ObjChunk));c->next=S->objChunks;S->objChunks=c;
        for(int i=0;i<32;++i){c->o[i].kind=K_DEAD;c->o[i].next=i<31?&c->o[i+1]:0;}o=c->o;}
    S->freeObj=o->next;o->kind=K_OBJECT;o->cls=C_PLAIN;o->mark=0;o->props=0;o->vals=0;++S->liveObj;return o;}
static char *newText(u32 n){ // room for n characters and the terminator
    Arena *a=S->arena;n=(n+4)&~3u;
    if(UNLIKELY(!a||a->used+n>a->size)){u32 z=n>4096?n:4096;a=(Arena*)take(sizeof(Arena)+z);a->next=S->arena;a->used=0;a->size=z;S->arena=a;}
    char *p=(char*)(a+1)+a->used;a->used+=n;S->text+=n;return p;}
static const char *keep(const char *s){u32 n=len(s);char *p=newText(n);copy(p,s,n+1);return p;}

// ---- names ----
static u32 hash(const char *s){u32 h=5381;for(;*s;++s)h=h*33^low((u8)*s);return h;}
static int number(const char *s){ // "12" is 12; anything that is not a plain small decimal is -1
    if((u32)(*s-'0')>9||(*s=='0'&&s[1]))return -1;
    int v=0;for(;*s;++s){if((u32)(*s-'0')>9)return -1;v=v*10+*s-'0';if(v>=0x7000)return -1;}return v;}
static u32 findName(const char *s){
    int n=number(s);if(n>=0)return S_NUMBER+n;
    u32 found=S_NOTHING;
    for(u32 i=S->bucket[hash(s)&S->file->hashMask];i!=0xFFFF;i=S->chain[i]){
        const char *q=S->names[i];
        if(s==q||!cmp(s,q))return i;
        if(found==S_NOTHING&&i>=S_EXACT&&same(s,q))found=i;}
    return found;}
static u32 addName(const char *s,bool own){
    u32 i=findName(s);if(i!=S_NOTHING||S->nsym>=S->cap)return i;
    if(own){char *p=(char*)chunk(len(s)+1);copy(p,s,len(s)+1);s=p;}
    i=S->nsym++;S->names[i]=s;u16 *b=&S->bucket[hash(s)&S->file->hashMask];S->chain[i]=*b;*b=i;return i;}

// ---- conversions ----
static int atoi(const char *s){
    while(*s==' '||(u32)(*s-9)<5)++s;
    bool n=*s=='-';if(*s=='-'||*s=='+')++s;
    u32 v=0;while((u32)(*s-'0')<10)v=v*10+*s++-'0';return n?-(s32)v:v;}
static float atof(const char *s){
    const char *p=s;bool n=*p=='-';if(n)++p;
    if((u32)(*p-'0')<10){u32 v=0;int d=0;while((u32)(*p-'0')<10&&d<7){v=v*10+*p++-'0';++d;}if(!*p)return n?-(float)(s32)v:(float)(s32)v;}
    return game_dtof(game_atof(s));}
static char *itoa(char *e,int v){ // writes backwards from e
    u32 u=v<0?-(u32)v:v;*--e=0;do{*--e='0'+u%10;u/=10;}while(u);if(v<0)*--e='-';return e;}
static int asInt(const Var *v){switch(v->t){case DYN:case CONST:return v->s?atoi(v->s):0;case BOOL:return v->b;case INT:return v->i;case FLOAT:return (int)v->f;}return 0;}
static float asFloat(const Var *v){switch(v->t){case DYN:case CONST:return v->s?atof(v->s):0;case BOOL:return (float)(int)v->b;case INT:return (float)v->i;case FLOAT:return v->f;}return 0;}
static bool asBool(const Var *v){switch(v->t){case BOOL:return v->b;case INT:case OBJ:return v->i!=0;case FLOAT:return v->f!=0;}return false;}
static const char *asText(const Var *v,char *buf){ // buf: 64 bytes; never null
    switch(v->t){
    case DYN:case CONST:return v->s?v->s:"";
    case BOOL:return v->b?"true":"false";
    case INT:return itoa(buf+64,v->i);
    case FLOAT:{int i=(int)v->f;if(v->f==(float)i){if(v->u!=0x80000000u)return itoa(buf+64,i);return "-0";}
        game_format(buf,64,"%f",game_ftod(v->f));return buf;}}
    return "";}
static bool isWhole(const Var *v){ // text or number that the player adds as an integer
    if(v->t>CONST)return v->t==BOOL||v->t==INT;
    const char *s=v->s;if(!s)return true;
    while(*s&&*s!='.')++s;if(!*s)return true;
    ++s;while(*s=='0')++s;return !*s;}

// ---- properties ----
static Var *find(Base *b,u32 sym){
    if(b->vals&&sym<S_NUMBER){Var *v=&b->vals[sym];return v->t==NONE?0:v;}
    for(Prop *p=b->props;p;p=p->next)if(p->sym==sym)return &p->v;
    return 0;}
static void put(Base *b,u32 sym,const Var &v){
    if(sym==S_NOTHING)return;
    if(b->vals&&sym<S_NUMBER){b->vals[sym]=v;return;}
    for(Prop *p=b->props;p;p=p->next)if(p->sym==sym){p->v=v;return;}
    Prop *p=newProp();p->v=v;p->sym=sym;p->next=b->props;b->props=p;}
static void drop(Base *b,u32 sym){
    if(b->vals&&sym<S_NUMBER){b->vals[sym].t=NONE;return;}
    for(Prop **q=&b->props;*q;q=&(*q)->next)if((*q)->sym==sym){Prop *p=*q;*q=p->next;p->next=S->freeProp;S->freeProp=p;return;}}
static bool library(u32 sym,Var *out){
    switch(sym){
    case S_Math:out->p=&S->math;out->t=OBJ;return true;
    case S_global:out->p=&S->global;out->t=OBJ;return true;
    case S_Array:case S_Sound:case S_Color:out->i=sym-S_Array+F_Array;out->t=FUNC;return true;}
    return false;}
static int method(int cls,u32 sym){
    switch(cls){
    case C_MATH:return sym==S_sin?F_sin:0;
    case C_SOUND:return sym==S_attachSound?F_attach:sym==S_start?F_start:sym==S_stop?F_stop:0;
    case C_COLOR:return sym==S_setRGB?F_setRGB:0;}
    return 0;}
static bool getObject(Base *b,u32 sym,Var *out){
    if(sym==S_this){out->p=b;out->t=OBJ;return true;}
    if(Var *v=find(b,sym)){*out=*v;return true;}
    if(b->cls)if(int f=method(b->cls,sym)){out->i=f;out->t=FUNC;return true;}
    if(sym<S_BUILTINS&&library(sym,out))return true;
    if(sym!=S_NOTHING)if(Var *v=find(&S->global,sym)){*out=*v;return true;}
    return false;}
static bool getInst(Inst *i,u32 sym,Var *out){
    if(sym<S_length)switch(sym){
    case S_this:out->p=i;out->t=OBJ;return true;
    case S_root:out->p=S->root;out->t=OBJ;return true;
    case S_global:out->p=&S->global;out->t=OBJ;return true;
    case S_parent:out->p=i->parent?i->parent:i;out->t=OBJ;return true;
    case S_textColor:out->i=i->red<<16|i->green<<8|i->blue;out->t=INT;return true;
    case S_x:out->f=i->x;out->t=FLOAT;return true;
    case S_y:out->f=i->y;out->t=FLOAT;return true;
    case S_xscale:out->f=i->xs;out->t=FLOAT;return true;
    case S_yscale:out->f=i->ys;out->t=FLOAT;return true;
    case S_alpha:out->f=(float)(int)i->alpha*100.0f/255.0f;out->t=FLOAT;return true;
    case S_rotation:out->f=(float)(int)i->rotation;out->t=FLOAT;return true;
    case S_width:case S_height:if(*i->obj==T_FIELD){const Field *f=(const Field*)i->obj;
        out->f=(float)(sym==S_width?f->w:f->h)*((float)(int)f->height/20480.0f);out->t=FLOAT;return true;}}
    return getObject(i,sym,out);}
static void setInst(Inst *i,u32 sym,const Var &v){
    if(sym<S_length)switch(sym){
    case S_x:i->x=asFloat(&v);return;
    case S_y:i->y=asFloat(&v);return;
    case S_xscale:i->xs=asFloat(&v);return;
    case S_yscale:i->ys=asFloat(&v);return;
    case S_text:{char b[64];i->text=v.t==CONST&&v.s?v.s:keep(asText(&v,b));return;}
    case S_alpha:i->alpha=255*asInt(&v)/100;return;
    case S_textColor:{int c=asInt(&v);i->red=c>>16;i->green=c>>8;i->blue=c;return;}
    case S_rotation:i->rotation=asInt(&v)%360;return;
    case S_width:case S_height:if(*i->obj==T_FIELD){Field *f=(Field*)i->obj;s32 n=(s16)(int)(asFloat(&v)*(20480.0f/(float)(int)f->height));
        if(sym==S_width)f->w=n;else f->h=n;return;}}
    put(i,sym,v);}
static inline bool get(Base *b,u32 sym,Var *out){return b->kind==K_INSTANCE?getInst((Inst*)b,sym,out):b->kind!=K_DEAD&&getObject(b,sym,out);}
static inline void set(Base *b,u32 sym,const Var &v){if(b->kind==K_INSTANCE)setInst((Inst*)b,sym,v);else if(b->kind!=K_DEAD)put(b,sym,v);}

static void call(int f,Base *self,int n,const Var *a,Var *out){ // a[0] is the first argument, the rest follow downwards
    switch(f){
    case F_Array:{for(int i=0;i<n;++i)set(self,S_NUMBER+i,a[-i]);Var l;l.i=n;l.t=INT;set(self,S_length,l);return;}
    case F_Sound:self->cls=C_SOUND;return;
    case F_Color:self->cls=C_COLOR;set(self,S_target,n?a[0]:UNDEFINED);return;
    case F_attach:set(self,S_soundName,n?a[0]:UNDEFINED);return;
    case F_start:case F_stop:{Var v=UNDEFINED;char b[64];get(self,S_soundName,&v);const char *s=asText(&v,b);
        if(f==F_stop)cb_stop(s);else cb_play(s,n==2?asBool(&a[-1]):0);return;}
    case F_setRGB:{Var v=UNDEFINED;get(self,S_target,&v);if(v.t!=OBJ||!v.p||((Base*)v.p)->kind!=K_INSTANCE)return;
        Inst *i=(Inst*)v.p;int c=n?asInt(a):0;i->red=c;i->green=c>>8;i->blue=c>>16;return;}
    case F_sin:out->f=game_sin(n?asFloat(a):0);out->t=FLOAT;return;}}

// ---- timelines ----
static void run(const u16 *code,Inst *self);
static void changeState(Inst *i,int from,int to){
    if(*i->obj!=T_BUTTON)return;
    u32 when=from==1&&to==2?1:from==2&&to==1?2:from==2&&to==3?4:from==3&&to==2?8:0;
    const Button *b=(const Button*)i->obj;const Cond *c=(const Cond*)&b->rec[b->nrec];
    for(int n=b->ncond;n--;++c)if(c->when&when&&c->script&&i->parent)run((const u16*)(S->base+c->script),i->parent);}
static Inst *childAt(Inst *i,u32 depth){for(Inst *c=i->child;c&&c->depth<=depth;c=c->next)if(c->depth==depth)return c;return 0;}
static void attach(Inst *i,u32 chr){
    i->chr=chr;u32 o=((const u32*)(S->base+S->file->objects))[chr];i->obj=o?S->base+o:NULL_OBJECT;i->applied=0;
    if(*i->obj==T_SPRITE){u32 n=((const Sprite*)i->obj)->count;if(n&&i->frame>=n)i->frame=0;}}
static Inst *newInst(){ // last freed, first used: stale references then behave as they always did
    Inst *i=S->freeInst;
    if(UNLIKELY(!i)){i=(Inst*)chunk(16*sizeof(Inst));for(int k=0;k<15;++k)i[k].pool=i+k+1;}
    S->freeInst=i->pool;
    i->kind=K_INSTANCE;i->cls=0;i->props=0;i->vals=0;++i->gen;i->flags=PLAYING;i->frame=0;i->obj=NULL_OBJECT;i->chr=0;
    i->m[0]=i->m[3]=1;i->m[1]=i->m[2]=0;i->tx=i->ty=0;
    *(u32*)i->tint.mul=0x40404040;*(u32*)i->tint.add=0;
    i->red=i->green=i->blue=i->alpha=255;i->rotation=0;i->name=S_NOTHING;i->x=i->y=0;i->xs=i->ys=100;i->wx=i->wy=0;
    i->text=0;i->parent=i->child=i->next=0;i->applied=0;return i;}
static void release(Inst *i){
    for(Inst *c=i->child;c;){Inst *n=c->next;release(c);c=n;}
    freeProps(i);i->kind=K_DEAD;++i->gen;i->obj=NULL_OBJECT;i->child=0;i->text=0;i->pool=S->freeInst;S->freeInst=i;}
static Inst *place(Inst *i,u32 depth,u32 chr){
    Inst **q=&i->child;while(*q&&(*q)->depth<depth)q=&(*q)->next;
    Inst *c=*q;
    if(!c||c->depth!=depth){c=newInst();c->parent=i;c->depth=depth;c->next=*q;*q=c;attach(c,chr);}
    else if(c->chr!=chr)attach(c,chr);
    return c;}
static void removeAt(Inst *i,u32 depth){
    Inst **q=&i->child;
    if(!*q)return;
    while((*q)->depth!=depth){q=&(*q)->next;if(!*q)return;}
    Inst *c=*q;
    if(S->focus==c){changeState(c,2,1);S->focus=0;}
    *q=c->next;c->parent=c->next=0;release(c);}
enum{RUN,REPLAY,IDLE};
static bool events(const u16 *p,int n,u32 mask,Inst *c){ // false when the clip went away
    u32 g=c->gen;
    for(;n--;p+=3)if(p[0]&mask){u32 s=p[1]|p[2]<<16;if(s)run((const u16*)(S->base+s),c);if(c->gen!=g)return false;}
    return true;}
static void frame(Inst *i,int mode){
    const u16 *p=(const u16*)(S->base+((const Sprite*)i->obj)->frames[i->frame]);u32 head=*p++;
    if(mode==IDLE){if(!(head&2))return;}
    else{if(head==0&&i->applied==p)return;i->applied=p;}
    u32 g=i->gen;
    for(;;){
        u32 w=*p++;
        switch(w&255){
        case 0:return;
        case 1:{
            u32 depth=*p++,fl=w>>8;Inst *c;u32 chr=0xFFFF;
            if(fl&1)chr=*p++;
            if(mode==IDLE){
                if(fl&2)p+=2+(fl&4?2:0)+(fl&8?2:0);
                if(fl&16)p+=4;
                if(fl&32){u32 n=p[1]>>8,k=p[1]&3;p+=2;if(k&2&&(c=childAt(i,depth))){events(p,n,2,c);if(i->gen!=g)return;}p+=3*n;}
                break;}
            c=chr==0xFFFF?childAt(i,depth):place(i,depth,chr);
            if(c)c->flags|=ALIVE;
            if(fl&2){const s16 *q=(const s16*)p;p+=2+(fl&4?2:0)+(fl&8?2:0);
                if(c){
                    if(fl&4){c->m[0]=(float)q[0]*0.00390625f;c->m[3]=(float)q[1]*0.00390625f;q+=2;}else c->m[0]=c->m[3]=1;
                    if(fl&8){c->m[1]=(float)q[0]*0.00390625f;c->m[2]=(float)q[1]*0.00390625f;q+=2;}else c->m[1]=c->m[2]=0;
                    c->tx=(float)q[0]*0.05f;c->ty=(float)q[1]*0.05f;}}
            if(fl&16){if(c){u16 *t=(u16*)&c->tint;t[0]=p[0];t[1]=p[1];t[2]=p[2];t[3]=p[3];}p+=4;}
            if(fl&32){
                u32 name=p[0],n=p[1]>>8,k=p[1]&3;p+=2;
                if(c){
                    if(name!=0xFFFF){Var v;v.p=c;v.t=OBJ;setInst(i,name,v);c->name=name;}
                    if(k&1&&!(i->flags&LOADED)){i->flags|=LOADED;if(!events(p,n,1,c))k=0;}
                    if(k&2)events(p,n,2,c);
                    if(i->gen!=g)return;}
                p+=3*n;}
            break;}
        case 2:{u32 depth=*p++;
            if(mode!=IDLE)if(Inst *c=childAt(i,depth)){if(c->name!=S_NOTHING)drop(i,c->name);removeAt(i,depth);if(i->gen!=g)return;}
            break;}
        case 3:{u32 s=p[0]|p[1]<<16;p+=2;if(mode==RUN){run((const u16*)(S->base+s),i);if(i->gen!=g)return;}break;}
        case 4:{u32 s=p[0]|p[1]<<16;p+=2;if(mode==RUN&&!(i->flags&LOADED)){run((const u16*)(S->base+s),i);if(i->gen!=g)return;i->flags|=LOADED;}break;}
        }}}
static void gotoFrame(Inst *i,u32 n){
    if(*i->obj!=T_SPRITE)return;
    const Sprite *s=(const Sprite*)i->obj;u32 g=i->gen;
    if(n>=s->count||n==i->frame)return;
    do{
        if(++i->frame==s->count){for(Inst *c=i->child;c;c=c->next)c->flags&=~ALIVE;i->applied=0;i->frame=0;}
        frame(i,REPLAY);if(i->gen!=g||(const u8*)s!=i->obj)return;
    }while(i->frame!=n);}
static void nextFrame(Inst *i){if(*i->obj==T_SPRITE)gotoFrame(i,i->frame+1==((const Sprite*)i->obj)->count?0:i->frame+1);}
static void prevFrame(Inst *i){if(*i->obj==T_SPRITE)gotoFrame(i,i->frame?i->frame-1:((const Sprite*)i->obj)->count-1);}
static void update(Inst *i){
    if(*i->obj==T_SPRITE){
        u32 g=i->gen;
        frame(i,i->flags&PLAYING?RUN:IDLE);
        if(i->gen==g){
            if(i->flags&STOP)i->flags&=~(STOP|PLAYING);
            if(i->flags&PLAY)i->flags=(i->flags&~PLAY)|PLAYING;
            if(i->flags&PLAYING)nextFrame(i);}
    }else if(*i->obj==T_BUTTON){
        const Button *b=(const Button*)i->obj;const Cond *c=(const Cond*)&b->rec[b->nrec];
        for(int n=b->ncond;n--;++c)if(u32 k=c->when>>9){if(hit(k))changeState(i,2,3);else if(freed(k))changeState(i,3,2);}
        if(S->focus==i){if(hit(KEY_ENTER))changeState(i,2,3);else if(freed(KEY_ENTER))changeState(i,3,2);}}
    for(Inst *c=i->child;c;c=c->next)update(c);}

// ---- focus ----
static Inst *spots[32] __attribute__((section(".gap1,\"aw\",@nobits#")));static int nspots,current;
static inline bool mayFocus(const Inst *i){return (*i->obj==T_BUTTON||*i->obj==T_SPRITE)&&i->obj[1]!=0;}
static void collect(Inst *i){
    if(*i->obj==T_BUTTON){
        if(i->obj[1]&&i->flags&FOCUSABLE&&!(i->parent&&i->parent->flags&PLAYING)&&nspots<32){if(S->focus==i)current=nspots;spots[nspots++]=i;}
        else if(S->focus==i){changeState(i,2,1);S->focus=0;}}
    for(Inst *c=i->child;c;c=c->next)if(mayFocus(c)||c->child||S->focus==c)collect(c);}
static inline float mag(float v){return v<0?-v:v;}
static void updateFocus(Inst *root){
    if(down(KEY_ENTER))return;
    nspots=0;current=-1;collect(root);
    if(S->focus&&S->focus->kind==K_INSTANCE&&*S->focus->obj!=T_BUTTON)S->focus=0;
    int was=current;
    if(was==-1){
        if(!nspots)return;
        int best=0;float least=spots[0]->wx+(spots[0]->wy+spots[0]->wy);
        for(int k=1;k<nspots;++k){float v=spots[k]->wx+(spots[k]->wy+spots[k]->wy);if(v<least){least=v;best=k;}}
        current=best;changeState(spots[best],1,2);S->focus=spots[best];return;}
    int key=hit(KEY_DOWN)?KEY_DOWN:hit(KEY_UP)?KEY_UP:hit(KEY_RIGHT)?KEY_RIGHT:hit(KEY_LEFT)?KEY_LEFT:0;
    if(!key)return;
    float x=spots[was]->wx,y=spots[was]->wy,best=99999.0f;bool across=key==KEY_RIGHT||key==KEY_LEFT;
    for(int k=0;k<nspots;++k){
        if(k==was)continue;
        float dx=spots[k]->wx-x,dy=spots[k]->wy-y,along=across?dx:dy,off=mag(across?dy:dx);
        if(key==KEY_DOWN||key==KEY_RIGHT?along<0:along>0)continue;
        if(off<(across?10.0f:60.0f)&&mag(along)<best){best=mag(along);current=k;}}
    if(current!=was){changeState(spots[was],2,1);changeState(spots[current],1,2);S->focus=spots[current];}}

#include "script.inc"
#include "draw.inc"
#include "entry.inc"
// Old functions with addresses inside this image: layout.py keeps these jumps exactly there. The last five are for VIP2CORE.
#define AT(address,to) __asm__(".section .at_" #address ",\"ax\"\n.set push\n.set noreorder\nj " #to "\nnop\n.set pop\n.previous");
AT(20B720,uiClean) AT(20B890,uiPlace) AT(20BE78,uiAddGlobal) AT(20C2F8,uiMember) AT(20C668,uiSetMember) AT(20E0B0,uiNewObject) AT(20E750,uiAsInt)
