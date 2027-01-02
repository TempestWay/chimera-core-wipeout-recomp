// Base PS4 DB registers (shadPS4 regs_depth.h). A uniform clear is
// invariant under tile permutations. Only accept the full startup slice.
static U depth_words(const U *c){
    if(c[0]!=1 || c[2] || c[0x200]!=0x76 || c[0x8e] ||
       c[0x10]!=0xa010200b || c[0x11]!=0x20102000 ||
       c[0x12]!=c[0x14] || c[0x13] || c[0x15] || c[0xc] || c[0xd]!=0x04380780)
        return 0;
    U pitch=8*((c[0x16]&2047)+1),height=8*(((c[0x16]>>11)&2047)+1);
    U samples=1u<<((c[0x10]>>2)&3);
    if(pitch!=1920 || height!=1152 || samples!=4 ||
       c[0x17]+1!=pitch*height/64)return 0;
    U words=pitch*height*samples;
    u64 base=(u64)c[0x14]<<8;
    if(!base || base+4ULL*words!=((u64)c[5]<<8))return 0;
    return words;
}
static int fullscreen_packet(const U *sh,const U *p,U len){
    return len==3 && p[0]==0xc0012d00 && p[1]==3 && p[2]==2 &&
           !sh[0x49] && ((u64)sh[0x48]<<8)==(u64)shader_code;
}
static int clear_depth(const U *c){
    U n=depth_words(c);
    u64 addr=(u64)c[0x14]<<8;
    if(!n || !gpu_span(addr,n*4ULL,1))return 0;
    U *z=(U*)addr;
    for(U i=0;i<n;i++)z[i]=c[0xb];
    fprintf(stderr,"WOOC CPU depth %u samples value %08x first %08x last %08x\n",
            n,c[0xb],z[0],z[n-1]);
    return 1;
}
// Software rendering uses separate samples. Keep the logical FMASK
// identity mapping only for the untouched target with cleared CMASK.
static int init_samples(const U *c,const U *sh){
    if(c[0] || c[0x202]!=0xcc0050 || c[0x8e]!=15 || sh[8] || sh[9] ||
       c[0x319]!=0xef000ef || c[0x31a]!=0x7f7f || c[0x31d]!=0x131ce ||
       c[0x320]!=0x9f || c[0x322]!=0x7f7f)return 0;
    u64 addr=(u64)c[0x31f]<<8;
    if(!gpu_span(addr,20480,1))return 0;
    const U *mask=(const U*)addr;
    for(U i=0;i<5120;i++)if(mask[i])return 0;
    fprintf(stderr,"WOOC FMASK cleared target, software samples use identity mapping\n");
    return 1;
}
static int test_depth(void){
    U c[0x400]={[0]=1,[5]=0x31c00,[0xd]=0x04380780,[0x10]=0xa010200b,
        [0x11]=0x20102000,[0x12]=0x10000,[0x14]=0x10000,[0x16]=0x478ef,
        [0x17]=0x86ff,[0x200]=0x76};
    if(depth_words(c)!=8847360)return 0;
    c[5]--;if(depth_words(c))return 0;
    c[5]++;c[0x17]--;if(depth_words(c))return 0;
    c[0x17]++;c[0x8e]=15;return !depth_words(c);
}
