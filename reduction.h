// Linear, guest-resident R16F surfaces for the startup luminance chain.
// Fullscreen quad sampling only. No CPU readback of tiled color surfaces yet.
static struct {
    U base,width;
    float red[256*256];
} luma[8];

static int shader_match(u64 a,U bytes,const char *expected){
    if(!gpu_span(a,bytes,0))return 0;
    struct sha256 hash;byte digest[32];char hex[65];
    sha256_init(&hash);sha256_update(&hash,(const void*)a,bytes);sha256_sum(&hash,digest);
    for(int i=0;i<32;i++)sprintf(hex+2*i,"%02x",digest[i]);
    return !strcmp(expected,hex);
}
static int quad_inputs(const U *sh,const U *p,U len){
    static const uint16_t indices[]={0,1,2,0,2,3};
    static const float vertices[]={-1,1,0,0, 1,1,1,0, 1,-1,1,1, -1,-1,0,1};
    if(len!=6 || p[0]!=0xc0042700 || p[1]!=6 || p[4]!=6 || p[5])return 0;
    u64 ib=p[2]|((u64)p[3]<<32),table=sh[78]|((u64)sh[79]<<32);
    if(!gpu_span(ib,sizeof indices,0) || memcmp((void*)ib,indices,sizeof indices) ||
       !gpu_span(table,32,0))return 0;
    const U *v=(const U*)table;
    u64 pos=buffer_base(v);
    if(v[1]>>16!=16 || v[5]>>16!=16 || v[2]!=4 || v[6]!=4 ||
       v[3]!=0x2005f22c || v[7]!=v[3] || buffer_base(v+4)!=pos+8 ||
       !gpu_span(pos,sizeof vertices,0) || memcmp((void*)pos,vertices,sizeof vertices))return 0;
    return !sh[73] && shader_match((u64)sh[72]<<8,40,
        "45508bc971d704c6e202ac5ce6212a9756eece68963a2bd6a7db31e0e547c3f3") &&
        shader_match(sh[76]|((u64)sh[77]<<32),40,
        "b3e4e76a783f2d472a44a097f1ccf6551eecb8d38e64a6bbf69e6183d30e6429");
}
// Positive finite luminance, packed by V_CVT_PKRTZ_F16_F32.
static float round_luma(float x){
    if(!(x>0))return 0;
    if(x>=65504.f)return 65504.f;
    if(x<0x1p-14f)return (U)(x*0x1p24f)*0x1p-24f;
    U bits;memcpy(&bits,&x,4);bits&=~8191u;memcpy(&x,&bits,4);return x;
}
static float rgb_luma(float r,float g,float b){
    return round_luma(0.299f*r+0.587f*g+0.114f*b);
}
static void downsample(const float *src,float *dst,U n){
    // Normalized UVs at pixel centers of an exact 2:1 reduction.
    for(U y=0;y<n;y++)for(U x=0;x<n;x++){
        const float *a=src+y*4*n+2*x,*b=a+2*n;
        dst[y*n+x]=round_luma(((a[0]+a[1])+(b[0]+b[1]))*0.25f);
    }
}
static int reduce_quad(const U *c,const U *sh,const U *p,U len,U level,U initial){
    if(level>=8 || !initial || !quad_inputs(sh,p,len))return 0;
    U n=256>>level,base=c[0x318];
    if(!base || c[0xc] || c[0xd]!=(n|(n<<16)) || (c[0x200]&~0x70u) || c[0x202]!=0xcc0010 ||
       c[0x8e]!=15 || c[0x31c]!=0x42708 || sh[9] || !gpu_span((u64)base<<8,n*n*2,1))return 0;
    float *out=luma[level].red;
    if(!level){
        if(sh[12]!=initial || sh[13]!=0x1cc00000 || sh[14]!=0x710dc77f || sh[15]!=0xe4e20fac ||
           !shader_match((u64)sh[8]<<8,208,"393b738742b770241a4d4aad6dc349491a421cbc21d684b44d59ffca07a1466a"))return 0;
        // This pass reads four RGB samples per output pixel. Uniform input
        // is invariant under the PS4 tile permutation and sample selection.
        u64 addr=(u64)initial<<8;
        U pixels=1920*1088*4;
        if(!gpu_span(addr,8ULL*pixels,1))return 0;
        const u64 *src=(const u64*)addr;
        u64 color=src[0];
        for(U i=1;i<pixels;i++)if(src[i]!=color)return 0;
        float rgb[3];
        for(U i=0;i<3;i++){
            U h=(color>>(16*i))&65535,e=h>>10;
            if(e>=31)return 0;
            rgb[i]=e?(float)(1024+(h&1023))*(1u<<(e-1))*0x1p-24f:h*0x1p-24f;
        }
        float value=rgb_luma(rgb[0],rgb[1],rgb[2]);
        for(U i=0;i<n*n;i++)out[i]=value;
    }else{
        if(luma[level-1].base!=sh[12] || luma[level-1].width!=2*n ||
           sh[13]!=0x1c200000 || sh[15]!=0x94e00204 || sh[20]!=0x92 || sh[21]!=0xfff000 ||
           !shader_match((u64)sh[8]<<8,72,"6b53e1b438372c70a09b8a991cee9eb1fe181cf05a81e9be2a6ba0f7a230221c"))return 0;
        downsample(luma[level-1].red,out,n);
    }
    luma[level].base=base;luma[level].width=n;
    fprintf(stderr,"WOOC CPU luminance %ux%u first %f last %f\n",n,n,(double)out[0],(double)out[n*n-1]);
    return 1;
}
static int test_reduce(void){
    float input[]={1,0,1,1, 0,0,1,1, 1,0,0,0, 0,1,0,0},result[4],last;
    downsample(input,result,2);downsample(result,&last,1);
    return result[0]==0.25f && result[1]==1 && result[2]==0.5f && result[3]==0 &&
        last==0.4375f && rgb_luma(0,1,0)>rgb_luma(1,0,0) &&
        rgb_luma(1,0,0)>rgb_luma(0,0,1) && round_luma(1.0001f)==1.f;
}
