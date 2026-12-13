#define _POSIX_C_SOURCE 200809L
#include "music_subsonic.h"
#include <cjson/cJSON.h>
#include <curl/curl.h>
#include <openssl/evp.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

void ms_erase(void *p, size_t n) { volatile unsigned char *s=p; while(n--) *s++=0; }
const char *ms_error_text(ms_error e) {
    static const char *t[]={"Connected", "Set a valid server, username and password", "Connection lost. Check network and retry", "Login failed. Check username and password", "Invalid or unsupported server response", "Response exceeds the supported limit", "Cancelled", "Could not save settings"};
    return e>=MS_OK && e<=MS_STORAGE?t[e]:"Request failed";
}
int ms_config_valid(const ms_config *c) {
    if(!c || !memchr(c->url,0,sizeof(c->url)) || !memchr(c->user,0,sizeof(c->user)) || !memchr(c->password,0,sizeof(c->password)) || !c->user[0] || !c->password[0]) return 0;
    const char *host=!strncmp(c->url,"http://",7)?c->url+7:!strncmp(c->url,"https://",8)?c->url+8:NULL;
    if(!host || !*host || *host=='/') return 0;
    for(const unsigned char *p=(const unsigned char *)host;*p;p++) if(*p<=32 || *p==127 || strchr("@?#\\",*p)) return 0;
    return 1;
}
int ms_encode(const char *s, char *out, size_t cap) {
    static const char hex[]="0123456789ABCDEF"; size_t n=0;
    if(!s || !out || !cap) return 0;
    for(const unsigned char *p=(const unsigned char *)s;*p;p++) {
        int plain=(*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||strchr("-_.~",*p);
        size_t need=plain?1:3; if(n+need>=cap) {out[0]=0;return 0;}
        if(plain) out[n++]=*p; else {out[n++]='%';out[n++]=hex[*p>>4];out[n++]=hex[*p&15];}
    }
    out[n]=0;return 1;
}
static const cJSON *field(const cJSON *o,const char *k) {return cJSON_GetObjectItemCaseSensitive(o,k);}
static int text(const cJSON *o,const char *k,char *d,size_t cap,int id) {
    const cJSON *v=field(o,k); d[0]=0;
    if(!v || cJSON_IsNull(v)) return 1;
    if(!cJSON_IsString(v) || !v->valuestring) return 0;
    size_t n=strlen(v->valuestring);
    if(id && n>=cap) return 0;
    if(n>=cap) {n=cap-1;while(n && ((unsigned char)v->valuestring[n]&0xc0)==0x80)n--;}
    memcpy(d,v->valuestring,n);d[n]=0;
    for(size_t i=0;i<n;i++) if((unsigned char)d[i]<32) d[i]=' ';
    return 1;
}
static int number(const cJSON *o,const char *k) {
    const cJSON *v=field(o,k);
    return cJSON_IsNumber(v) && isfinite(v->valuedouble) && v->valuedouble>=0 && v->valuedouble<=2147483647 ? (int)v->valuedouble:0;
}
static int item(const cJSON *o,ms_kind kind,ms_item *d) {
    memset(d,0,sizeof(*d));d->kind=kind;
    if(!cJSON_IsObject(o) || !text(o,"id",d->id,sizeof(d->id),1) || !d->id[0] ||
       !text(o,kind==MS_SONG?"title":"name",d->title,sizeof(d->title),0) ||
       !text(o,"artist",d->artist,sizeof(d->artist),0) || (kind==MS_SONG && !text(o,"album",d->album,sizeof(d->album),0)) ||
       !text(o,"albumId",d->album_id,sizeof(d->album_id),1) || !text(o,"coverArt",d->cover,sizeof(d->cover),1)) return 0;
    if(!d->title[0]) snprintf(d->title,sizeof(d->title),"%s",kind==MS_SONG?"Untitled song":"Untitled");
    d->duration=number(o,"duration");d->track=number(o,"track");d->count=number(o,kind==MS_ARTIST?"albumCount":"songCount");return 1;
}
static int array(const cJSON *o,const char *key,ms_kind kind,ms_result *r) {
    const cJSON *a=field(o,key),*v;
    if(!a) return 1;
    if(!cJSON_IsArray(a)) return 0;
    cJSON_ArrayForEach(v,a) {
        if(r->count==MS_MAX_ITEMS) {r->full=1;break;}
        if(!item(v,kind,&r->items[r->count])) return 0;
        r->count++;
    }
    return 1;
}
ms_error ms_parse(const char *json,size_t n,const char *method,ms_result *r) {
    if(!json || !r || !method || n>MS_RESPONSE_MAX || memchr(json,0,n)) return MS_PROTOCOL;
    memset(r,0,sizeof(*r));
    /* Require the complete document; cJSON otherwise accepts trailing garbage. */
    char *copy=malloc(n+1);if(!copy)return MS_LIMIT;memcpy(copy,json,n);copy[n]=0;
    const char *end=NULL;cJSON *root=cJSON_ParseWithLengthOpts(copy,n+1,&end,1);
    if(!root) {free(copy);return MS_PROTOCOL;}
    const cJSON *o=field(root,"subsonic-response"),*status=field(o,"status"); ms_error e=MS_PROTOCOL;
    if(!cJSON_IsObject(o)||!cJSON_IsString(status)) goto done;
    if(strcmp(status->valuestring,"ok")) {
        int code=number(field(o,"error"),"code");e=(code==40||code==41||code==50)?MS_AUTH:MS_PROTOCOL;goto done;
    }
    int ok=1;
    if(!strcmp(method,"getAlbumList2")) {const cJSON *a=field(o,"albumList2");ok=cJSON_IsObject(a)&&array(a,"album",MS_ALBUM,r);}
    else if(!strcmp(method,"getAlbum")) {const cJSON *a=field(o,"album");ok=item(a,MS_ALBUM,&r->parent)&&array(a,"song",MS_SONG,r);}
    else if(!strcmp(method,"getArtist")) {const cJSON *a=field(o,"artist");ok=item(a,MS_ARTIST,&r->parent)&&array(a,"album",MS_ALBUM,r);}
    else if(!strcmp(method,"search3")) {const cJSON *a=field(o,"searchResult3");ok=cJSON_IsObject(a)&&array(a,"artist",MS_ARTIST,r)&&array(a,"album",MS_ALBUM,r)&&array(a,"song",MS_SONG,r);}
    else if(strcmp(method,"ping")) ok=0;
    e=ok?MS_OK:MS_PROTOCOL;
done: cJSON_Delete(root);free(copy);if(e!=MS_OK)memset(r,0,sizeof(*r));return e;
}
static int auth_url(const ms_config *c,const char *method,const char *params,char *url,size_t size) {
    unsigned char random[16],hash[EVP_MAX_MD_SIZE];unsigned len=0;char salt[33],token[33],user[sizeof(c->user)*3];
    FILE *f=fopen("/dev/urandom","rb");if(!f)return 0;int ok=fread(random,1,sizeof(random),f)==sizeof(random);fclose(f);if(!ok)return 0;
    for(int i=0;i<16;i++)sprintf(salt+i*2,"%02x",random[i]);
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();if(!ctx)return 0;
    ok=EVP_DigestInit_ex(ctx,EVP_md5(),NULL)==1 && EVP_DigestUpdate(ctx,c->password,strlen(c->password))==1 && EVP_DigestUpdate(ctx,salt,strlen(salt))==1 && EVP_DigestFinal_ex(ctx,hash,&len)==1;
    EVP_MD_CTX_free(ctx);if(!ok||len!=16)return 0;
    for(int i=0;i<16;i++)sprintf(token+i*2,"%02x",hash[i]);
    if(!ms_encode(c->user,user,sizeof(user)))return 0;
    size_t base=strlen(c->url);while(base && c->url[base-1]=='/')base--;
    int n=snprintf(url,size,"%.*s/rest/%s.view?u=%s&t=%s&s=%s&v=1.16.1&c=K230Launcher&f=json%s%s",(int)base,c->url,method,user,token,salt,params&&*params?"&":"",params?params:"");
    ms_erase(token,sizeof(token));ms_erase(hash,sizeof(hash));return n>0&&(size_t)n<size;
}
typedef struct {ms_cancel_fn cancel;void *data;} cancel_ctx;
static int progress(void *p,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d) {(void)a;(void)b;(void)c;(void)d;cancel_ctx *x=p;return x->cancel&&x->cancel(x->data);}
ms_error ms_transfer(const ms_config *c,const char *method,const char *params,ms_write_fn fn,void *data,ms_cancel_fn cancel,void *cancel_data,long timeout) {
    if(!ms_config_valid(c))return MS_CONFIG;
    char url[4096];if(!auth_url(c,method,params,url,sizeof(url)))return MS_CONFIG;
    CURL *h=curl_easy_init();if(!h){ms_erase(url,sizeof(url));return MS_NETWORK;}
    cancel_ctx x={cancel,cancel_data};
    curl_easy_setopt(h,CURLOPT_URL,url);curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"http,https");
    curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,5L);
    curl_easy_setopt(h,CURLOPT_TIMEOUT,timeout);curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,1L);curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,20L);
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,fn);curl_easy_setopt(h,CURLOPT_WRITEDATA,data);
    curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(h,CURLOPT_XFERINFODATA,&x);
    CURLcode rc=curl_easy_perform(h);long code=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&code);
    curl_easy_cleanup(h);ms_erase(url,sizeof(url));
    if(cancel&&cancel(cancel_data))return MS_CANCELLED;
    if(code==401||code==403)return MS_AUTH;
    return rc==CURLE_OK&&code==200?MS_OK:MS_NETWORK;
}
typedef struct {char *p;size_t n;int limit;} buffer;
static size_t collect(char *p,size_t s,size_t n,void *d) {
    buffer *b=d;if(s && n>MS_RESPONSE_MAX/s){b->limit=1;return 0;}size_t k=s*n;
    if(k>MS_RESPONSE_MAX-b->n){b->limit=1;return 0;}char *v=realloc(b->p,b->n+k+1);if(!v)return 0;
    b->p=v;memcpy(v+b->n,p,k);b->n+=k;v[b->n]=0;return k;
}
ms_error ms_request(const ms_config *c,const char *method,const char *params,ms_result *out,ms_cancel_fn fn,void *d) {
    buffer b={0};ms_error e=ms_transfer(c,method,params,collect,&b,fn,d,15);
    if(b.limit)e=MS_LIMIT;else if(e==MS_OK)e=ms_parse(b.p,b.n,method,out);
    free(b.p);return e;
}
