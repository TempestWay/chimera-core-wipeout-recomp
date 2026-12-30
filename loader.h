// Plaintext SELF to G3PROBE2, based on wipeout_pc/scripts/prepare.py.
#include <elf.h>
typedef uint64_t u64;
typedef unsigned char byte;
enum { SIZE=18987887, IMPORTS=823, RELOCS=24280 };
static struct {
    char magic[8];
    u64 size,entry,segments,relocs,imports,capabilities;
    u64 loads[3][3];
    char names[IMPORTS][128];
    u64 fix[RELOCS][4];
    byte image[SIZE];
} boot;
#define BOOT_BYTES (offsetof(typeof(boot),image)+SIZE)
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"loader check failed at %d\n",__LINE__); return 0;} } while(0)
static int fits(u64 pos,u64 len,u64 cap){return pos<=cap && len<=cap-pos;}
static u64 word(const byte *p){u64 v;memcpy(&v,p,8);return v;}

#include "link.h"
static int prepare(const byte *src,size_t n,int libc){
    CHECK(n>=32 && !memcmp(src,"O\x15=\x1d",4));
    unsigned count=src[24]+256u*src[25],base=32+32*count;
    CHECK(count<=128 && fits(base,64,n));
    Elf64_Ehdr eh;
    memcpy(&eh,src+base,sizeof eh);
    CHECK(!memcmp(eh.e_ident,"\177ELF\2\1\1",7) && eh.e_machine==62 &&
          eh.e_phentsize==56 && eh.e_phnum<=128 && fits(eh.e_phoff,56*eh.e_phnum,n-base));
    Elf64_Phdr ph[128];
    memcpy(ph,src+base+eh.e_phoff,56*eh.e_phnum);
    const byte *data[128]={0},*dyn=NULL,*blob=NULL;
    u64 dn=0,bn=0;
    for(unsigned i=0;i<count;i++){
        const byte *s=src+32+32*i;
        u64 flags=word(s),off=word(s+8),sz=word(s+16);
        if(!(flags&0x800))continue;
        unsigned j=(flags>>20)&4095;
        CHECK(!(flags&10) && j<eh.e_phnum && sz==ph[j].p_filesz &&
              sz==word(s+24) && fits(off,sz,n) && !data[j]);
        data[j]=src+off;
    }
    for(unsigned i=0;i<eh.e_phnum;i++){
        Elf64_Phdr p=ph[i];
        if(!data[i])for(unsigned j=0;j<eh.e_phnum;j++){
            if(!data[j] || p.p_offset<ph[j].p_offset)continue;
            u64 d=p.p_offset-ph[j].p_offset;
            if(fits(d,p.p_filesz,ph[j].p_filesz)){data[i]=data[j]+d;break;}
        }
        if(p.p_type==2){dyn=data[i];dn=p.p_filesz;}
        if(p.p_type==0x61000000){blob=data[i];bn=p.p_filesz;}
        if(libc==0 && (p.p_type==1 || p.p_type==0x61000010)){
            CHECK(data[i] && boot.segments<3 && p.p_filesz<=p.p_memsz && fits(p.p_vaddr,p.p_memsz,SIZE));
            u64 *m=boot.loads[boot.segments++];
            m[0]=p.p_vaddr;m[1]=p.p_memsz;m[2]=p.p_flags;
            memcpy(boot.image+m[0],data[i],p.p_filesz);
        }
    }
    CHECK(dyn && blob && !(dn%16));
    u64 t[64]={0};
    for(u64 i=0;i<dn;i+=16){
        u64 tag=word(dyn+i);
        if(!tag)break;
        if(tag>=0x61000000 && tag<0x61000040)t[tag&63]=word(dyn+i+8);
    }
    CHECK(fits(t[0x35],t[0x37],bn) && fits(t[0x39],t[0x3f],bn) && t[0x3f]%24==0);
    const char *strings=(const char*)blob+t[0x35];
    const byte *symbols=blob+t[0x39];
    unsigned ns=t[0x3f]/24;
    if(libc>0)return link_part(libc,ph,eh.e_phnum,data,dyn,dn,blob,bn,t);
    if(libc<0){
        for(unsigned i=0;i<ns;i++){
            Elf64_Sym sym;
            memcpy(&sym,symbols+24*i,24);
            if(!sym.st_shndx || sym.st_size!=1 || (sym.st_info&15)!=2 ||
               !fits(sym.st_name,12,t[0x37]) || memcmp(strings+sym.st_name,"bzQExy189ZI#",12))continue;
            for(unsigned j=0;j<eh.e_phnum;j++){
                u64 delta=sym.st_value-ph[j].p_vaddr;
                if(ph[j].p_type==1 && (ph[j].p_flags&1) && data[j] && delta<ph[j].p_filesz)
                    return data[j][delta]==0xc3;
            }
        }
        return 0;
    }
    CHECK(eh.e_entry==128 && boot.segments==3 && ns<=8192);
    memcpy(boot.magic,"G3PROBE2",8);
    boot.size=SIZE;boot.entry=eh.e_entry;boot.capabilities=1;
    unsigned ids[8192]={0};
    int tables[][2]={{0x29,0x2d},{0x2f,0x31}};
    for(int k=0;k<2;k++){
        u64 off=t[tables[k][0]],len=t[tables[k][1]];
        CHECK(fits(off,len,bn) && len%24==0);
        for(u64 i=0;i<len;i+=24){
            const byte *r=blob+off+i;
            u64 to=word(r),info=word(r+8),add=word(r+16);
            unsigned type=info,id=info>>32;
            int mapped=0;
            for(int j=0;j<3;j++)mapped|=fits(to-boot.loads[j][0],8,boot.loads[j][1]);
            CHECK(mapped && boot.relocs<RELOCS);
            u64 *f=boot.fix[boot.relocs];
            f[0]=to;
            if(type==8)f[2]=add;
            else{
                CHECK((type==1 || type==6 || type==7) && id<ns);
                Elf64_Sym s;
                memcpy(&s,symbols+24*id,24);
                if(s.st_shndx){
                    u64 v=s.st_value+add;
                    if(s.st_shndx==0xfff1){memcpy(boot.image+to,&v,8);continue;}
                    f[2]=v;
                }else{
                    if(!ids[id]){
                        CHECK(boot.imports<IMPORTS && s.st_name<t[0x37]);
                        const char *name=strings+s.st_name;
                        size_t size=strnlen(name,t[0x37]-s.st_name);
                        CHECK(size<128 && size<t[0x37]-s.st_name);
                        memcpy(boot.names[boot.imports],name,size);
                        ids[id]=++boot.imports;
                    }
                    f[1]=(s.st_info&15)==1?2:1;
                    CHECK(add<4096 && (!add || f[1]==2));
                    f[2]=ids[id]-1;f[3]=add;
                }
            }
            boot.relocs++;
        }
    }
    return boot.imports==IMPORTS && boot.relocs==RELOCS && link_part(0,ph,eh.e_phnum,data,dyn,dn,blob,bn,t);
}

