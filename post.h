// Uniform-surface paths for the initial HDR frame. Stop on spatial input:
// the tile layout and per-pixel sampling must then be evaluated explicitly.
static int uniform_zero(u64 addr,u64 bytes){
    if(!bytes || (bytes&3) || !gpu_span(addr,bytes,1))return 0;
    const U *p=(const U*)addr;
    for(u64 i=0;i<bytes/4;i++)if(p[i])return 0;
    return 1;
}
static int post_shader(const U *sh,U words,const char *hash){
    return !sh[9] && shader_match((u64)sh[8]<<8,words*4,hash);
}
static int resolve_hdr(const U *c,const U *sh,U source,U exposure){
    if(c[0xd]!=0x4380780 || c[0x31c]!=0x40730 || c[0x31a]!=0x7f7f ||
       sh[12]!=source || !source || sh[13]!=0x1cc00000 || sh[14]!=0x710dc77f ||
       !post_shader(sh,125,"2cae805628f5b1f208aad43fc556abc5304d5f0a3390f933db9330ff2263c8dc") ||
       !shader_match((u64)sh[72]<<8,64,"c93116f5d12d2cfd1e125fc73363b05075b7de460df4f1ac21aab570c7732105"))return 0;
    u64 table=sh[24]|((u64)sh[25]<<32),out=(u64)c[0x318]<<8;
    if(!gpu_span(table,48,0) || !gpu_span(buffer_base(sh+20),8,0))return 0;
    const U *desc=(const U*)table,*samples=(const U*)buffer_base(sh+20);
    u64 cb=buffer_base(desc+8);
    if(!exposure || cb!=((u64)exposure<<8) || samples[0]!=4 || samples[1]!=8 ||
       !gpu_span(cb,32,0) || !gpu_span(out,1920*1088*8,1))return 0;
    float k[8];memcpy(k,(void*)cb,sizeof k);
    // With equal samples the weighted resolve collapses to a single sample.
    float value=fmaxf(k[5],fminf(k[6],0.f*k[7]));
    if(value!=0 || !uniform_zero((u64)source<<8,1920*1088*4*8))return 0;
    memset((void*)out,0,1920*1088*8);
    fprintf(stderr,"WOOC CPU HDR resolve 4x RGBA16F\n");
    return 1;
}
static int expand_clear(const U *c){
    if(c[0x202]!=0xcc0020 || c[0x31c]!=0x42714 || c[0x31a]!=0x7f7f ||
       c[0x320]!=0x9f || !uniform_zero((u64)c[0x31f]<<8,20480))return 0;
    u64 addr=(u64)c[0x318]<<8;
    if(!gpu_span(addr,1920*1088*4,1))return 0;
    U *dst=(U*)addr;
    for(U j=0;j<1920*1088;j++)dst[j]=c[0x323];
    fprintf(stderr,"WOOC CPU RG16F fast clear %08x\n",dst[0]);
    return 1;
}
static int split_channels(const U *c,const U *sh,U src){
    if(!src || sh[12]!=src || sh[13]!=0x1c500000 || c[0x8e]!=255 ||
       c[0xd]!=0x21c03c0 || c[0x31c]!=0x42708 || c[0x32b]!=0xa004 ||
       c[0x31a]!=0x27ff || c[0x329]!=0x27ff ||
       !post_shader(sh,20,"2bfd9ddbb313ac98974587606fc99132da6608c2c47623896672ceb6c0d5d803") ||
       !shader_match((u64)sh[72]<<8,80,"97c24302653544e601a77cb367e9dffc5e10c7b7603de4013a83a8310e8d1511"))return 0;
    u64 red=(u64)c[0x318]<<8,green=(u64)c[0x327]<<8;
    U pixels=0x2800*64;
    if(!gpu_span(red,2*pixels,1) || !gpu_span(green,pixels,1))return 0;
    U pair=*(const U*)((u64)src<<8);
    if(pair>>16!=0x3c00)return 0;
    for(U i=0;i<pixels;i++)((uint16_t*)red)[i]=(uint16_t)pair;
    memset((void*)green,255,pixels);
    fprintf(stderr,"WOOC CPU split RG into R16F and R8\n");return 1;
}
static int bloom_zero(const U *c,const U *sh,const U *p,U len,U draw,U resolved){
    // Multiplication, normalized Gaussian taps and additive recombination
    // preserve transparent black. Check both the source and blend destination.
    if(!quad_inputs(sh,p,len) || c[0x31c]!=0x8824 || c[0x202]!=0xcc0010 ||
       c[0x8e]!=15 || (c[0x200]&~0x70u) || c[0x31a]>0x7f7f || sh[20]!=0x92)return 0;
    U size=4*64*(c[0x31a]+1);
    u64 dst=(u64)c[0x318]<<8,src=(u64)sh[12]<<8;
    if(!uniform_zero(dst,size))return 0;
    if(draw<=16){
        if(sh[12]!=resolved || !resolved || !uniform_zero(src,1920*1088*8))return 0;
    }else{
        U stride=((sh[16]>>13)&0x3fff)+1,h=((sh[14]>>14)&0x3fff)+1;
        if(sh[13]!=0x900000 || stride>1920 || h>1080 || !uniform_zero(src,4ULL*stride*h))return 0;
    }
    int valid=0;
    if(draw==15 || draw>=25){
        valid=post_shader(sh,23,"e7e69cd3ae09b0ef62a546c4fb798d05f6395c538bbefed8a02be8adf0596004");
    }else if(draw==16){
        u64 t=sh[24]|((u64)sh[25]<<32);
        valid=gpu_span(t,64,0) && *(const U*)t==resolved &&
            post_shader(sh,42,"ace52fe8bb1cd0d393ba111783b445c21a127f7f865c9bb7b5272b00c39ffa1d");
    }else if(draw==17){
        valid=post_shader(sh,73,"7915677510d22c8c689d2d1f1530fca83bd4149d5dd6bdb530eddf708200025c");
    }else if(draw%2==0){
        valid=post_shader(sh,73,"2a626e96297cd5682e1cb01bca96b38e6e863eaf2d6146737a863f1ac96b0535");
    }else valid=post_shader(sh,112,"a822781d2be2ea8766c66b5828a4db55ba5e285b4b53a3dcab33fc03e3951a91");
    if(!valid)return 0;
    U blend=draw==15?0x61000504:draw>=25?0x61010101:0x21000504;
    if(c[0x1e0]!=blend)return 0;
    fprintf(stderr,"WOOC CPU uniform blend %u %ux%u\n",draw,c[0xd]&65535,c[0xd]>>16);
    return 1;
}
