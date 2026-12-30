// G3PROBE5 layout and symbol rules from wipeout_pc/scripts/link_modules.py.
enum { LSIZE=25952256, NI=1116, NR=26735, NB=307 };
static struct {
    char magic[8];
    u64 size,entry,ns,nr,ni,flags,proc,tls[4],nm,module[3][7],nb;
    u64 bind[NB][3],seg[13][3];
    char name[NI][128];
    u64 rel[NR][4];
    byte image[LSIZE];
} linked;
typedef struct {char nid[32],lib[64],mod[64];unsigned lv,mv;} Identity;
static Identity imports[NI];
static unsigned patches;
static const char *strtab;
static size_t strbytes;
static u64 libs[4096],mods[4096];
static int decode(const char *s,size_t n){
    const char *digits="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";
    int v=0;
    if(!n || n>3)return -1;
    while(n--){
        const char *p=strchr(digits,*s++);
        if(!p)return -1;
        v=v*64+(p-digits);
    }
    return v<4096?v:-1;
}
static const char *string_at(unsigned i){
    return i<strbytes && memchr(strtab+i,0,strbytes-i)?strtab+i:NULL;
}
static int identify(const char *name,Identity *out){
    const char *a=strchr(name,'#'),*b=a?strchr(a+1,'#'):NULL;
    CHECK(b && a-name<32);
    int l=decode(a+1,b-a-1),m=decode(b+1,strlen(b+1));
    CHECK(l>=0 && m>=0 && libs[l] && mods[m]);
    const char *lib=string_at(libs[l]),*mod=string_at(mods[m]);
    CHECK(lib && mod && strlen(lib)<64 && strlen(mod)<64);
    memset(out,0,sizeof *out);
    memcpy(out->nid,name,a-name);
    strcpy(out->lib,lib);strcpy(out->mod,mod);
    out->lv=(libs[l]>>32)&65535;out->mv=(mods[m]>>32)&65535;
    return 1;
}
static int add_import(Identity *id,u64 *index,int main_image){
    if(!main_image)for(int i=0;i<linked.ni;i++)if(!memcmp(id,imports+i,sizeof *id)){
        *index=i;return 1;
    }
    CHECK(linked.ni<NI);
    *index=linked.ni++;
    imports[*index]=*id;
    snprintf(linked.name[*index],128,"%s#%s",id->nid,id->lib);
    return 1;
}
static struct {Identity id;u64 address,kind;} exports[5100];
static unsigned nexports;
static int link_part(int part,Elf64_Phdr *ph,int np,const byte **data,
                     const byte *dyn,u64 dn,const byte *blob,u64 bn,u64 *t){
    memset(libs,0,sizeof libs);memset(mods,0,sizeof mods);
    strtab=(const char*)blob+t[0x35];strbytes=t[0x37];
    u64 init=0;
    for(u64 i=0;i<dn;i+=16){
        u64 tag=word(dyn+i),v=word(dyn+i+8);
        if(!tag)break;
        if(tag==12)init=v;
        if(tag==0x61000013 || tag==0x61000015 || tag==0x6100000d || tag==0x6100000f){
            CHECK((v>>48)<4096);
            (tag>=0x61000013?libs:mods)[v>>48]=v;
        }
    }
    if(!part){
        memcpy(linked.magic,"G3PROBE5",8);
        linked.entry=boot.entry;linked.flags=boot.capabilities;
        linked.nm=3;linked.nr=RELOCS;
        memcpy(linked.rel,boot.fix,sizeof boot.fix);
        memcpy(linked.image,boot.image,SIZE);
        for(int i=0;i<IMPORTS;i++){
            Identity id;u64 idx;
            CHECK(identify(boot.names[i],&id) && add_import(&id,&idx,1));
        }
    }
    u64 base=(linked.size+65535)&~65535ULL,sz=0;
    u64 *mod=part?linked.module[part-1]:NULL;
    int first=linked.ns;
    for(int i=0;i<np;i++){
        Elf64_Phdr p=ph[i];
        if(!part && p.p_type==0x61000001)linked.proc=p.p_vaddr;
        if(p.p_type==7){
            CHECK(p.p_filesz<=p.p_memsz && fits(p.p_vaddr,p.p_memsz,LSIZE-base));
            if(part){
                mod[3]=base+p.p_vaddr;mod[4]=p.p_memsz;mod[5]=p.p_filesz;mod[6]=part+1;
            }else{
                linked.tls[0]=p.p_vaddr;linked.tls[1]=p.p_filesz;
                linked.tls[2]=p.p_memsz;linked.tls[3]=p.p_align;
            }
        }
        if(p.p_type!=1 && p.p_type!=0x61000010)continue;
        CHECK(linked.ns<12 && data[i] && p.p_filesz<=p.p_memsz && fits(p.p_vaddr,p.p_memsz,LSIZE-base));
        u64 *seg=linked.seg[linked.ns++];
        seg[0]=base+p.p_vaddr;seg[1]=p.p_memsz;seg[2]=p.p_flags;
        if(sz<p.p_vaddr+p.p_memsz)sz=p.p_vaddr+p.p_memsz;
        byte *dst=linked.image+seg[0];
        if(part)memcpy(dst,data[i],p.p_filesz);
        if(p.p_type==1 && (p.p_flags&1))for(size_t j=0;j+9<=p.p_filesz;j++)
            if(dst[j]==100 && !memcmp(dst+j,"\x64\x48\x8b\x04\x25\0\0\0\0",9)){
                dst[j]=101;patches++;j+=8;
            }
    }
    linked.size=base+sz;
    if(!part)return sz==SIZE;
    mod[0]=base;mod[1]=sz;mod[2]=base+init;
    const byte *syms=blob+t[0x39];
    u64 ns=t[0x3f]/24;
    for(int k=0;k<2;k++){
        u64 off=t[k?0x2f:0x29],len=t[k?0x31:0x2d];
        CHECK(fits(off,len,bn) && !(len%24));
        for(u64 i=0;i<len;i+=24){
            const byte *r=blob+off+i;
            u64 target=word(r),info=word(r+8),add=word(r+16),id=info>>32;
            unsigned type=info;
            CHECK(id<ns && fits(target,8,sz));
            target+=base;
            int mapped=0;
            for(int j=first;j<linked.ns;j++)mapped|=fits(target-linked.seg[j][0],8,linked.seg[j][1]);
            CHECK(mapped);
            Elf64_Sym s;memcpy(&s,syms+id*24,24);
            const char *name=string_at(s.st_name);
            CHECK(name);
            u64 row[4]={target,0,base+add,0},v=0;
            if(type==16){
                CHECK(!*name && (s.st_info&15)==3 && !add && mod[6]);
                memcpy(linked.image+target,mod+6,8);continue;
            }
            if(type!=8){
                CHECK(type==1 || type==6 || type==7);
                if(s.st_shndx==0xfff1 || (!s.st_shndx && !strchr(name,'#') && s.st_info>>4==2)){
                    if(s.st_shndx)v=s.st_value+add;
                    memcpy(linked.image+target,&v,8);continue;
                }
                if(s.st_shndx)row[2]+=s.st_value;
                else{
                    Identity key;
                    CHECK(identify(name,&key) && add_import(&key,row+2,0));
                    row[1]=(s.st_info&15)==1?2:1;row[3]=add;
                    CHECK(add<4096 && (!add || row[1]==2));
                }
            }
            CHECK(linked.nr<NR);
            memcpy(linked.rel[linked.nr++],row,sizeof row);
        }
    }
    for(u64 i=0;i<ns;i++){
        Elf64_Sym s;memcpy(&s,syms+i*24,24);
        int kind=s.st_info&15,binding=s.st_info>>4;
        const char *name=string_at(s.st_name);
        CHECK(name);
        if(!s.st_shndx || (binding!=1 && binding!=2) || (kind!=1 && kind!=2) || !strchr(name,'#'))continue;
        CHECK(nexports<5100 && fits(s.st_value,s.st_size?s.st_size:1,sz));
        CHECK(identify(name,&exports[nexports].id));
        exports[nexports].address=base+s.st_value;
        exports[nexports++].kind=kind==1?2:1;
    }
    return 1;
}
static int finish_link(void){
    u64 base=(linked.size+65535)&~65535ULL,n=(4097*0x360+65535)&~65535ULL;
    CHECK(linked.ns==12 && base+n==LSIZE && linked.ni==NI && linked.nr==NR && patches==37);
    linked.seg[12][0]=base;linked.seg[12][1]=n;linked.seg[12][2]=6;
    linked.ns++;linked.size=LSIZE;
    for(int i=0;i<NI;i++){
        int match=-1,alt=-1,count=0;
        Identity *id=imports+i;
        for(int j=0;j<nexports;j++){
            Identity *e=&exports[j].id;
            if(strcmp(e->nid,id->nid))continue;
            if(!memcmp(id,e,sizeof *id)){match=j;break;}
            if(!strcmp(id->lib,"libSceLibcInternal") && !strcmp(e->lib,"libc")){alt=j;count++;}
        }
        if(match<0 && count==1)match=alt;
        if(match<0)continue;
        CHECK(linked.nb<NB);
        u64 *b=linked.bind[linked.nb++];
        b[0]=i;b[1]=exports[match].address;b[2]=exports[match].kind;
    }
    CHECK(linked.nb==NB);
    return 1;
}
