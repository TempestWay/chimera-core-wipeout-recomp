// PS4 startup, SysV AMD64 ABI. All addresses are internal to miniBox.
#include <sys/mman.h>
#include <pthread.h>
#include "digest.h"
static int started;
static char status_line[80]="Ready";
static byte *image;
static pthread_mutex_t run_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t stopped=PTHREAD_COND_INITIALIZER;
static int halted;
static int frame_ready;
static pthread_cond_t resume_game=PTHREAD_COND_INITIALIZER;
static void yield_frame(void){
    pthread_mutex_lock(&run_lock);
    frame_ready=1;
    pthread_cond_signal(&stopped);
    while(frame_ready && !halted)pthread_cond_wait(&resume_game,&run_lock);
    pthread_mutex_unlock(&run_lock);
}
static void next_frame(void){
    pthread_mutex_lock(&run_lock);
    if(frame_ready && !halted){
        frame_ready=0;
        pthread_cond_signal(&resume_game);
        while(!frame_ready && !halted)pthread_cond_wait(&stopped,&run_lock);
    }
    pthread_mutex_unlock(&run_lock);
}
static _Thread_local void *game_tcb;
static int verify_image(void){
    struct sha256 hash;
    byte md[32];char hex[65];
    sha256_init(&hash);sha256_update(&hash,&linked,sizeof linked);sha256_sum(&hash,md);
    for(int i=0;i<32;i++)sprintf(hex+2*i,"%02x",md[i]);
    fprintf(stderr,"G3PROBE5 %s\n",hex);
    return !strcmp(hex,"96a212ae05e70c2fe6e6839217c8686e06cf9c7c14afe9b83b9b6a90231e14a1");
}
static _Noreturn void stop(const char *reason){
    pthread_mutex_lock(&run_lock);
    if(!halted){
        snprintf(status_line,sizeof status_line,"Stop   %.58s",reason);
        fprintf(stderr,"WOOC %s\n",status_line);
        halted=1;
        pthread_cond_broadcast(&stopped);
    }
    pthread_mutex_unlock(&run_lock);
    pthread_exit(NULL);
}
#include "upstream/src/runtime.h"
static const struct {const char *nid,*name;} symbols[]={
#include "upstream/src/import_names.inc"
};
const char *runtime_symbol(const char *key){
    for(int i=0;i<sizeof symbols/sizeof *symbols;i++)
        if(!strcmp(key,symbols[i].nid))return symbols[i].name;
    return NULL;
}
uintptr_t runtime_lookup(const RuntimeExport *table,size_t n,const char *key){
    const char *name=runtime_symbol(key);
    if(name)for(int i=0;i<n;i++)if(!strcmp(name,table[i].name))return (uintptr_t)table[i].function;
    return 0;
}
static void missing(unsigned i){
    fprintf(stderr,"WOOC import %u caller +%lx\n",i,(unsigned long)__builtin_return_address(0)-(unsigned long)image);
    const char *s=runtime_symbol(linked.name[i]);stop(s?s:linked.name[i]);
}
// Diagnostic counters cover only guest runtime services compiled by build.sh.
// Avoid per-call output and keep the instrumentation itself uninstrumented.
static uintptr_t endpoints[NI];
static _Thread_local unsigned sample_count,last_epoch;
static unsigned epoch;
void __cyg_profile_func_exit(void *fn,void *caller){}
void __cyg_profile_func_enter(void *fn,void *caller){
    if(!image || halted)return;
    unsigned current=__atomic_load_n(&epoch,__ATOMIC_RELAXED);
    if(last_epoch!=current){last_epoch=current;sample_count=0;}
    unsigned n=++sample_count;
    if(!(current>=10 && current<=11 && n<=256) && (n<4096 || (n&(n-1))))return;
    const char *name="internal";
    for(int i=0;i<NI;i++)if(endpoints[i]==(uintptr_t)fn){
        name=runtime_symbol(linked.name[i]);if(!name)name=linked.name[i];break;
    }
    fprintf(stderr,"WOOC service sample %u calls %u %s caller +%lx\n",current,n,name,(u64)caller-(u64)image);
    if(n>=1048576 && current>=10)stop("service loop without VideoOut");
}
static _Thread_local byte tls[5][2048] __attribute__((aligned(64)));
void set_game_tcb(void *ptr){
    game_tcb=ptr;
    for(int i=0;i<3;i++){
        u64 *m=linked.module[i];
        memcpy(tls[i+2],image+m[3],m[5]);
    }
}
static void *get_tls(u64 *x){
    if(!x || x[0]<2 || x[0]>4 || x[1]>=linked.module[x[0]-2][4])stop("TLS index");
    return tls[x[0]]+x[1];
}
static void *process_parameters(void){return image+linked.proc;}


static void finish(void){stop("exit");}
static int cleanup_count;
static struct {void *fn,*arg,*module;} cleanup[8192];
static int save_cleanup(void *fn,void *arg,void *module){
    if(cleanup_count==8192)return -1;
    cleanup[cleanup_count++]=(typeof(cleanup[0])){fn,arg,module};return 0;
}
static int at_exit(void *fn){return save_cleanup(fn,NULL,NULL);}
static int guard_enter(byte *p){return !*p;}
static void guard_leave(byte *p){*p=1;}
static void *heap_api;
static int set_heap(void *p){heap_api=p;return 0;}
#include "memory.h"
#include "media.h"
#include "video.h"
#include "pad.h"
#include "gnm.h"
#include "commands.h"
static uintptr_t resolve(const char *key,int data){
    static u64 guard=0xd895c157103ac900ULL;
    static int internal=1;
    static const char *prog="eboot.bin";
    #define SERVICE(n,f) if(!strcmp(key,n))return (uintptr_t)(f)
    if(data){
        SERVICE("f7uOxY9mM1U#libkernel",&guard);
        SERVICE("ZT4ODD2Ts9o#libSceLibcInternal",&internal);
        SERVICE("djxxOmW6-aw#libkernel",&prog);
        return 0;
    }
    SERVICE("8G2LB+A3rzg#libc",at_exit);
    SERVICE("tsvEmnenz48#libc",save_cleanup);
    SERVICE("tsvEmnenz48#libSceLibcInternal",save_cleanup);
    SERVICE("3GPpjQdAMTw#libc",guard_enter);
    SERVICE("9rAeANT2tyE#libc",guard_leave);
    SERVICE("uMei1W9uyNo#libc",finish);
    SERVICE("8zTFvBIAIN8#libc",memset);
    SERVICE("Q3VBxCXhUHs#libc",memcpy);
    SERVICE("+P6FRGH4LfA#libc",memmove);
    SERVICE("DfivPArhucg#libc",memcmp);
    SERVICE("j4ViWNHEgww#libc",strlen);
    SERVICE("vNe1w4diLCs#libkernel",get_tls);
    SERVICE("959qrazPIrg#libkernel",process_parameters);
    SERVICE("p5EcQeEeJAE#libkernel",set_heap);
    SERVICE("9BcDykPmo1I#libkernel",runtime_errno);

    #undef SERVICE
    uintptr_t (*resolvers[])(const char*)={runtime_thread_resolve,runtime_mutex_resolve,runtime_kernel_resolve,
        runtime_sema_resolve,runtime_rwlock_resolve,runtime_content_resolve,runtime_json_resolve,runtime_rtc_resolve,runtime_extra_resolve,runtime_services_resolve,memory_service,media_service,video_service,pad_service,gnm_service,command_service};
    char canonical[128];
    if(strstr(key,"#libScePosix")){
        snprintf(canonical,sizeof canonical,"%.11s#libkernel",key);key=canonical;
    }
    for(int j=0;j<sizeof resolvers/sizeof *resolvers;j++){
        uintptr_t p=resolvers[j](key);if(p)return p;
    }
    return 0;
}
static void *run_game(void *unused){
    runtime_content_configure((uint32_t[5]){3,1,0,0,0});
    image=mmap(NULL,LSIZE+65536,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(image==MAP_FAILED)stop("mmap");
    memcpy(image,linked.image,LSIZE);
    byte *stubs=image+LSIZE;
    runtime_set_main_tls(image+linked.tls[0],linked.tls[1],linked.tls[2],linked.tls[3]);
    runtime_thread_attach_main();
    // PS4 TLS uses a separate per-thread pointer in miniBox musl TLS.
    intptr_t offset=(intptr_t)&game_tcb-(intptr_t)__builtin_thread_pointer();
    if(offset<INT32_MIN || offset>INT32_MAX)stop("TCB offset");
    int32_t disp=offset;
    int sites=0;
    for(int s=0;s<13;s++){
        u64 *seg=linked.seg[s];if(!(seg[2]&1))continue;
        for(byte *p=image+seg[0];p+9<=image+seg[0]+seg[1];p++)
            if(*p==101 && !memcmp(p,"\x65\x48\x8b\x04\x25\0\0\0\0",9)){
                p[0]=0x64;memcpy(p+5,&disp,4);p+=8;sites++;
            }
    }
    if(sites!=37)stop("TLS sites");
    u64 *binding[NI]={0};
    for(int j=0;j<NB;j++)binding[linked.bind[j][0]]=linked.bind[j];
    for(unsigned i=0;i<NI;i++){
        byte *p=stubs+32*i;
        uintptr_t handler=(uintptr_t)missing;
        p[0]=0xbf;memcpy(p+1,&i,4);p[5]=0x48;p[6]=0xb8;
        memcpy(p+7,&handler,8);p[15]=0xff;p[16]=0xe0;
    }
    for(int j=0;j<NR;j++){
        u64 *r=linked.rel[j],id=r[2],addr=(u64)image+id;
        if(r[1]){
            addr=resolve(linked.name[id],r[1]==2);
            if(addr && r[1]==1)endpoints[id]=addr;
            if(!addr && binding[id] && binding[id][2]==r[1])addr=(u64)image+binding[id][1];
            if(!addr && r[1]==2)stop(linked.name[id]);
            if(!addr)addr=(u64)(stubs+32*id);
            addr+=r[3];
        }
        memcpy(image+r[0],&addr,8);
    }
    if(mprotect(stubs,61440,PROT_READ|PROT_EXEC))stop("stub protection");
    for(int i=0;i<13;i++){
        u64 *s=linked.seg[i];
        if((s[2]&1) && mprotect(image+s[0],(s[1]+4095)&~4095ULL,PROT_READ|PROT_EXEC))stop("code protection");
    }
    for(int i=0;i<3;i++){
        fprintf(stderr,"WOOC starting module %d\n",i);fflush(stderr);
        int (*init)(u64,void*,void*)=(void*)(image+linked.module[i][2]);
        int rc=init(0,NULL,NULL);
        fprintf(stderr,"WOOC module %d returned %d\n",i,rc);
        if(rc)stop("module init");
    }
    struct {u64 argc;const char *argv[2];} args={1,{"/app0/eboot.bin",NULL}};
    fprintf(stderr,"WOOC entering +0x80\n");fflush(stderr);
    ((void(*)(void*,void(*)(void)))(image+linked.entry))(&args,finish);
    stop("entry returned");
}
// FrameAdvance stays on the original miniBox thread even when a render worker stops.
static void start_runtime(void){
    pthread_t game;
    pthread_attr_t attr;
    int rc=pthread_attr_init(&attr);
    if(!rc){
        rc=pthread_attr_setstacksize(&attr,8u<<20);
        if(!rc)rc=pthread_create(&game,&attr,run_game,NULL);
        pthread_attr_destroy(&attr);
    }
    if(rc){snprintf(status_line,sizeof status_line,"Game thread error %d",rc);return;}
    pthread_mutex_lock(&run_lock);
    while(!halted && !frame_ready)pthread_cond_wait(&stopped,&run_lock);
    pthread_mutex_unlock(&run_lock);
}









