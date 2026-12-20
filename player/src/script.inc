// The script machine. Operations are numbered as OPS in uic.py.
enum{O_END,O_PUSHS,O_PUSHI,O_PUSHL,O_PUSHF,O_PUSHB,O_PUSHO,O_GETV,O_GETVD,O_SETV,O_SETVD,O_GETM,O_GETMD,O_SETM,O_SETMD,O_GETG,O_GETR,O_GETT,O_SETG,O_SETR,O_SETT,
 O_CALL,O_CALLD,O_NEW,O_ADD2,O_ADD,O_SUB,O_MUL,O_DIV,O_MOD,O_INC,O_DEC,O_AND,O_OR,O_NOT,O_BAND,O_BOR,O_BXOR,O_SHL,O_SHR,O_USHR,O_EQ,O_EQS,O_LT,O_LT2,O_LTS,O_EQ2,O_GT2,
 O_CAT,O_LEN,O_SUBSTR,O_INT,O_RANDOM,O_CHR,O_ORD,O_TIME,O_TYPEOF,O_DUP,O_SWAP,O_POP,O_JMP,O_JT,O_JF,O_GOTO,O_NEXT,O_PREV,O_PLAY,O_STOP,
 O_EQSC,O_JEQSC,O_JNESC,O_EQ2I,O_JEQ2I,O_JNE2I,O_LT2I,O_GT2I,O_JGSNE,O_JGINE,O_COUNT};
static u32 key(const Var *v,bool create){ // the name a computed index stands for
    if(v->t==INT&&(u32)v->i<0x7000)return S_NUMBER+v->i;
    char b[64];const char *s=asText(v,b);return create?addName(s,true):findName(s);}
static bool eqText(const Var *v,const char *s){char b[64];return !cmp(asText(v,b),s);}
static bool eqInt(const Var *v,int n){
    switch(v->t){case DYN:case CONST:{char b[64];return !cmp(v->s?v->s:"",itoa(b+64,n));}case FLOAT:return v->f==(float)n;}
    return asInt(v)==n;}
static bool equal(const Var *a,const Var *b){
    if(a->t<BOOL||b->t<BOOL){char x[64],y[64];return !cmp(asText(a,x),asText(b,y));}
    if(a->t==FLOAT||b->t==FLOAT)return asFloat(a)==asFloat(b);
    if(a->t!=INT&&b->t!=INT)return true; // as the original player does
    return asInt(a)==asInt(b);}
static int order(const Var *a,const Var *b){ // below, at or above zero
    if(a->t<BOOL||b->t<BOOL){char x[64],y[64];return cmp(asText(a,x),asText(b,y));}
    float x=asFloat(a),y=asFloat(b);return x<y?-1:x>y?1:0;}
static void join(Var *a,const Var *b){
    char x[64],y[64];const char *s=asText(a,x),*t=asText(b,y);u32 n=len(s),m=len(t);char *d=newText(n+m);copy(d,s,n);copy(d+n,t,m+1);a->s=d;a->t=DYN;}
static void invoke(Base *o,u32 sym,int n,const Var *a,Var *out){
    Var f;
    if(o->kind==K_INSTANCE){
        Inst *i=(Inst*)o;
        switch(sym){
        case S_gotoAndPlay:if(i->flags&PLAYING)return;gotoFrame(i,(u16)((n?asInt(a):0)-1));i->flags|=PLAY;return;
        case S_gotoAndStop:gotoFrame(i,(u16)((n?asInt(a):0)-1));i->flags|=STOP;return;
        case S_play:i->flags|=PLAY;return;
        case S_stop:i->flags|=STOP;return;
        case S_nextFrame:nextFrame(i);return;
        case S_prevFrame:prevFrame(i);return;}
        if(sym>=S_BUILTINS||!library(sym,&f))return;
    }else if(o->kind==K_DEAD||!getObject(o,sym,&f))return;
    out->i=0;out->t=OBJ;
    if(f.t==FUNC)call(f.i,o,n,a,out);}

static int depthOfRun; // a script can start another one by moving a timeline
// The values of the running scripts. They live on the stack of the thread that updates the screen, as in the old player: a static
// array would not fit in the old player's place. Long array literals push every element first, so one script may need many.
enum{VALUES_MAX=600};
static Var *vmTop,*vmEnd;
#ifndef MODULE
static u32 vmDeepest;
#endif
static void execute(const u16 *pc,Inst *self);
static void __attribute__((noinline)) run(const u16 *pc,Inst *self){
    if(depthOfRun){execute(pc,self);return;}
    Var values[VALUES_MAX];vmTop=values;vmEnd=values+VALUES_MAX;execute(pc,self);vmTop=vmEnd=0;}
static void __attribute__((noinline)) execute(const u16 *pc,Inst *self){
    if(depthOfRun>=12)return;
    Var *const stack=vmTop,*sp=stack+3,*const limit=vmEnd-4;if(stack+16>limit)return;++depthOfRun;const u32 *strings=(const u32*)(S->base+S->file->strings);u32 g=self->gen;int left=65535; // actions this run may still do, as in the original player; uic.py charges them with COUNT
    stack[0]=stack[1]=stack[2]=stack[3]=UNDEFINED;
#define STR(n) ((const char*)(S->base+strings[n]))
#define TO(v,ty,field) (sp->field=(v),sp->t=(ty))
#define JUMP(d) pc+=(d)
    while(sp<limit&&sp>=stack){
#ifndef MODULE
        {u32 n=sp-(vmEnd-VALUES_MAX);if(n>vmDeepest)vmDeepest=n;}
#endif
        u32 w=*pc++;
        switch(w&255){
        case O_END:goto done;
        case O_PUSHS:++sp;sp->s=STR(*pc++);sp->t=CONST;break;
        case O_PUSHI:++sp;sp->i=(s16)*pc++;sp->t=INT;break;
        case O_PUSHL:++sp;sp->u=pc[0]|pc[1]<<16;sp->t=INT;pc+=2;break;
        case O_PUSHF:++sp;sp->u=pc[0]|pc[1]<<16;sp->t=FLOAT;pc+=2;break;
        case O_PUSHB:++sp;sp->u=w>>8;sp->t=BOOL;break;
        case O_PUSHO:++sp;sp->p=w>>8==0?(Base*)self:w>>8==1?(Base*)S->root:&S->global;sp->t=OBJ;break;
        case O_GETV:{u32 s=*pc++;++sp;if(!getInst(self,s,sp)){*sp=ZERO;setInst(self,s,ZERO);}break;} // reading creates it
        case O_GETVD:{u32 s=key(sp,true);if(!getInst(self,s,sp)){*sp=ZERO;setInst(self,s,ZERO);}break;}
        case O_SETV:setInst(self,*pc++,*sp);--sp;break;
        case O_SETVD:setInst(self,key(sp-1,true),*sp);sp-=2;break;
        case O_GETM:case O_GETMD:{
            u32 s;if((w&255)==O_GETM)s=*pc++;else{s=key(sp,false);--sp;}
            if(sp->t!=OBJ||!sp->p){if(sp->t<BOOL&&s==S_length){TO((s32)len(sp->s?sp->s:""),INT,i);break;}goto done;}
            if(!get((Base*)sp->p,s,sp))*sp=ZERO;
            break;}
        case O_SETM:{Base *o=sp[-1].t==OBJ?(Base*)sp[-1].p:0;u32 s=*pc++;if(o)set(o,s,*sp);sp-=2;break;}
        case O_SETMD:{Base *o=sp[-2].t==OBJ?(Base*)sp[-2].p:0;if(o)set(o,key(sp-1,true),*sp);sp-=3;break;}
        case O_GETG:{u32 s=*pc++;++sp;
            if(LIKELY(s<S_NUMBER&&S->globals[s].t!=NONE))*sp=S->globals[s];else if(!getObject(&S->global,s,sp))*sp=ZERO;break;}
        case O_GETR:++sp;if(!getInst(S->root,*pc++,sp))*sp=ZERO;break;
        case O_GETT:++sp;if(!getInst(self,*pc++,sp))*sp=ZERO;break;
        case O_SETG:put(&S->global,*pc++,*sp);--sp;break;
        case O_SETR:setInst(S->root,*pc++,*sp);--sp;break;
        case O_SETT:setInst(self,*pc++,*sp);--sp;break;
        case O_CALL:{
            int n=w>>8&63,m=w>>14;u32 s=*pc++;Base *o;
            if(m)o=m==1?(Base*)self:m==2?(Base*)S->root:&S->global;else{if(sp->t!=OBJ||!sp->p)goto done;o=(Base*)(sp--)->p;}
            if(sp-n<stack)goto done;
            Var r=UNDEFINED;vmTop=sp+1;invoke(o,s,n,sp,&r);sp-=n;*++sp=r;if(self->gen!=g)goto done;break;}
        case O_CALLD:{u32 s=key(sp--,false);if(sp->t!=OBJ||!sp->p)goto done;Base *o=(Base*)(sp--)->p;int n=asInt(sp--);
            if(n<0||sp-n<stack)goto done;Var r=UNDEFINED;vmTop=sp+1;invoke(o,s,n,sp,&r);sp-=n;*++sp=r;if(self->gen!=g)goto done;break;}
        case O_NEW:{int n=w>>8;Object *o=newObject();Var f,r=UNDEFINED;u32 s=*pc++;if(sp-n<stack)n=0;
            if(getObject(o,s,&f)&&f.t==FUNC)call(f.i,o,n,sp,&r);sp-=n;++sp;sp->p=(Base*)o;sp->t=OBJ;break;}
        case O_ADD2:--sp;if(sp->t>=BOOL&&sp[1].t>=BOOL)TO(asFloat(sp+1)+asFloat(sp),FLOAT,f);else join(sp,sp+1);break;
        case O_ADD:--sp;if(isWhole(sp)&&isWhole(sp+1))TO(asInt(sp)+asInt(sp+1),INT,i);else TO(asFloat(sp)+asFloat(sp+1),FLOAT,f);break;
        case O_SUB:--sp;if(isWhole(sp)&&isWhole(sp+1))TO(asInt(sp)-asInt(sp+1),INT,i);else TO(asFloat(sp)-asFloat(sp+1),FLOAT,f);break;
        case O_MUL:--sp;TO(asFloat(sp)*asFloat(sp+1),FLOAT,f);break;
        case O_DIV:{--sp;float d=asFloat(sp+1);if(d==0)TO("#ERROR#",CONST,s);else TO(asFloat(sp)/d,FLOAT,f);break;}
        case O_MOD:{--sp;int d=asInt(sp+1);TO(d?asInt(sp)%d:0,INT,i);break;}
        case O_INC:TO(asFloat(sp)+1.0f,FLOAT,f);break;
        case O_DEC:TO(asFloat(sp)-1.0f,FLOAT,f);break;
        case O_AND:--sp;TO(asBool(sp)&&asBool(sp+1),BOOL,u);break;
        case O_OR:--sp;TO(asBool(sp)||asBool(sp+1),BOOL,u);break;
        case O_NOT:TO(!asBool(sp),BOOL,u);break;
        case O_BAND:--sp;TO(asInt(sp)&asInt(sp+1),INT,i);break;
        case O_BOR:--sp;TO(asInt(sp)|asInt(sp+1),INT,i);break;
        case O_BXOR:--sp;TO(asInt(sp)^asInt(sp+1),INT,i);break;
        case O_SHL:--sp;TO((s32)((u32)asInt(sp)<<(asInt(sp+1)&31)),INT,i);break;
        case O_SHR:--sp;TO(asInt(sp)>>(asInt(sp+1)&31),INT,i);break;
        case O_USHR:--sp;TO((s32)((u32)asInt(sp)>>(asInt(sp+1)&31)),INT,i);break;
        case O_EQ:--sp;TO(mag(asFloat(sp)-asFloat(sp+1))<0.0001f,BOOL,u);break;
        case O_LT:--sp;TO(asFloat(sp)<asFloat(sp+1),BOOL,u);break;
        case O_EQS:{--sp;char x[64],y[64];TO(!cmp(asText(sp,x),asText(sp+1,y)),BOOL,u);break;}
        case O_LTS:{--sp;char x[64],y[64];TO(cmp(asText(sp,x),asText(sp+1,y))<0,BOOL,u);break;}
        case O_LT2:--sp;TO(order(sp,sp+1)<0,BOOL,u);break;
        case O_GT2:--sp;TO(order(sp,sp+1)>0,BOOL,u);break;
        case O_EQ2:--sp;TO(equal(sp,sp+1),BOOL,u);break;
        case O_CAT:--sp;join(sp,sp+1);break;
        case O_LEN:{char b[64];TO((s32)len(asText(sp,b)),INT,i);break;}
        case O_SUBSTR:{sp-=2;char b[64];const char *s=asText(sp,b);int l=len(s),from=asInt(sp+1),n=asInt(sp+2); // counts from zero
            if(from<0||from>=l||n<0){TO("",CONST,s);break;}
            if(n>l-from)n=l-from;char *d=newText(n);copy(d,s+from,n);d[n]=0;TO(d,DYN,s);break;}
        case O_INT:TO(asInt(sp),INT,i);break;
        case O_RANDOM:{int n=asInt(sp);randomSeed=214013*(u32)randomSeed+0x269EC3;TO(n?(randomSeed>>16)%n:0,INT,i);break;}
        case O_CHR:{int c=asInt(sp);char *d=newText(1);d[0]=c;d[1]=0;TO(d,DYN,s);break;}
        case O_ORD:{char b[64];TO(*(const s8*)asText(sp,b),INT,i);break;}
        case O_TIME:++sp;TO(game_time(),INT,i);break;
        case O_TYPEOF:TO(sp->t<BOOL?"string":sp->t==INT||sp->t==FLOAT?"number":sp->t==OBJ?"object":sp->t==BOOL?"bool":"undefined",CONST,s);break;
        case O_DUP:sp[1]=sp[0];++sp;break;
        case O_SWAP:{Var t=sp[0];sp[0]=sp[-1];sp[-1]=t;break;}
        case O_POP:--sp;break;
        case O_JMP:{s16 d=*pc++;JUMP(d);break;}
        case O_JT:{s16 d=*pc++;bool t=asBool(sp--);if(t)JUMP(d);break;}
        case O_JF:{s16 d=*pc++;bool t=asBool(sp--);if(!t)JUMP(d);break;}
        case O_GOTO:vmTop=sp+1;gotoFrame(self,*pc++);if(self->gen!=g)goto done;break;
        case O_NEXT:vmTop=sp+1;nextFrame(self);if(self->gen!=g)goto done;break;
        case O_PREV:vmTop=sp+1;prevFrame(self);if(self->gen!=g)goto done;break;
        case O_PLAY:self->flags|=PLAY;break;
        case O_STOP:self->flags|=STOP;break;
        case O_EQSC:{bool r=eqText(sp,STR(*pc++));TO(r,BOOL,u);break;}
        case O_JEQSC:{bool r=eqText(sp--,STR(pc[0]));s16 d=pc[1];pc+=2;if(r)JUMP(d);break;}
        case O_JNESC:{bool r=eqText(sp--,STR(pc[0]));s16 d=pc[1];pc+=2;if(!r)JUMP(d);break;}
        case O_EQ2I:{bool r=eqInt(sp,(s16)*pc++);TO(r,BOOL,u);break;}
        case O_JEQ2I:{bool r=eqInt(sp--,(s16)pc[0]);s16 d=pc[1];pc+=2;if(r)JUMP(d);break;}
        case O_JNE2I:{bool r=eqInt(sp--,(s16)pc[0]);s16 d=pc[1];pc+=2;if(!r)JUMP(d);break;}
        case O_LT2I:case O_GT2I:{Var n;n.i=(s16)*pc++;n.t=INT;int r=order(sp,&n);TO((w&255)==O_LT2I?r<0:r>0,BOOL,u);break;}
        case O_JGSNE:case O_JGINE:{ // "if a global is not this constant, jump": most of what the screens do
            Var t;const Var *v=pc[0]<S_NUMBER?&S->globals[pc[0]]:0;
            if(UNLIKELY(!v||v->t==NONE)){if(!getObject(&S->global,pc[0],&t))t=ZERO;v=&t;}
            bool r=(w&255)==O_JGSNE?eqText(v,STR(pc[1])):eqInt(v,(s16)pc[1]);s16 d=pc[2];pc+=3;if(!r)JUMP(d);break;}
        case O_COUNT:if((left-=*pc++)<0)goto done;break;
        default:goto done;}}
done:
    vmTop=stack;    --depthOfRun;}
#undef STR
#undef TO
#undef JUMP
