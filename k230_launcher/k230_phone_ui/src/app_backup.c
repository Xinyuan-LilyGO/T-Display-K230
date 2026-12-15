#define _GNU_SOURCE
#include "app_backup.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <openssl/evp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_LIMIT 512
#define FILE_LIMIT 20000
#define SIZE_LIMIT (UINT64_C(4)*1024*1024*1024)
static const char *trees[]={".config/k230_phone_ui","app-data","nes","gameboy"};
static const char *files[]={".k230_phone_audio_volume","app/k230_phone_ui/wifi_profiles.conf"};
static int safe_path(const char *p)
{
    if(!p[0]||p[0]=='/'||strlen(p)>=PATH_LIMIT)return 0;
    for(const char *s=p;*s;) {
        const char *e=strchr(s,'/');size_t n=e?(size_t)(e-s):strlen(s);
        if(!n||(n==1&&s[0]=='.')||(n==2&&s[0]=='.'&&s[1]=='.'))return 0;
        for(size_t i=0;i<n;i++)if((unsigned char)s[i]<32||s[i]=='\\')return 0;
        if(!e)break;
        s=e+1;if(!*s)return 0;
    }
    for(unsigned i=0;i<sizeof(trees)/sizeof(trees[0]);i++) {
        size_t n=strlen(trees[i]);if(!strncmp(p,trees[i],n)&&p[n]=='/'&&p[n+1])return 1;
    }
    for(unsigned i=0;i<sizeof(files)/sizeof(files[0]);i++)if(!strcmp(p,files[i]))return 1;
    return 0;
}
/* Every component is opened relative to a directory fd without following links. */
static int parent_fd(int root,const char *path,int create,char leaf[PATH_LIMIT])
{
    char buf[PATH_LIMIT];if(strlen(path)>=sizeof(buf))return -1;strcpy(buf,path);
    int fd=dup(root);if(fd<0)return -1;char *s=buf,*slash;
    while((slash=strchr(s,'/'))) {
        *slash=0;if(create&&mkdirat(fd,s,0700)&&errno!=EEXIST){close(fd);return -1;}
        int next=openat(fd,s,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);close(fd);
        if(next<0)return -1;
        fd=next;s=slash+1;
    }
    strcpy(leaf,s);return fd;
}
static int put_u64(FILE *f,uint64_t v,int bytes)
{
    for(int i=0;i<bytes;i++)if(fputc((int)((v>>(8*i))&255),f)==EOF)return 0;
    return 1;
}
static int get_u64(FILE *f,uint64_t *v,int bytes)
{
    *v=0;for(int i=0;i<bytes;i++){int b=fgetc(f);if(b==EOF)return 0;*v|=(uint64_t)b<<(8*i);}return 1;
}
static int transfer(FILE *archive,int fd,uint64_t size,int exporting,unsigned char digest[32])
{
    unsigned char buf[65536];EVP_MD_CTX *hash=EVP_MD_CTX_new();unsigned length=0;
    int ok=hash&&EVP_DigestInit_ex(hash,EVP_sha256(),NULL)==1;
    while(ok&&size) {
        size_t n=size>sizeof(buf)?sizeof(buf):(size_t)size;
        if(exporting) {
            size_t got=0;while(got<n){ssize_t k=read(fd,buf+got,n-got);if(k<0&&errno==EINTR)continue;if(k<=0){ok=0;break;}got+=(size_t)k;}
            if(ok&&fwrite(buf,1,n,archive)!=n)ok=0;
        } else {
            if(fread(buf,1,n,archive)!=n)ok=0;
            size_t sent=0;while(ok&&sent<n){ssize_t k=write(fd,buf+sent,n-sent);if(k<0&&errno==EINTR)continue;if(k<=0){ok=0;break;}sent+=(size_t)k;}
        }
        if(ok)ok=EVP_DigestUpdate(hash,buf,n)==1;
        size-=n;
    }
    if(ok)ok=EVP_DigestFinal_ex(hash,digest,&length)==1&&length==32;
    EVP_MD_CTX_free(hash);memset(buf,0,sizeof(buf));return ok;
}
static int export_entry(FILE *out,int dir,const char *name,const char *path,unsigned *count,int depth)
{
    if(depth>32)return 0;
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return errno==ENOENT;
    struct stat st;if(fstat(fd,&st)){close(fd);return 0;}
    int ok=1;
    if(S_ISDIR(st.st_mode)) {
        DIR *d=fdopendir(fd);if(!d){close(fd);return 0;}struct dirent *e;
        while(ok&&(e=readdir(d))) {
            if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
            char child[PATH_LIMIT];int n=snprintf(child,sizeof(child),"%s/%s",path,e->d_name);
            ok=n>0&&n<(int)sizeof(child)&&export_entry(out,dirfd(d),e->d_name,child,count,depth+1);
        }
        closedir(d);return ok;
    }
    if(!S_ISREG(st.st_mode)||!safe_path(path)||st.st_size<0||(uint64_t)st.st_size>SIZE_LIMIT||++*count>FILE_LIMIT){close(fd);return 0;}
    unsigned char digest[32]={0};
    ok=put_u64(out,strlen(path),4)&&put_u64(out,(uint64_t)st.st_size,8)&&fwrite(path,1,strlen(path),out)==strlen(path);
    off_t position=ftello(out);
    if(ok)ok=fwrite(digest,1,32,out)==32&&transfer(out,fd,(uint64_t)st.st_size,1,digest);
    off_t end=ftello(out);if(ok)ok=!fseeko(out,position,SEEK_SET)&&fwrite(digest,1,32,out)==32&&!fseeko(out,end,SEEK_SET);
    struct stat after;if(fstat(fd,&after)||after.st_size!=st.st_size||after.st_mtim.tv_sec!=st.st_mtim.tv_sec||after.st_mtim.tv_nsec!=st.st_mtim.tv_nsec)ok=0;
    close(fd);return ok;
}
int app_backup_export(const char *root,const char *archive)
{
    int dir=open(root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(dir<0)return -1;
    char *tmp=malloc(strlen(archive)+16);if(!tmp){close(dir);return -1;}sprintf(tmp,"%s.XXXXXX",archive);
    int fd=mkstemp(tmp);FILE *out=fd<0?NULL:fdopen(fd,"w+b");unsigned count=0;int ok=out&&fwrite("K230B001",1,8,out)==8;
    if(fd>=0&&!out)close(fd);
    for(unsigned i=0;ok&&i<sizeof(trees)/sizeof(trees[0]);i++) {
        char leaf[PATH_LIMIT];int parent=parent_fd(dir,trees[i],0,leaf);
        if(parent<0){if(errno!=ENOENT)ok=0;continue;}
        ok=export_entry(out,parent,leaf,trees[i],&count,0);close(parent);
    }
    for(unsigned i=0;ok&&i<sizeof(files)/sizeof(files[0]);i++) {
        char leaf[PATH_LIMIT];int parent=parent_fd(dir,files[i],0,leaf);
        if(parent<0){if(errno!=ENOENT)ok=0;continue;}
        ok=export_entry(out,parent,leaf,files[i],&count,0);close(parent);
    }
    if(ok)ok=put_u64(out,0,4)&&!fflush(out)&&!fsync(fileno(out));
    if(out&&fclose(out))ok=0;
    if(ok)ok=!rename(tmp,archive);
    if(!ok)unlink(tmp);
    free(tmp);close(dir);return ok?0:-1;
}
typedef struct entry {char path[PATH_LIMIT];char previous[32];int old,installed;struct entry *next;} entry;
static void clear_stage(int fd)
{
    DIR *d=fdopendir(dup(fd));if(!d)return;struct dirent *e;
    while((e=readdir(d))) {
        if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
        int sub=openat(fd,e->d_name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(sub>=0){clear_stage(sub);close(sub);unlinkat(fd,e->d_name,AT_REMOVEDIR);}else unlinkat(fd,e->d_name,0);
    }
    closedir(d);
}
int app_backup_import(const char *root,const char *archive)
{
    int rootfd=open(root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    int in=open(archive,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);struct stat input_stat;
    if(in>=0&&(fstat(in,&input_stat)||!S_ISREG(input_stat.st_mode))){close(in);in=-1;}
    FILE *f=in<0?NULL:fdopen(in,"rb");
    if(in>=0&&!f)close(in);
    if(rootfd<0||!f){if(rootfd>=0)close(rootfd);if(f)fclose(f);return -1;}
    char temp[1024];int n=snprintf(temp,sizeof(temp),"%s/.k230-restore.XXXXXX",root);
    int stage=-1,ok=n>0&&n<(int)sizeof(temp)&&mkdtemp(temp)!=NULL;entry *entries=NULL;unsigned count=0;
    if(ok)stage=open(temp,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(stage<0)ok=0;
    char magic[8];if(ok)ok=fread(magic,1,8,f)==8&&!memcmp(magic,"K230B001",8);
    while(ok) {
        uint64_t length,size;if(!get_u64(f,&length,4)){ok=0;break;}if(!length){ok=fgetc(f)==EOF&&!ferror(f);break;}
        entry *e=calloc(1,sizeof(*e));if(!e){ok=0;break;}
        ok=length<PATH_LIMIT&&get_u64(f,&size,8)&&size<=SIZE_LIMIT&&fread(e->path,1,length,f)==length;
        if(ok)ok=strlen(e->path)==length&&safe_path(e->path)&&++count<=FILE_LIMIT;
        for(entry *p=entries;ok&&p;p=p->next)if(!strcmp(e->path,p->path))ok=0;
        unsigned char expected[32],actual[32];int fd=-1,parent=-1;char leaf[PATH_LIMIT];
        if(ok)ok=fread(expected,1,32,f)==32;
        if(ok){parent=parent_fd(stage,e->path,1,leaf);if(parent>=0)fd=openat(parent,leaf,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);ok=fd>=0;}
        if(ok)ok=transfer(f,fd,size,0,actual)&&!memcmp(expected,actual,32)&&!fsync(fd);
        if(fd>=0)close(fd);
        if(parent>=0)close(parent);
        if(!ok){free(e);break;}e->next=entries;entries=e;
    }
    fclose(f);
    /* All data and hashes validated before touching live files. Keep originals
     * in the private staging directory until every replacement succeeds. */
    for(entry *e=entries;ok&&e;e=e->next) {
        char leaf[PATH_LIMIT],staged_leaf[PATH_LIMIT];
        int parent=parent_fd(rootfd,e->path,1,leaf),source=parent_fd(stage,e->path,0,staged_leaf);
        struct stat st;snprintf(e->previous,sizeof(e->previous),"old-%u",--count);
        if(parent<0||source<0)ok=0;
        if(ok&&fstatat(parent,leaf,&st,AT_SYMLINK_NOFOLLOW)==0) {
            if(!S_ISREG(st.st_mode)||renameat(parent,leaf,stage,e->previous))ok=0;else e->old=1;
        } else if(ok&&errno!=ENOENT)ok=0;
        if(ok){if(renameat(source,staged_leaf,parent,leaf))ok=0;else e->installed=1;}
        if(parent>=0)close(parent);
        if(source>=0)close(source);
    }
    int rollback_ok=1;
    if(!ok)for(entry *e=entries;e;e=e->next) {
        char leaf[PATH_LIMIT],unused[PATH_LIMIT];int parent=parent_fd(rootfd,e->path,0,leaf),source=parent_fd(stage,e->path,0,unused);
        if(parent>=0){if(e->installed&&unlinkat(parent,leaf,0))rollback_ok=0;
            if(e->old&&renameat(stage,e->previous,parent,leaf))rollback_ok=0;
        }else if(e->installed||e->old)rollback_ok=0;
        if(parent>=0)close(parent);
        if(source>=0)close(source);
    }
    while(entries){entry *next=entries->next;free(entries);entries=next;}
    if(stage>=0){if(rollback_ok)clear_stage(stage);close(stage);if(rollback_ok)rmdir(temp);}
    close(rootfd);return ok?0:rollback_ok?-1:-2;
}
