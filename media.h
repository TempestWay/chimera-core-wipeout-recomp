// Read-only /app0. Keep a DEFLATE cursor per descriptor; rewind on backward seeks.
#include <errno.h>
#include "stat-layout.h"
static mz_zip_archive media;
static const char *prefix;
static struct handle {
    int used,index;
    int64_t size,pos,cursor;
    mz_zip_reader_extract_iter_state *reader;
} handles[256];
static int lookup_path(const char *path,mz_zip_archive_file_stat *st){
    if(!path)return -EFAULT;
    if(!strncmp(path,"/app0/",6))path+=6;
    else if(!strncmp(path,"/hostapp/",9))path+=9;
    else if(*path=='/')return -ENOENT;
    if(strstr(path,"..") || strchr(path,'\\'))return -EINVAL;
    char key[512];
    if(snprintf(key,sizeof key,"%s%s",prefix,path)>=sizeof key)return -ENAMETOOLONG;
    int i=mz_zip_reader_locate_file(&media,key,NULL,0);
    if(i<0 || !mz_zip_reader_file_stat(&media,i,st))return -ENOENT;
    return i;
}
static struct handle *descriptor(int fd){
    return fd>=3 && fd<256 && handles[fd].used?handles+fd:NULL;
}
int64_t runtime_file_open(const char *path,int flags,int mode){
    mz_zip_archive_file_stat st;
    int idx=lookup_path(path,&st);
    if(idx<0){fprintf(stderr,"WOOC missing %.100s\n",path?path:"null");return idx;}
    if(flags&3)return -EROFS;
    for(int i=3;i<256;i++)if(!handles[i].used){
        handles[i]=(struct handle){1,idx,st.m_uncomp_size};
        fprintf(stderr,"WOOC open %s fd %d\n",path,i);
        return i;
    }
    return -EMFILE;
}
int64_t runtime_file_close(int fd){
    struct handle *h=descriptor(fd);
    if(!h)return -EBADF;
    if(h->reader)mz_zip_reader_extract_iter_free(h->reader);
    *h=(struct handle){0};return 0;
}
static int64_t do_pread(int fd,void *buf,u64 n,int64_t off){
    struct handle *h=descriptor(fd);
    if(!h)return -EBADF;
    if(off<0)return -EINVAL;
    if(off>=h->size || !n)return 0;
    if(n>h->size-off)n=h->size-off;
    if(h->reader && off<h->cursor){
        mz_zip_reader_extract_iter_free(h->reader);h->reader=NULL;
    }
    if(!h->reader){
        h->reader=mz_zip_reader_extract_iter_new(&media,h->index,0);
        if(!h->reader)return -EIO;
        h->cursor=0;
    }
    byte skip[8192];
    while(off>h->cursor){
        u64 gap=off-h->cursor;
        size_t got=mz_zip_reader_extract_iter_read(h->reader,skip,gap>sizeof skip?sizeof skip:gap);
        if(!got)return -EIO;
        h->cursor+=got;
    }
    size_t got=mz_zip_reader_extract_iter_read(h->reader,buf,n);
    h->cursor+=got;return got?(int64_t)got:-EIO;
}
int64_t runtime_file_read(int fd,void *buf,u64 n){
    struct handle *h=descriptor(fd);
    if(!h)return -EBADF;
    int64_t r=do_pread(fd,buf,n,h->pos);
    if(r>0)h->pos+=r;
    return r;
}
static int64_t do_lseek(int fd,int64_t offset,int whence){
    struct handle *h=descriptor(fd);
    if(!h)return -EBADF;
    int64_t start=whence==0?0:whence==1?h->pos:h->size;
    if(whence<0 || whence>2 || offset< -start || offset>INT64_MAX-start)return -EINVAL;
    return h->pos=start+offset;
}
static int64_t fill_stat(int idx,u64 size,GuestStat *s){
    if(!s)return -EFAULT;
    *s=(GuestStat){.dev=1,.ino=idx+1,.mode=0100444,.nlink=1,.size=size,
                  .blocks=(size+511)/512,.blksize=16384};
    return 0;
}
static int64_t do_stat(const char *path,GuestStat *s){
    mz_zip_archive_file_stat st;
    int i=lookup_path(path,&st);
    return i<0?i:fill_stat(i,st.m_uncomp_size,s);
}
static int64_t do_fstat(int fd,GuestStat *s){
    struct handle *h=descriptor(fd);
    return h?fill_stat(h->index,h->size,s):-EBADF;
}
static int64_t do_write(int fd,const void *buf,u64 n){
    if(fd==1 || fd==2)return fwrite(buf,1,n,stderr);
    return -EROFS;
}
static int64_t do_pwrite(int fd,const void *buf,u64 n,int64_t off){return -EROFS;}
#define do_open runtime_file_open
#define do_read runtime_file_read
#define do_close runtime_file_close
#define ERR(n) ((int32_t)(0x80020000u | (n)))
#include "file-abi.h"
#undef ERR
#undef do_open
#undef do_read
#undef do_close
static int save_ready;
static int save_init(const void *p){save_ready=1;return 0;}
static int save_end(void){if(!save_ready)return 0x809f0001;save_ready=0;return 0;}
static int save_search(const void *cond,uint32_t *result){
    if(!save_ready)return 0x809f0001;
    if(!cond || !result)return 0x809f0000;
    result[0]=result[5]=0;return 0;
}
static uintptr_t media_service(const char *key){
    static const RuntimeExport api[]={
#include "file-exports.h"
        {"sceSaveDataInitialize",save_init},{"sceSaveDataInitialize3",save_init},
        {"sceSaveDataTerminate",save_end},{"sceSaveDataDirNameSearch",save_search}
    };
    return RUNTIME_LOOKUP(api,key);
}

