// PS4 startup mappings are owned by this guest. No host file descriptors.
static struct region {u64 start,size,phys;int prot,type,direct;} regions[512];
static u64 direct_size(void){return 5056ULL<<20;}
static u64 used_phys;
static int alloc_phys(u64 lo,u64 hi,u64 n,u64 align,int type,u64 *out){
    if(!align)align=16384;
    if(!out || !n || n%16384 || align&(align-1) || align>direct_size())return 0x80020016;
    if(lo<used_phys)lo=used_phys;
    if(lo>=direct_size())return 0x80020023;
    lo=(lo+align-1)&~(align-1);
    if(!fits(lo,n,hi) || !fits(lo,n,direct_size()))return 0x80020023;
    *out=lo;used_phys=lo+n;
    return 0;
}
static int available_phys(u64 lo,u64 hi,u64 align,u64 *start,u64 *len){
    if(!align)align=16384;
    if(!start || !len || align&(align-1))return 0x80020016;
    if(lo<used_phys)lo=used_phys;
    if(hi>direct_size())hi=direct_size();
    *start=(lo+align-1)&~(align-1);*len=hi>*start?hi-*start:0;
    return 0;
}
static int map_region(void **out,u64 n,int prot,int flags,u64 phys,u64 align,int direct){
    if(align<16384)align=16384;
    if(!out || !n || n%16384 || n>direct_size() || align>direct_size() || (align&(align-1)))return 0x80020016;
    if(flags&16)stop("fixed memory mapping");
    struct region *r=NULL;
    for(int i=0;i<512;i++){
        struct region *m=regions+i;
        if(!m->size)r=m;
        else if(direct && m->direct && phys<m->phys+m->size && m->phys<phys+n)stop("direct memory alias");
    }
    if(!r)return 0x8002000c;
    byte *p=mmap(NULL,n+align,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(p==MAP_FAILED)return 0x8002000c;
    u64 start=((u64)p+align-1)&~(align-1),pad=start-(u64)p;
    if(pad)munmap(p,pad);
    if(align>pad)munmap((void*)(start+n),align-pad);
    *r=(struct region){start,n,phys,prot,0,direct};
    *out=(void*)start;
    fprintf(stderr,"WOOC mapped %lu bytes direct=%d\n",n,direct);
    return 0;
}
static int map_direct(void **out,u64 n,int prot,int flags,u64 phys,u64 align){
    if(!fits(phys,n,used_phys))return 0x80020016;
    return map_region(out,n,prot,flags,phys,align,1);
}
static int map_flexible(void **out,u64 n,int prot,int flags){
    return map_region(out,n,prot,flags,0,16384,0);
}
static void *map_anon(void *ptr,u64 n,int prot,int flags,int fd,u64 offset){
    if(!(flags&4096) || fd!=-1 || offset){*runtime_errno()=19;return MAP_FAILED;}
    if(map_flexible(&ptr,(n+16383)&~16383ULL,prot,flags&16)){*runtime_errno()=12;return MAP_FAILED;}
    return ptr;
}
static int unmap_region(void *ptr,u64 n){
    for(int i=0;i<512;i++)if(regions[i].start==(u64)ptr && regions[i].size==n && n){
        if(munmap(ptr,n))return 0x80020016;
        regions[i]=(struct region){0};return 0;
    }
    return 0x80020016;
}
static int query_region(u64 addr,int flags,void *out,size_t size){
    struct info {u64 start,end,offset;int prot,type,flags;char name[32];};
    if(!out || size<sizeof(struct info))return 0x80020016;
    struct region *best=NULL;
    for(int i=0;i<512;i++){
        struct region *m=&regions[i];
        if(!m->size || addr>=m->start+m->size || (!(flags&1) && addr<m->start))continue;
        if(!best || m->start<best->start)best=m;
    }
    if(!best)return 0x8002000d;
    *(struct info*)out=(struct info){best->start,best->start+best->size,best->phys,
        best->prot,best->type,16|(best->direct?2:1)};
    return 0;
}
static int page_size(void){return 16384;}
static uintptr_t memory_service(const char *name){
    static const RuntimeExport table[]={
        {"sceKernelGetDirectMemorySize",direct_size},{"sceKernelAllocateDirectMemory",alloc_phys},
        {"sceKernelAvailableDirectMemorySize",available_phys},{"sceKernelMapDirectMemory",map_direct},
        {"sceKernelMapFlexibleMemory",map_flexible},{"sceKernelMapNamedFlexibleMemory",map_flexible},
        {"mmap",map_anon},{"munmap",unmap_region},{"sceKernelMunmap",unmap_region},
        {"sceKernelVirtualQuery",query_region},{"getpagesize",page_size}
    };
    return RUNTIME_LOOKUP(table,name);
}
