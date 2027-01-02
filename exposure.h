#include <math.h>
// Single-lane GCN evaluation for the bounded three-pixel adaptation pass.
// Texture operations are resolved from the validated startup descriptors.
typedef struct {float v[32],s[128];int cond[128];} PixelLane;
static float gpu_float(U u){float f;memcpy(&f,&u,4);return f;}
static float operand(const PixelLane *a,U id){
    if(id<128)return a->s[id];
    if(id<=192)return (float)(id-128);
    if(id>=256 && id<288)return a->v[id-256];
    if(id>=240 && id<=247){
        const float k[]={.5f,-.5f,1,-1,2,-2,4,-4};
        return k[id-240];
    }
    return NAN;
}
static int pixel_op(PixelLane *a,const U *p,U left){
    U t=p[0],dst=(t>>17)&255,op=t>>25,src=t&511;
    if(t>>26==52){
        if(left<2)return 0;
        U w=p[1],d=t&255,code=(t>>17)&511,z=(w>>18)&511;
        float x=operand(a,w&511),y=operand(a,(w>>9)&511);
        if(t&256)x=fabsf(x);
        if(w&(1u<<29))x=-x;
        if(w&(1u<<30))y=-y;
        if(code==4 && d<128){a->cond[d]=x>y;return 2;}
        if(d>=32)return 0;
        switch(code){
        case 256:if(z>=128)return 0;a->v[d]=a->cond[z]?y:x;break;
        case 272:a->v[d]=fmaxf(x,y);break;
        case 287:a->v[d]+=x*y;break;
        case 321:a->v[d]=x*y+((w>>31)?-operand(a,z):operand(a,z));break;
        default:return 0;
        }
        return 2;
    }
    if(op>63 || (src==255 && left<2))return 0;
    U arg=(t>>9)&255;
    float x=src==255?gpu_float(p[1]):operand(a,src);
    if(op!=63 && arg>=32)return 0;
    if(op==62 && dst==1){a->cond[106]=x<a->v[arg];return 1;}
    if(dst>=32)return 0;
    float y=op==63?0:a->v[arg],r;
    switch(op){
    case 0:r=a->cond[106]?y:x;break;
    case 3:r=x+y;break;
    case 4:r=x-y;break;
    case 8:r=x*y;break;
    case 15:r=fminf(x,y);break;
    case 16:r=fmaxf(x,y);break;
    case 31:r=a->v[dst]+x*y;break;
    case 63:
        switch(arg){
        case 1:r=x;break;
        case 32:r=x-floorf(x);break;
        case 42:r=1.f/x;break;
        case 53:r=sinf(x*6.28318530718f);break;
        case 54:r=cosf(x*6.28318530718f);break;
        default:return 0;
        }break;
    default:return 0;
    }
    a->v[dst]=r;return 1+(src==255);
}
static int exposure_lane(const U *code,U x,const float *params,float avg,float prev,float *out){
    PixelLane a={0};
    memcpy(a.s,params,16*sizeof(float));
    a.s[30]=params[16];a.s[31]=params[17];
    a.s[106]=gpu_float(code[4]);a.s[32]=gpu_float(code[6]);a.s[33]=gpu_float(code[8]);
    a.v[2]=x+.5f;
    for(U pc=11;pc<166;){
        // Two outstanding image reads complete at their matching WAITCNTs.
        switch(pc){
        case 13:case 34:pc+=2;continue;
        case 17:case 20:case 21:case 22:case 24:pc++;continue;
        case 52:a.v[3]=avg;pc++;continue;
        case 56:a.v[1]=prev;pc++;continue;
        }
        int n=pixel_op(&a,code+pc,166-pc);
        if(!n){fprintf(stderr,"WOOC unsupported ALU word %u\n",pc);return 0;}
        pc+=n;
    }
    for(U k=0;k<4;k++){
        U reg=(code[168]>>(8*k))&255;
        if(reg>=32 || !isfinite(a.v[reg]))return 0;
        out[k]=a.v[reg];
    }
    return 1;
}
static int adapt_exposure(const U *c,const U *sh,const U *p,U len){
    if(!quad_inputs(sh,p,len) || sh[9] || luma[7].width!=2 || sh[12]!=luma[7].base ||
       c[0xd]!=0x10003 || c[0xc] || c[0x31c]!=0x40738 || c[0x31d]!=0x1ce ||
       (c[0x200]&~0x70u) || c[0x202]!=0xcc0010 || c[0x8e]!=15 || (c[0x1e0]&(1u<<30)))return 0;
    u64 code=(u64)sh[8]<<8,desc=sh[24]|((u64)sh[25]<<32),dest=(u64)c[0x318]<<8;
    if(!shader_match(code,680,"64835ecdd65fc9359d2c899912ac74251a6c0ca701e634b35b10f17c882e7be7") ||
       !gpu_span(desc,48,0) || !gpu_span(dest,64,1))return 0;
    const U *t=(const U*)desc;
    u64 history=(u64)t[0]<<8,cb=buffer_base(t+8);
    if(t[1]!=0x1ce00000 || t[2]!=0x70000002 || t[3]!=0x94e00fac ||
       !gpu_span(history,32,0) || t[10]<5 || !gpu_span(cb,72,0))return 0;
    float avg=0,params[18],prev,rgba[3][4];
    memcpy(params,(void*)cb,sizeof params);memcpy(&prev,(void*)(history+16),4);
    for(int k=0;k<4;k++)avg+=.25f*luma[7].red[k];
    for(U i=0;i<3;i++)
        if(!exposure_lane((const U*)code,i,params,avg,prev,rgba[i]))return 0;
    // 128-bit thin microtile, Morton indices (0,0), (1,0), (2,0).
    if(!gpu_span(dest,80,1))return 0;
    for(U i=0;i<3;i++){
        memcpy((void*)(dest+16*i*i),rgba[i],16);
        fprintf(stderr,"WOOC CPU exposure %u %.8g %.8g %.8g %.8g\n",i,
                rgba[i][0],rgba[i][1],rgba[i][2],rgba[i][3]);
    }
    return 1;
}
static int test_pixel(void){
    PixelLane a={0};a.v[1]=3;a.v[2]=-4;
    U mul=(8u<<25)|(3u<<17)|(1u<<9)|258u;
    U mad[]={0xd0000000u|(321u<<17)|4u,257u|(258u<<9)|(244u<<18)};
    U literal=(3u<<25)|(1u<<9)|255;
    return pixel_op(&a,&mul,1)==1 && a.v[3]==-12 &&
        pixel_op(&a,mad,2)==2 && a.v[4]==-10 && !pixel_op(&a,&literal,1) && !pixel_op(&a,mad,1);
}
