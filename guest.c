#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <emulibc.h>
#include <waterbox_slots.h>
#include "miniz.h"
#include "loader.h"
#include "font.h"

static const char *error;
static uint32_t pixels[540][960];
static int16_t silence[1600];
static int details,down,partial;
#include "runtime.h"
static void label(int y,const char *s,uint32_t color){
    for(int x=56;*s && x<=947;s++,x+=13){
        if(*s<32 || *s>126)continue;
        const byte *p=font+(*s-32)*24*13;
        for(int j=0;j<24;j++)for(int i=0;i<13;i++)
            if(*p++>=96)pixels[y+j][x+i]=color;
    }
}
static void draw(void){
    for(int y=0;y<540;y++)for(int x=0;x<960;x++)
        pixels[y][x]=y>=110 && y<114?0xff53ead3:0xff0b1729;
    label(48,"WIPEOUT  /  OMEGA COLLECTION                       MINI BOX",0xffffffff);
    label(152,"CUSA05670    EU 01.07    /    ZIP64",0xff53ead3);
    if(details){
        label(214,"G3PROBE5     25,952,256 bytes    /    entry 0x80",0xffffffff);
        label(258,"13 segments   1116 imports    26,735 relocations",0xffffffff);
        label(302,"libc.prx     _init_env verified",0xffffffff);
    }else{
        label(214,partial?"PSARC        Startup test without archives":"PSARC        9 archive headers checked",0xffffffff);
        label(258,display.opened?"VIDEO OUT    Port open / waiting for GPU output":"EBOOT        Initial memory image prepared",0xffffffff);
        label(302,status_line,0xffffb977);
    }
    label(424,"Experimental runtime    /    No GPU output",0xffffb977);
    label(468,"[A]  Switch page",0xff9fbbce);
}
static size_t readzip(void *f,mz_uint64 pos,void *buf,size_t n){
    if(pos>INT64_MAX || fseeko(f,pos,SEEK_SET))return 0;
    return fread(buf,1,n,f);
}
static int load(mz_zip_archive *z){
    const char *root=prefix=mz_zip_reader_locate_file(z,"eboot.bin",NULL,0)>=0?"":"CUSA07671/";
    char path[128];
    const char *names[]={"sce_sys/param.sfo","sce_module/libc.prx","eboot.bin","sce_module/libc.prx","sce_module/libSceFios2.prx","sce_module/libSceNpToolkit2.prx"};
    const unsigned sizes[]={4004,1069730,11004033,1069730,446777,693254},crc[]={1588473356u,2830198128u,2549043847u,2830198128u,3699765197u,3080689024u};
    for(int j=0;j<6;j++){
        snprintf(path,sizeof path,"%s%s",root,names[j]);
        error=names[j];
        int idx=mz_zip_reader_locate_file(z,path,NULL,0);
        mz_zip_archive_file_stat st;
        if(idx<0 || !mz_zip_reader_file_stat(z,idx,&st) || st.m_uncomp_size!=sizes[j] || st.m_crc32!=crc[j])return 0;
        byte *p=malloc(sizes[j]);
        int ok=p && mz_zip_reader_extract_to_mem(z,idx,p,sizes[j],0);
        if(ok && j)ok=prepare(p,sizes[j],j-2);
        free(p);
        if(!ok)return 0;
    }
    error="G3PROBE5 link failed";
    if(!finish_link() || !verify_image())return 0;
    if(mz_zip_reader_get_num_files(z)==5){
        partial=1;
        error="PM4 self-test failed";
        if(!test_packets())return 0;
        fprintf(stderr,"WOOC PM4 self-test passed\n");
        return 1;
    }
    error="PSARC header missing or unsupported";
    const u64 sizes_ps[]={13546361856,10741437238,9739820661,2576997583,6397417167,684918648,0,20274064,5664332014,7173845};
    for(int j=0;j<10;j++){
        if(!sizes_ps[j])continue;
        snprintf(path,sizeof path,"%sdata%02d.psarc",root,j);
        int idx=mz_zip_reader_locate_file(z,path,NULL,0);
        mz_zip_archive_file_stat st;
        if(idx<0 || !mz_zip_reader_file_stat(z,idx,&st) || st.m_uncomp_size!=sizes_ps[j])return 0;
        mz_zip_reader_extract_iter_state *it=mz_zip_reader_extract_iter_new(z,idx,0);
        if(!it)return 0;
        byte hdr[8];
        size_t n=mz_zip_reader_extract_iter_read(it,hdr,8);
        mz_zip_reader_extract_iter_free(it);
        if(n!=8 || memcmp(hdr,"PSAR\0\1\0\4",8))return 0;
    }
    return 1;
}
ECL_EXPORT const char *GetLoadError(void){return error;}
ECL_EXPORT int Init(void){
    setvbuf(stderr,NULL,_IONBF,0);
    char name[1024]="rom";
    error="Cannot mount game ZIP";
    if(wbx_slot_count("game") && !wbx_slot_name("game",0,name,sizeof name))return 0;
    FILE *fp=fopen(name,"rb");
    if(!fp)return 0;
    mz_zip_archive *z=&media;
    z->m_pRead=readzip;z->m_pIO_opaque=fp;
    int ok=0;
    if(!fseeko(fp,0,SEEK_END) && ftello(fp)>0 && mz_zip_reader_init(z,ftello(fp),0)){
        ok=load(z);
        if(!ok)mz_zip_reader_end(z);
    }
    if(!ok)fclose(fp);
    if(!ok){fprintf(stderr,"WOOC failed: %s\n",error);return 0;}
    error=NULL;
    fprintf(stderr,"WOOC prepared %zu bytes, G3PROBE2, G3PROBE5 verified\n",(size_t)BOOT_BYTES);
    draw();return 1;
}
ECL_EXPORT void SetButton(int i,int v){
    if(i==0){if(v && !down && !frame_ready){details^=1;draw();}down=v;}
}
ECL_EXPORT void SetAxis(int i,int v){}
ECL_EXPORT void FrameAdvance(uint64_t f){
    if(!started){
        started=1;
        if(!partial)start_runtime();else strcpy(status_line,"Link only / missing PSARC media");
    }else if(!partial && !halted)next_frame();
    if(!frame_ready)draw();
}
ECL_EXPORT uint32_t *GetVideoBgra(void){return pixels[0];}
ECL_EXPORT int GetVideoWidth(void){return 960;}
ECL_EXPORT int GetVideoHeight(void){return 540;}
ECL_EXPORT int16_t *GetAudio(void){return silence;}
ECL_EXPORT int GetAudioSampleCount(void){return 800;}
ECL_EXPORT int GetMemoryDomainCount(void){return 2;}
ECL_EXPORT const char *GetMemoryDomainName(int i){return i==1?"LINK":i?NULL:"BOOT";}
ECL_EXPORT byte *GetMemoryDomainPtr(int i){return i==1?(byte*)&linked:i?NULL:(byte*)&boot;}
ECL_EXPORT int64_t GetMemoryDomainSize(int i){return i==1?sizeof linked:i?0:BOOT_BYTES;}
ECL_EXPORT int GetMemoryDomainWritable(int i){return 0;}




