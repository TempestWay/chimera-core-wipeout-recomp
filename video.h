// VideoOut and GNM startup. No command submission until a renderer is available.
static void *tess_ring(void){
    static void *addr;
    if(!addr){
        if(map_region(&addr,256ULL<<20,3,0,0,65536,0))stop("tessellation memory");
        fprintf(stderr,"WOOC GNM tessellation pool ready\n");
    }
    return addr;
}
static int offchip_size(void){return 0x800000;}
static int retail_off(void){return 0;}
static int retail_unsupported(void){return 0x8eee00ff;}
static struct {
    int opened,rate;
    void *buffers[16];
    uint32_t attributes[16][10];
} display;
static int video_open(int user,int bus,int index,const void *options){
    if(index || bus || display.opened)return 0x80290001;
    display.opened=1;
    fprintf(stderr,"WOOC VideoOut opened\n");return 1;
}
static int set_rate(int h,int rate){
    if(h!=1 || rate<0 || rate>2)return 0x80290001;
    display.rate=rate;return 0;
}
static int resolution(int h,void *out){
    struct {int width,height,pw,ph;u64 refresh;float inches;unsigned reserved[4];} info={1920,1080,1920,1080,3,50};
    if(!out || h!=1)return 0x80290001;
    memcpy(out,&info,sizeof info);return 0;
}
static int capabilities(int h,u64 *out){
    if(!out || h!=1)return 0x80290001;
    *out=0;return 0;
}
static void mode_any(uint32_t *out,unsigned n){
    if(!out || n!=32)stop("unsupported display mode layout");
    memset(out,255,n);*out=n;
}
static int mode_config(int h,unsigned reserved,const byte *mode){
    if(h!=1 || reserved || !mode || mode[6]!=255)return 0x80290001;
    return 0;
}
static void set_buffer(uint32_t *out,unsigned fmt,unsigned tile,unsigned aspect,unsigned w,unsigned h,unsigned pitch){
    uint32_t attr[10]={fmt,tile,aspect,w,h,pitch};
    if(out)memcpy(out,attr,sizeof attr);
}
static int register_buffers(int h,unsigned start,void **ptr,unsigned count,uint32_t *attr){
    if(h!=1 || !ptr || !attr || !count || !fits(start,count,16))return 0x80290001;
    for(int i=0;i<count;i++){
        display.buffers[start+i]=ptr[i];
        memcpy(display.attributes[start+i],attr,40);
    }
    fprintf(stderr,"WOOC VideoOut registered %u buffers %ux%u\n",count,attr[3],attr[4]);
    return start;
}
typedef struct {u64 id;int16_t filter;uint16_t flags;uint32_t fflags;u64 data;void *userdata;} Event;
typedef struct {int used;Event slots[32];unsigned pending;} Queue;
static Queue queues[32];
static int create_queue(Queue **out,const char *name){
    if(!out)return 0x80020016;
    for(int i=0;i<32;i++)if(!queues[i].used){
        queues[i]=(Queue){.used=1};*out=&queues[i];
        fprintf(stderr,"WOOC event queue %.48s\n",name?name:"");return 0;
    }
    return 0x8002000c;
}
static int destroy_queue(Queue *q){if(!q)return 0x80020016;q->used=0;return 0;}
static int subscribe(Queue *q,u64 id,int filter,void *user){
    if(!q || !q->used)return 0x80020016;
    for(int i=0;i<32;i++)if(!q->slots[i].filter){
        q->slots[i]=(Event){id,filter,1,0,0,user};return 0;
    }
    return 0x8002000c;
}
static int user_event(Queue *q,int id){return subscribe(q,id,-11,NULL);}
static int gpu_event(Queue *q,int id,void *user){return subscribe(q,id,-14,user);}
static int flip_event(Queue *q,int h,void *user){return subscribe(q,0,-13,user);}
static int blank_event(Queue *q,int h,void *user){return subscribe(q,1,-13,user);}
static int trigger_event(Queue *q,int id,void *user){
    if(!q || !q->used)return 0x80020016;
    for(int i=0;i<32;i++)if(q->slots[i].filter==-11 && q->slots[i].id==(u64)id){
        q->slots[i].userdata=user;q->pending|=1u<<i;return 0;
    }
    return 0x80020002;
}
static void *user_data(Event *ev){return ev?ev->userdata:NULL;}
static int wait_queue(Queue *q,Event *ev,int n,int *got,unsigned *timeout){
    if(!q || !ev || !got || n<1)return 0x80020016;
    *got=0;
    if(!q->pending && !timeout)stop("event wait requires GPU scheduler");
    if(!q->pending)return 0x8002003c;
    while(q->pending && *got<n){
        int i=__builtin_ctz(q->pending);
        ev[(*got)++]=q->slots[i];q->pending&=~(1u<<i);
    }
    return 0;
}
static uintptr_t video_service(const char *key){
    static const RuntimeExport table[]={
        {"sceGnmGetTheTessellationFactorRingBufferBaseAddress",tess_ring},
        {"sceGnmGetOffChipTessellationBufferSize",offchip_size},
        {"sceGnmDriverCaptureInProgress",retail_off},{"sceGnmDriverTraceInProgress",retail_off},
        {"sceGnmIsUserPaEnabled",retail_off},{"sceRazorIsLoaded",retail_off},
        {"sceGnmRegisterOwner",retail_unsupported},{"sceGnmRegisterResource",retail_unsupported},
        {"sceGnmSetResourceRegistrationUserMemory",retail_unsupported},
        {"sceGnmQueryResourceRegistrationUserMemoryRequirements",retail_unsupported},
        {"sceVideoOutOpen",video_open},{"sceVideoOutSetFlipRate",set_rate},
        {"sceVideoOutGetResolutionStatus",resolution},{"sceVideoOutGetDeviceCapabilityInfo_",capabilities},
        {"sceVideoOutSetBufferAttribute",set_buffer},{"sceVideoOutRegisterBuffers",register_buffers},
        {"sceVideoOutModeSetAny_",mode_any},{"sceVideoOutConfigureOutputMode_",mode_config},
        {"sceKernelCreateEqueue",create_queue},{"sceKernelDeleteEqueue",destroy_queue},
        {"sceKernelAddUserEvent",user_event},{"sceKernelTriggerUserEvent",trigger_event},
        {"sceKernelGetEventUserData",user_data},{"sceKernelWaitEqueue",wait_queue},
        {"sceGnmAddEqEvent",gpu_event},{"sceVideoOutAddFlipEvent",flip_event},
        {"sceVideoOutAddVblankEvent",blank_event}
    };
    return RUNTIME_LOOKUP(table,key);
}
