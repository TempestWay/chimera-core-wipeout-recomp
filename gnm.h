// Startup packet builders, based on shadPS4 gnmdriver.cpp, base PS4.
#include "sequences.h"
_Static_assert(sizeof CtxInitSequence400==0x62*4,"context packet");
static int no_validation(void){return 0x80d13fff;}
static unsigned hw350(uint32_t *out,unsigned n){
    if(!out || n<256)return 0;
    memcpy(out,ClearStateSequence,sizeof ClearStateSequence);
    memcpy(out+12,InitSequence350+2,sizeof InitSequence350-8);
    unsigned used=10+sizeof InitSequence350/4;
    out[used]=0xc0001000u|((254-used)<<16);out[used+1]=0;
    return 256;
}
static unsigned ctx400(uint32_t *out,unsigned n){
    if(!out || n!=256)return 0;
    memcpy(out,CtxInitSequence400,sizeof CtxInitSequence400);
    return 256;
}
static unsigned dispatch_init(uint32_t *out,unsigned n){
    if(!out || n<256)return 0;
    const uint32_t seq[]={0xc0017602,0x216,~0u,0xc0017602,0x217,~0u,0xc0017602,0x215,0x170,
        0xc0055800,0x28000000,0,0,0,0,10,0xc0ee1000,0};
    memcpy(out,seq,sizeof seq);return 256;
}
static struct compute_ring {uint32_t *base,*read;unsigned length,pipe,queue;} rings[64];
static int map_compute(unsigned pipe,unsigned queue,uint32_t *base,unsigned n,uint32_t *read){
    if(pipe>=7)return 0x80d17000;
    if(queue>=8)return 0x80d17001;
    if(!n || (n&(n-1)))return 0x80d17002;
    if(!base || (uintptr_t)base%256)return 0x80d17003;
    if(!read || (uintptr_t)read%4)return 0x80d17004;
    for(int i=0;i<64;i++)if(!rings[i].base){
        rings[i]=(struct compute_ring){base,read,n,pipe,queue};*read=0;
        fprintf(stderr,"WOOC compute queue %d, %u words\n",i+1,n);
        return i+1;
    }
    return 0x8eee00ff;
}
static int unmap_compute(unsigned id){
    if(!id || id>64 || !rings[id-1].base)return 0x80d17001;
    rings[id-1]=(struct compute_ring){0};return 0;
}
static int create_stream(u64 param,unsigned *id){
    if(!param || !id)return 3;
    *id=1;return 0;
}
static int begin_work(unsigned stream,u64 *out){
    if(!out)return 3;
    *out=stream<16;return stream>=16;
}
static int end_work(u64 work){return !work || (work>>56)>15?2:0;}
static uintptr_t gnm_service(const char *key){
    static const RuntimeExport api[]={
        {"sceGnmValidateDisableDiagnostics",no_validation},{"sceGnmValidateDisableDiagnostics2",no_validation},
        {"sceGnmValidateDispatchCommandBuffers",no_validation},{"sceGnmValidateDrawCommandBuffers",no_validation},
        {"sceGnmValidateResetState",no_validation},{"sceGnmValidationRegisterMemoryCheckCallback",no_validation},
        {"sceGnmValidateGetDiagnostics",no_validation},{"sceGnmValidateGetDiagnosticInfo",no_validation},
        {"sceGnmValidateGetVersion",retail_off},{"sceGnmValidateOnSubmitEnabled",retail_off},
        {"sceGnmGetGpuBlockStatus",retail_off},{"sceGnmGetGpuInfoStatus",retail_off},
        {"sceGnmDebugHardwareStatus",retail_off},{"sceGnmGetLastWaitedAddress",retail_off},
        {"sceGnmDrawInitDefaultHardwareState350",hw350},{"sceGnmDrawInitToDefaultContextState400",ctx400},
        {"sceGnmDispatchInitDefaultHardwareState",dispatch_init},
        {"sceGnmMapComputeQueue",map_compute},{"sceGnmMapComputeQueueWithPriority",map_compute},
        {"sceGnmUnmapComputeQueue",unmap_compute},{"sceGnmCreateWorkloadStream",create_stream},
        {"sceGnmBeginWorkload",begin_work},{"sceGnmEndWorkload",end_work}
    };
    return RUNTIME_LOOKUP(api,key);
}
