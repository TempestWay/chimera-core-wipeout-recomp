// SysV register and command-buffer adapters for the base-console profile.
typedef uint32_t U;
static float output_gamma=1;
static int gamma_set(float *settings,float gamma){
    if(!settings)return 0x80290002;
    if(!(gamma>=0.1f && gamma<=2.f))return 0x80290001;
    *settings=gamma;return 0;
}
static int adjust_color(int h,const float *settings){
    if(!settings)return 0x80290002;
    if(h!=1 || !display.opened)return 0x8029000b;
    output_gamma=*settings;
    fprintf(stderr,"WOOC gamma %f\n",(double)output_gamma);
    return 0;
}
static u64 labels[16];
static u64 flip_count,flip_arg;
static U flip_index=~0u;
static int pending(int h){return h==1 && display.opened?0:0x8029000b;}
static int flip_status(int h,u64 *out){
    if(!out)return 0x80290002;
    if(pending(h))return 0x8029000b;
    memset(out,0,64);out[0]=flip_count;out[3]=flip_count?flip_arg:UINT64_MAX;out[7]=flip_index;
    return 0;
}
static int flip_wait(U *p,U n,int h,U index){
    if(!p || n!=7 || h!=1 || index>=16)return -1;
    u64 addr=(u64)&labels[index];
    U seq[]={0xc0053c00,0x13,addr,addr>>32,0,~0u,10};
    memcpy(p,seq,sizeof seq);return 0;
}
static int vgt(U *p,U n,U group,U partial,U mode){
    if(!p || n!=3 || group>=256 || (partial|mode)>1)return -1;
    p[0]=0xc0016900;p[1]=0x2aa;p[2]=group|(partial<<16);return 0;
}
static int reset_vgt(U *p,U n){return vgt(p,n,255,0,0);}
static int vs_set(U *p,U n,const U *v,U mod){
    if(!p || n<29 || !v || v[1] || (mod&0xfcfffc3f))return -1;
    U regs=mod?(v[2]&0xfcfffc3f)|mod:v[2];
    U seq[]={0xc0027600,0x48,v[0],0,0xc0027600,0x4a,regs,v[3],
        0xc0016900,0x207,v[6],0xc0016900,0x1b1,v[4],0xc0016900,0x1c3,v[5],0xc00a1000,0};
    memcpy(p,seq,sizeof seq);return 0;
}
static int ps_set(U *p,U n,const U *v){
    if(!p || n<40 || (v && v[1]))return -1;
    if(!v){
        U disabled[]={0xc0027600,8,0,0,0xc0016900,0x203,0,0xc0016900,0x8f,15,0xc01c1000,0};
        memcpy(p,disabled,sizeof disabled);return 0;
    }
    U seq[]={0xc0027600,8,v[0],0,0xc0027600,10,v[2],v[3],
        0xc0026900,0x1c4,v[4],v[5],0xc0026900,0x1b3,v[6],v[7],
        0xc0016900,0x1b6,v[8],0xc0016900,0x1b8,v[9],
        0xc0016900,0x203,v[10],0xc0016900,0x8f,v[11],0xc00a1000,0};
    memcpy(p,seq,sizeof seq);return 0;
}
static int embedded_vs(U *p,U n,U id,U mod){
    if(id)return -1;
    U v[8];
    memcpy(v,shader_code+24,sizeof v);
    v[0]=(uintptr_t)shader_code>>8;
    return vs_set(p,n,v,0);
}
static int embedded_ps(U *p,U n,U id,U mod){
    if(id>1)return -1;
    const U *code=id?ps1_code:ps0_code;
    U v[12];
    memcpy(v,code+(id?14:16),sizeof v);
    v[0]=(uintptr_t)code>>8;
    return ps_set(p,n,v);
}
static void encode_updates(U *p,U first,U end){
    for(U i=first;i<end;i+=2+((p[i]>>16)&0x3fff)){
        p[i]=(p[i]&0xffff0000)|0x1000;
        p[i+1]|=0xc01e0000;
    }
}
static int update_vs(U *p,U n,const U *v,U mod){
    if(vs_set(p,n,v,mod))return -1;
    encode_updates(p,8,17);
    return 0;
}
static int update_ps(U *p,U n,const U *v){
    if(ps_set(p,n,v))return -1;
    encode_updates(p,v?8:4,v?28:7);
    return 0;
}
static int legacy_ps(U *p,U n,const U *v){
    if(v)return ps_set(p,n,v);
    if(!p || n<40)return -1;
    U seq[40]={0xc0027600,8,0,0,0xc0016900,0x203,0,0xc01f1000};
    memcpy(p,seq,sizeof seq);return 0;
}
static int legacy_update(U *p,U n,const U *v){
    if(v)return update_ps(p,n,v);
    if(legacy_ps(p,n,v))return -1;
    encode_updates(p,4,7);
    return 0;
}
static int cs_set(U *p,U n,const U *v,U mod){
    if(!p || n<25 || !v || v[1] || (mod&0xfffffc3f))return -1;
    U regs=mod?(v[2]&0xfffffc3f)|mod:v[2];
    U seq[]={0xc0027600,0x20c,v[0],0,0xc0027600,0x212,regs,v[3],
        0xc0037600,0x207,v[4],v[5],v[6],0xc00a1000,0};
    memcpy(p,seq,sizeof seq);return 0;
}
static int legacy_cs(U *p,U n,const U *v){return cs_set(p,n,v,0);}
static int draw_offset(U *p,U n,U offset,U count,U flags){
    if(!p || n!=9)return -1;
    U seq[9]={0xc0033500|(flags&1),count,offset,count,0,0xc0021000};
    memcpy(p,seq,sizeof seq);return 0;
}
static int draw_auto(U *p,U n,U count,U flags){
    if(!p || n!=7 || (flags&0x1ffffffe))return -1;
    U seq[]={0xc0012d00,count,2,0xc0021000,0};
    memcpy(p,seq,sizeof seq);return 0;
}
static int dispatch_direct(U *p,U n,U x,U y,U z,U flags){
    if(!p || n!=9 || ((x|y|z)>>31))return -1;
    U seq[9]={0xc0031502|(flags&1),x,y,z,1|(flags&24),0xc0021000};
    memcpy(p,seq,sizeof seq);return 0;
}
static int dispatch_indirect(U *p,U n,U offset,U flags){
    if(!p || n!=7)return -1;
    U seq[7]={0xc0011602|(flags&1),offset,1|(flags&24),0xc0021000};
    memcpy(p,seq,sizeof seq);return 0;
}
static int dispatch_mec(U *p,U n,u64 addr,U flags){
    if(!p || n!=8 || !addr || (addr&3))return -1;
    U seq[8]={0xc0021602|(flags&1),addr,addr>>32,1|(flags&24),0xc0021000};
    memcpy(p,seq,sizeof seq);return 0;
}
static int compute_wait(U *p,U n,u64 addr,U mask,U cmp,U ref){
    if(!p || n!=14)return -1;
    U mem=addr>65535;
    U seq[14]={0xc0021000,0,0,0,0xc0053c00,(mem<<4)|(cmp&7),
        addr&(mem?0xfffffffcu:65535u),addr>>32,ref,mask,10,0xc0011000};
    memcpy(p,seq,sizeof seq);return 0;
}
static void flush_garlic(void){__atomic_thread_fence(__ATOMIC_SEQ_CST);}
static int submits_allowed(void){return 1;}
static int marker(U *p,U n,const char *name,U tag,const U *color){
    if(!p || !name || n<6 || n>0x4001)return -1;
    size_t len=strnlen(name,4*(n-2)),k=len+(color?4:0);
    if(2+(k+8)/4+2*((k+12)/8)!=n)return -1;
    p[0]=0xc0001000|((n-2)<<16);p[1]=tag;
    byte *data=(byte*)(p+2);
    memset(data,0,4*(n-2));
    memcpy(data,name,len);
    if(color)memcpy(data+len+9,color,4);
    return 0;
}
static int push_marker(U *p,U n,const char *name){return marker(p,n,name,0x68750001,NULL);}
static int set_marker(U *p,U n,const char *name){return marker(p,n,name,0x68750003,NULL);}
static int push_color(U *p,U n,const char *name,U color){return marker(p,n,name,0x6875000e,&color);}
static int pop_marker(U *p,U n){
    if(!p || n!=6)return -1;
    U seq[6]={0xc0041000,0x68750002};
    memcpy(p,seq,sizeof seq);return 0;
}
static int draw_index(U *p,U n,U count,u64 addr,U flags,U type){
    if(!p || n!=10 || !addr || (addr&1) || (flags&0x1ffffffe))return -1;
    U seq[10]={0xc0042700,count,addr,addr>>32,count,0,0xc0021000};
    memcpy(p,seq,sizeof seq);return 0;
}
// Track shader register writes within a submission. Addresses are guest values.
#include "compute.h"
#include "surface.h"
#include "reduction.h"
#include "exposure.h"
#include "post.h"
typedef struct {U sh[0x400],ctx[0x400];U dispatches,draws,execute,fills,depth_done,identity_target;
    U exposure,resolved,cleared,prepare_flip,output;u64 written;} Pm4State;
static int pm4_sync(const U *p,U len,U op){
    if(len!=(op==0x48?5:op==0x47?6:7))return 0;
    u64 addr=p[2]|((u64)(p[3]&65535)<<32);
    if(op==0x3c){
        if(p[1]!=0x13 || (!gpu_span(addr,4,0) &&
           !(addr>=(u64)labels && addr<=(u64)labels+sizeof labels-4 && !(addr&3))))return 0;
        return (*(const U*)addr&p[5])==(p[4]&p[5]);
    }
    U mode=p[3]>>29;
    if(!gpu_span(addr,4,0))return 0;
    if(op==0x48 && mode==2){memcpy((void*)addr,p+4,4);return 1;}
    if(op==0x47 && mode==1){memcpy((void*)addr,p+4,4);return 1;}
    if(op==0x47 && mode==2 && gpu_span(addr,8,0)){memcpy((void*)addr,p+4,8);return 1;}
    if(op==0x47 && mode==4 && gpu_span(addr,8,0)){
        extern uint64_t runtime_process_time_counter(void);
        u64 timestamp=runtime_process_time_counter();memcpy((void*)addr,&timestamp,8);return 1;
    }
    return 0;
}
static int decode_packet(Pm4State *s,const U *p,U len){
    U op=(p[0]>>8)&255;
    switch(op){
    case 0x10:
        if(p[1]==0x68750777)s->prepare_flip=1;
        break;
    case 0x3c:case 0x47:case 0x48:
        if(s->execute && !pm4_sync(p,len,op)){
            fprintf(stderr,"WOOC pending sync %x %x %x %x\n",op,p[1],p[2],p[3]);
            s->execute=0;
        }
        break;
    case 0x69:case 0x76:{
        U first=p[1]&65535;
        if(len<3 || first>=0x400 || len-2>0x400-first)return 0;
        memcpy((op==0x76?s->sh:s->ctx)+first,p+2,(len-2)*4);break;
    }
    case 0x15:
        if(len!=5)return 0;
        if(!s->dispatches)fprintf(stderr,"WOOC PM4 dispatch %ux%ux%u local %ux%ux%u CS %08x:%08x\n",
            p[1],p[2],p[3],s->sh[0x207],s->sh[0x208],s->sh[0x209],s->sh[0x20d],s->sh[0x20c]);
        if(s->execute){
            U count=run_fill(s->sh,p);
            if(count){s->fills++;s->written+=4ULL*count;}
            else s->execute=0;
        }
        s->dispatches++;break;
    case 0x16:
        if(len!=3 && len!=4)return 0;
        s->execute=0;s->dispatches++;break;
    case 0x2d:case 0x27:case 0x24:case 0x25:case 0x35:
        if(s->execute){
            int full=fullscreen_packet(s->sh,p,len);
            if(full && !s->draws && s->fills==4 && clear_depth(s->ctx))s->depth_done=1;
            else if(full && s->draws==1 && s->depth_done && init_samples(s->ctx,s->sh))
                s->identity_target=s->ctx[0x318];
            else if(op==0x27 && s->draws>=2 &&
                    reduce_quad(s->ctx,s->sh,p,len,s->draws-2,s->identity_target)){
                // The next level samples this logical surface directly.
            }else if(op==0x27 && s->draws==10 && adapt_exposure(s->ctx,s->sh,p,len)){
                s->exposure=s->ctx[0x318];
            }else if(op==0x2d && s->draws==11 && resolve_hdr(s->ctx,s->sh,s->identity_target,s->exposure)){
                s->resolved=s->ctx[0x318];
            }else if(full && s->draws==12 && expand_clear(s->ctx)){
                s->cleared=s->ctx[0x318];
            }else if(op==0x2d && s->draws==13 && split_channels(s->ctx,s->sh,s->cleared)){
                // Both outputs are now materialized in guest memory.
            }else if(op==0x27 && s->draws>=14 && s->draws<28 &&
                     bloom_zero(s->ctx,s->sh,p,len,s->draws+1,s->resolved)){
                s->output=s->ctx[0x318];
            }else{
                fprintf(stderr,"WOOC pending draw %u op %x VS %x PS %x mask %x depth %x target %x scissor %x\n",
                    s->draws+1,op,s->sh[0x48],s->sh[8],s->ctx[0x8e],s->ctx[0x200],s->ctx[0x318],s->ctx[0xd]);
                s->execute=0;
            }
        }
        s->draws++;break;
    }
    return 1;
}
// Run on the small startup ZIP, inside the same miniBox as the full game.
static int test_packets(void){
    if(!test_fill() || !test_depth() || !test_reduce() || !test_pixel())return 0;
    Pm4State s={0};
    U p[40]={0},v[]={0x123,0,0,0,8,4,1};
    if(update_vs(p,29,v,0) || p[9]!=0xc01e0207 || p[12]!=0xc01e01b1
        || p[15]!=0xc01e01c3 || p[17]!=0xc00a1000 || update_vs(p,28,v,0)!=-1)return 0;
    if(embedded_vs(p,29,0,0) || ((u64)p[2]<<8)!=(u64)shader_code
        || embedded_ps(p,40,0,0) || ((u64)p[2]<<8)!=(u64)ps0_code
        || embedded_ps(p,40,1,0) || ((u64)p[2]<<8)!=(u64)ps1_code
        || update_ps(p,40,NULL) || p[5]!=0xc01e0203)return 0;
    if(push_marker(p,6,"abc") || p[0]!=0xc0041000 || p[1]!=0x68750001
        || strcmp((char*)(p+2),"abc") || pop_marker(p,6) || p[1]!=0x68750002)return 0;
    if(cs_set(p,25,v,0) || !decode_packet(&s,p,4) || !decode_packet(&s,p+8,5)
        || s.sh[0x20c]!=0x123 || s.sh[0x208]!=4)return 0;
    if(dispatch_direct(p,8,1,2,3,0)!=-1 || dispatch_direct(p,9,1,2,3,25)
        || p[0]!=0xc0031503 || p[4]!=25 || p[5]!=0xc0021000
        || decode_packet(&s,p,4) || !decode_packet(&s,p,5))return 0;
    if(dispatch_indirect(p,7,12,0) || !decode_packet(&s,p,3)
        || dispatch_mec(p,8,0x100000008ULL,0) || p[2]!=1 || !decode_packet(&s,p,4))return 0;
    if(draw_index(p,10,64,3,0,0)!=-1 || draw_index(p,10,64,4,0,0)
        || p[4]!=64 || !decode_packet(&s,p,6))return 0;
    if(compute_wait(p,14,0x100000007ULL,255,3,1) || p[5]!=19 || p[6]!=4 || p[7]!=1)return 0;
    U overflow[]={0xc0027600,0x3ff,1,2};
    return !decode_packet(&s,overflow,4) && s.dispatches==3 && s.draws==1;
}
static int process_batch(U count,const U *const *buffers,const U *sizes,U h,U index,u64 arg){
    if(!count || count>64 || !buffers || !sizes)stop("invalid PM4 submission");
    Pm4State s={.execute=1};
    for(U i=0;i<count;i++){
        const U *p=buffers[i];U words=sizes[i]/4,packets=0;
        s.draws=s.dispatches=0;
        if(!p || (sizes[i]&3) || words>(1u<<22))stop("invalid PM4 length");
        for(U j=0;j<words;){
            U head=p[j],type=head>>30,len=type==2?1:2+((head>>16)&0x3fff);
            if(type==1 || len>words-j)stop("invalid PM4 packet");
            if(type==3 && !decode_packet(&s,p+j,len))stop("invalid PM4 payload");
            packets++;j+=len;
        }
        fprintf(stderr,"WOOC PM4 %u words %u packets %u draws %u dispatches\n",words,packets,s.draws,s.dispatches);
    }
    fprintf(stderr,"WOOC CPU fills %u bytes %lu\n",s.fills,s.written);
    if(s.execute && count==1 && s.draws==28 && s.fills==6 && s.prepare_flip && h==1 && index<16){
        u64 addr=(u64)display.buffers[index];
        const U *attr=display.attributes[index];
        fprintf(stderr,"WOOC flip request %u output %x registered %lx fmt %x\n",index,s.output,addr,attr[0]);
        if(addr!=((u64)s.output<<8) || attr[3]!=1920 || attr[4]!=1080 ||
           !uniform_zero(addr,1920*1080*4))stop("unsupported scanout surface");
        U color=0xff000000|(*(const U*)addr&0xffffff);
        for(U y=0;y<540;y++)for(U x=0;x<960;x++)pixels[y][x]=color;
        flip_index=index;flip_arg=arg;flip_count++;
        __atomic_add_fetch(&epoch,1,__ATOMIC_RELAXED);
        for(int i=0;i<32;i++)if(queues[i].used)for(int j=0;j<32;j++){
            Event *ev=queues[i].slots+j;
            if(ev->filter==-13){ev->data=ev->id?flip_count:arg;queues[i].pending|=1u<<j;}
        }
        fprintf(stderr,"WOOC VideoOut flip %lu index %u color %08x\n",flip_count,index,color);
        yield_frame();return 0;
    }
    stop(s.fills?"GPU batch incomplete / software rasterizer needed":"Unsupported GPU program");
}
static int inspect_batch(U count,const U *const *buffers,const U *sizes){
    return process_batch(count,buffers,sizes,0,0,0);
}
static int submit_flip(U count,const U *const *buffers,const U *sizes,const U *const *ccb,
                       const U *csizes,U h,U index,U mode,u64 arg){
    if(ccb && csizes && count<=64)
        for(U i=0;i<count;i++)if(csizes[i])stop("constant command buffer");
    return process_batch(count,buffers,sizes,h,index,arg);
}
static int work_flip(U work,U count,const U *const *buffers,const U *sizes,const U *const *ccb,
                     const U *csizes,U h,U index,U mode,u64 arg){
    return submit_flip(count,buffers,sizes,ccb,csizes,h,index,mode,arg);
}
static int submit_done(void){return 0;}
static int inspect_ring(U id,U end){
    if(!id || id>64)return 0x80d17001;
    struct compute_ring *r=&rings[id-1];
    if(!r->base || !r->read || end>r->length)return 0x80d17001;
    U start=*r->read;
    if(start>=r->length)return 0x80d17001;
    if(start==end)return 0;
    const U *parts[]={r->base+start,r->base};
    U sizes[]={4*((end<start?r->length:end)-start),4*end};
    return inspect_batch(1+(end && end<start),parts,sizes);
}
static int inspect_work(U work,U count,const U *const *buffers,const U *sizes){
    return inspect_batch(count,buffers,sizes);
}
static uintptr_t command_service(const char *key){
    static const RuntimeExport api[]={
        {"sceVideoOutColorSettingsSetGamma_",gamma_set},{"sceVideoOutAdjustColor_",adjust_color},
        {"sceVideoOutIsFlipPending",pending},{"sceVideoOutGetFlipStatus",flip_status},
        {"sceGnmInsertWaitFlipDone",flip_wait},{"sceGnmSetVgtControl",vgt},{"sceGnmResetVgtControl",reset_vgt},
        {"sceGnmSetVsShader",vs_set},{"sceGnmSetPsShader350",ps_set},{"sceGnmSetCsShaderWithModifier",cs_set},
        {"sceGnmSetEmbeddedVsShader",embedded_vs},{"sceGnmSetEmbeddedPsShader",embedded_ps},
        {"sceGnmUpdatePsShader350",update_ps},
        {"sceGnmUpdateVsShader",update_vs},{"sceGnmSetCsShader",legacy_cs},
        {"sceGnmSetPsShader",legacy_ps},{"sceGnmUpdatePsShader",legacy_update},
        {"sceGnmDrawIndexOffset",draw_offset},
        {"sceGnmDrawIndexAuto",draw_auto},{"sceGnmSubmitCommandBuffers",inspect_batch},
        {"sceGnmDispatchDirect",dispatch_direct},{"sceGnmDispatchIndirect",dispatch_indirect},
        {"sceGnmDrawIndex",draw_index},{"sceGnmDingDong",inspect_ring},
        {"sceGnmDingDongForWorkload",inspect_ring},{"sceGnmComputeWaitOnAddress",compute_wait},
        {"sceGnmDispatchIndirectOnMec",dispatch_mec},{"sceGnmFlushGarlic",flush_garlic},
        {"sceGnmAreSubmitsAllowed",submits_allowed},
        {"sceGnmInsertPushMarker",push_marker},{"sceGnmInsertPopMarker",pop_marker},
        {"sceGnmInsertPushColorMarker",push_color},{"sceGnmInsertSetMarker",set_marker},
        {"sceGnmSubmitAndFlipCommandBuffers",submit_flip},{"sceGnmSubmitDone",submit_done},
        {"sceGnmSubmitAndFlipCommandBuffersForWorkload",work_flip},
        {"sceGnmSubmitCommandBuffersForWorkload",inspect_work}
    };
    return RUNTIME_LOOKUP(api,key);
}
