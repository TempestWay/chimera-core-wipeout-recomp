// CPU implementation of the 64-lane R32 pattern-fill kernel.
// Match the complete instruction stream before specializing a dispatch.
static int gpu_span(u64 a,u64 bytes,int direct){
    if(!bytes || (a&3))return 0;
    for(int i=0;i<512;i++){
        struct region *r=regions+i;
        if((!direct || r->direct) && a>=r->start && fits(a-r->start,bytes,r->size))return 1;
    }
    return 0;
}
static u64 buffer_base(const U *v){return v[0]|((u64)(v[1]&4095)<<32);}
static int fill_words(U *dst,U capacity,const U *src,U patterns,U mask,U count,U groups){
    if(!count || !patterns || mask>=patterns || count>capacity || count>64ULL*groups)return 0;
    if(mask==0){
        U value=src[0];
        if(!value)memset(dst,0,(size_t)count*4);
        else for(U i=0;i<count;i++)dst[i]=value;
    }else for(U i=0;i<count;i++)dst[i]=src[i&mask];
    return 1;
}
static U run_fill(const U *sh,const U *packet){
    if(sh[0x207]!=64 || sh[0x208]!=1 || sh[0x209]!=1 ||
       packet[2]!=1 || packet[3]!=1 || packet[4]!=1 || (packet[0]&1))return 0;
    u64 code=((u64)sh[0x20c]<<8)|((u64)sh[0x20d]<<40);
    if(!gpu_span(code,76,0))return 0;
    struct sha256 hash;byte digest[32];char hex[65];
    sha256_init(&hash);sha256_update(&hash,(const void*)code,76);sha256_sum(&hash,digest);
    for(int i=0;i<32;i++)sprintf(hex+i*2,"%02x",digest[i]);
    if(strcmp(hex,"6cc3e3a1aa41cf949ea488ef3ccec6e3e7b98ee92ab575f70ff87b9839e0c239"))return 0;
    const U *src=sh+0x240,*dst=src+4,*args=src+8;
    if((src[1]>>16)!=4 || (dst[1]>>16)!=4 || (args[1]>>16)!=16 ||
       src[3]!=0x20024004 || dst[3]!=0x18024004 || args[3]!=0x20077fac || !args[2])return 0;
    u64 a=buffer_base(args),s=buffer_base(src),d=buffer_base(dst);
    if(!gpu_span(a,8,0) || !gpu_span(s,4ULL*src[2],0))return 0;
    U count=((const U*)a)[0],mask=((const U*)a)[1];
    u64 size=4ULL*count;
    if(!gpu_span(d,size,1) || (d<s+4ULL*src[2] && s<d+size) || (d<a+8 && a<d+size))return 0;
    if(!fill_words((U*)d,dst[2],(const U*)s,src[2],mask,count,packet[1]))return 0;
    fprintf(stderr,"WOOC CPU fill %u words, first %08x last %08x\n",count,((U*)d)[0],((U*)d)[count-1]);
    return count;
}
static int test_fill(void){
    U src[]={37,9},dst[67]={0};
    dst[66]=47;
    if(fill_words(dst+1,65,src,2,1,65,1) || fill_words(dst+1,64,src,2,1,65,2)
       || fill_words(dst+1,65,src,2,2,65,2) || dst[1])return 0;
    if(!fill_words(dst+1,65,src,2,1,65,2))return 0;
    for(U i=0;i<65;i++)if(dst[i+1]!=src[i&1])return 0;
    if(!fill_words(dst+1,65,src,1,0,65,2) || dst[2]!=37)return 0;
    src[0]=0;
    return fill_words(dst+1,65,src,1,0,65,2) && !dst[1] && !dst[65] && !dst[0] && dst[66]==47;
}
