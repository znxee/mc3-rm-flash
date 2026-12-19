// Diagnostic module: keeps the last opens and closes, and every file read that failed.
typedef unsigned u32;typedef int s32;typedef unsigned long long u64 __attribute__((mode(DI)));
struct Log{u32 magic[4];u32 reads,bad,events;u32 e[16][6];u32 ev[128][16];};
extern "C" {
Log readLog={{0x474C4452,0x474C4452,0x31323335,0x474C4452},0,0,0,{},{}};
__attribute__((noinline)) Log *logAt(){return &readLog;}
static s32 thread(){register s32 v __asm__("$2");__asm__ __volatile__("li $3,47\nsyscall\nnop":"=r"(v)::"$3","memory");return v;}
static void keep(u32 kind,s32 fd,u32 a,s32 b,s32 r){Log *l=logAt();u32 *e=l->e[l->bad++&15];e[0]=kind;e[1]=fd;e[2]=a;e[3]=b;e[4]=r;e[5]=l->events;}
s32 readLogged(s32 fd,u32 at,s32 size){s32 r=((s32(*)(s32,u32,s32))0x54A990)(fd,at,size);++logAt()->reads;if(r<0){u32 *f=(u32*)(0x701680+16*fd);u32 flags=f[1],iop=f[0];s32 pos=((s32(*)(s32,s32,s32))0x54A758)(fd,0,1);keep(flags,iop,at,pos,r);}return r;}
__attribute__((used)) void noteClose(s32 fd,u32 *sp,u32 ra){Log *l=logAt();u32 *e=l->ev[l->events++&127];e[0]=2;e[1]=fd;e[2]=thread();e[3]=ra;for(int i=0;i<12;++i)e[4+i]=sp[2*i];}
__attribute__((used)) void noteOpen(s32 fd,u32 *sp){Log *l=logAt();u32 *e=l->ev[l->events++&127];e[0]=1;e[1]=fd;e[2]=thread();e[3]=sp[52];
 const char *p=(const char*)0x700194,*q=p;while(*q&&q<p+1023)++q;q-=44;if(q<p)q=p;char *o=(char*)(e+4);for(int i=0;i<44;++i)o[i]=q[i];}
void closeHook();void openHook();
__asm__(".section .text\n.set push\n.set noreorder\n"
 ".globl closeHook\ncloseHook: addiu $sp,$sp,-32\nsd $4,0($sp)\nsd $31,8($sp)\nmove $6,$31\njal noteClose\naddiu $5,$sp,32\nld $4,0($sp)\nld $31,8($sp)\naddiu $sp,$sp,32\n"
 "addiu $sp,$sp,-160\nj 0x54A5E0\nsd $20,128($sp)\n"
 ".globl openHook\nopenHook: addiu $sp,$sp,-32\nsd $2,0($sp)\nmove $4,$2\njal noteOpen\naddiu $5,$sp,32\nld $2,0($sp)\naddiu $sp,$sp,32\nld $31,208($sp)\nj 0x54A5AC\nld $30,192($sp)\n.set pop\n");
void install(){*(volatile u32*)0x3987B4=0x0C000000|(u32)readLogged>>2;
 *(volatile u32*)0x54A5D8=0x08000000|(u32)closeHook>>2;*(volatile u32*)0x54A5DC=0;
 *(volatile u32*)0x54A5A4=0x08000000|(u32)openHook>>2;*(volatile u32*)0x54A5A8=0;
 ((void(*)(int))0x546C20)(0);((void(*)(int))0x546C20)(2);}
}
