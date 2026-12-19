// Types shared by the native UI: values, the file layout written by uic.py, and the live screen state.
#pragma once
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef signed char s8; typedef short s16; typedef int s32;

// Functions of the game that the UI needs. None of them belongs to the old player.
#define GAME(ret,addr,...) ((ret(*)(__VA_ARGS__))(addr))
#define game_new    GAME(void*,0x3B14D0,u32)
#define game_delete GAME(void,0x3B1588,void*)
#define game_format GAME(int,0x4327C8,char*,int,const char*,...)
#define game_atof   GAME(u64,0x431B58,const char*)
#define game_dtof   GAME(float,0x5509B8,u64)
#define game_ftod   GAME(u64,0x550CA8,float)
#define game_sin    GAME(float,0x41C900,float)
#define game_cos    GAME(float,0x41C7E0,float)
#define game_time   GAME(int,0x398C80,void)
#define game_begin  GAME(void,0x530208,int,int)
// Callbacks the game fills in: texture release/bind/relocate and sound start/stop.
#define cb_release (*(void(**)(void*))0x615790)
#define cb_bind    (*(void(**)(void*))0x70F1BC)
#define cb_fix     (*(void(**)(void*,void*))0x70F1C0)
#define cb_play    (*(void(**)(const char*,int))0x615794)
#define cb_stop    (*(void(**)(const char*))0x615798)
#define LIKELY(x) __builtin_expect(!!(x),1)
#define UNLIKELY(x) __builtin_expect(!!(x),0)

static void copy(void *d,const void *s,u32 n){u8 *a=(u8*)d;const u8 *b=(const u8*)s;while(n--)*a++=*b++;}
static void zero(void *d,u32 n){u8 *a=(u8*)d;while(n&&((u32)a&3)){*a++=0;--n;}u32 *w=(u32*)a;for(;n>=4;n-=4)*w++=0;a=(u8*)w;while(n--)*a++=0;}
static u32 len(const char *s){const char *p=s;while(*p)++p;return p-s;}
static int cmp(const char *a,const char *b){while(*a&&*a==*b){++a;++b;}return (u8)*a-(u8)*b;}
static inline int low(int c){return (u32)(c-'A')<26?c+32:c;}
static bool same(const char *a,const char *b){while(low(*a)==low(*b)){if(!*a)return true;++a;++b;}return false;}

// ---- values ----
enum{DYN,CONST,BOOL,INT,FLOAT,OBJ,FUNC,UNDEF,NONE}; // NONE: an empty slot, never visible to scripts
struct Var{union{s32 i;u32 u;float f;const char *s;void *p;u8 b;};u32 t;};
static const Var ZERO={{0},INT},UNDEFINED={{0},UNDEF};
// The first names of every file, in the order of BUILTINS in uic.py. Up to S_EXACT the letter case matters.
enum{S_this,S_root,S_global,S_parent,S_textColor,S_x,S_y,S_xscale,S_yscale,S_alpha,S_rotation,S_text,S_width,S_height,S_length,
 S_gotoAndPlay,S_gotoAndStop,S_play,S_stop,S_nextFrame,S_prevFrame,S_Math,S_Array,S_Sound,S_Color,S_sin,S_attachSound,S_start,S_setRGB,S_soundName,S_target,S_BUILTINS,
 S_EXACT=S_length,S_NUMBER=0x8000,S_NOTHING=0xFFFF}; // S_NUMBER+n: the name is the decimal number n
enum{F_Array=1,F_Sound,F_Color,F_attach,F_start,F_stop,F_setRGB,F_sin};
struct Prop{Var v;Prop *next;u32 sym;};
enum{K_OBJECT,K_INSTANCE,K_GLOBAL,K_DEAD};
enum{C_PLAIN,C_MATH,C_SOUND,C_COLOR};
struct Base{u8 kind,cls,mark,pad;Prop *props;Var *vals;}; // vals: direct table by name, only for _global and _root
struct Object:Base{Object *next;};                        // next: free list

// ---- file ----
struct File{u32 magic;const void *const *vtable;u32 size;u16 rate,nobj;u32 objects;u16 nsym,hashMask;u32 symbols,buckets,chain,strings;u16 nstr,ntex;u32 textures;float w,h;u32 root,nunique;};
static const u32 MAGIC=0x31564955;
enum{T_SHAPE=1,T_SPRITE,T_BUTTON,T_BITMAP,T_FONT,T_TEXT,T_FIELD}; // first byte of every object
struct Matrix{float a,b,c,d,x,y;};
struct Tint{s8 mul[4],add[4];};
struct Sprite{u8 type,wants;u16 count;u32 frames[1];};
struct Record{u8 states,pad;u16 chr;Matrix m;Tint t;};
struct Cond{u32 when,script;};
struct Button{u8 type,wants,nrec,ncond;Record rec[1];};
struct Shape{u8 type,pad;u16 count;s16 x0,y0,x1,y1;};
struct Batch{u16 tex;u8 nv,shaded;u16 ntri,words;u32 colour;}; // words: the whole batch in 32-bit words
enum{LINES=0xFFFE}; // in tex: a polyline of nv points; ntri holds its width
struct Sheet{s16 size;u16 ntex;u32 rects,texindex,textures;};
struct Font{u8 type,pad;s16 count;u32 codes,advances;s16 ascent,descent,leading,nsheets;u8 ascii[128];Sheet sheets[1];};
struct Glyph{u8 u,v,w,h;s16 x0,y0,x1,y1;};
struct Run{u32 colour;float scale;s32 x,y;u16 tex,n;u32 rects;};struct Letter{u16 glyph;s16 x;};
struct Text{u8 type,pad;u16 count;Matrix m;};
struct Field{u8 type,align;s16 leading;u32 text;u16 var,font;u32 colour;u16 height;s16 sheet;s32 w,h,xmin,ymin;};
static const u8 NULL_OBJECT[4]={0,0,0,0};

// ---- live screen ----
enum{PLAYING=1,PLAY=2,STOP=4,FOCUSABLE=8,LOADED=16,ALIVE=32};
struct Inst:Base{
    const u8 *obj;u16 chr,frame,depth,gen;u32 flags;
    float m[4];float tx,ty;                    // placement, laid out as a Matrix
    Tint tint;
    u8 red,green,blue,alpha;u16 rotation,name; // red, green, blue: text colour
    float x,y,xs,ys,wx,wy;
    const char *text;Inst *parent,*child,*next;const u16 *applied;Inst *pool;
};
struct Arena{Arena *next;u32 used,size,pad;};
struct Chunk{Chunk *next;u32 pad[3];};
struct ObjChunk{ObjChunk *next;Object o[32];};
struct Free{Free *next;u32 size,pad[2];};
struct State{
    Free *free;u32 room,used;
    File *file;u8 *base;u32 nsym,cap;Var *globals,*roots;const char **names;u16 *bucket,*chain;
    Inst *root,*focus,*freeInst;Prop *freeProp;Object *freeObj;Chunk *chunks;ObjChunk *objChunks;Arena *arena;
    Base global,math;u32 liveObj,text,maxObj,maxText;void *const *tex;
};
struct Context{float clock;File *file;State *s;u32 spare[15];};
struct Input{u8 key[256];const void *map;s32 count;void *mapper[4];u8 *value[4];u8 pad[4];u8 anyPad;};
