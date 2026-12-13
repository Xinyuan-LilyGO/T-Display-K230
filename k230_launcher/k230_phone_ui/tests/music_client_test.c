#include "music_subsonic.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static size_t discard(char *p,size_t s,size_t n,void *d){(void)p;(void)d;return s*n;}
static int cancel(void *data){return *(int *)data;}
int main(int argc,char **argv){assert(argc==2);ms_config c={.user="fixture & user",.password="fixture-password"};ms_result r;char base[512];snprintf(base,sizeof(base),"%s",argv[1]);
 const char *paths[]={"ok","auth","malformed","oversized","redirect"};ms_error want[]={MS_OK,MS_AUTH,MS_PROTOCOL,MS_LIMIT,MS_NETWORK};
 for(unsigned i=0;i<sizeof(want)/sizeof(want[0]);i++){snprintf(c.url,sizeof(c.url),"%.480s/%s",base,paths[i]);assert(ms_request(&c,"ping","",&r,NULL,NULL)==want[i]);}
 snprintf(c.url,sizeof(c.url),"%.480s/ok",base);for(int i=0;i<3;i++)assert(ms_request(&c,"ping","",&r,NULL,NULL)==MS_OK);
 char id[128],params[160];assert(ms_encode("cover/& +?中",id,sizeof(id)));snprintf(params,sizeof(params),"id=%s&size=320",id);
 assert(ms_transfer(&c,"getCoverArt",params,discard,NULL,NULL,NULL,15)==MS_OK);
 int stop=1;assert(ms_request(&c,"ping","",&r,cancel,&stop)==MS_CANCELLED);
 puts("Subsonic HTTP: salted token, escaping, auth failure, malformed/oversized response, redirects and cancellation PASS");return 0;}
