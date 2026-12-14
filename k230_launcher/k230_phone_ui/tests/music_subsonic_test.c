#include "music_subsonic.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static ms_result r;
static ms_error parse(const char *s,const char *m){return ms_parse(s,strlen(s),m,&r);}
int main(void){
 assert(parse("{\"subsonic-response\":{\"status\":\"ok\"}}","ping")==MS_OK);
 assert(parse("{\"subsonic-response\":{\"status\":\"failed\",\"error\":{\"code\":40}}}","ping")==MS_AUTH);
 assert(parse("{\"subsonic-response\":{\"status\":\"ok\",\"albumList2\":{}}}","getAlbumList2")==MS_OK&&r.count==0);
 assert(parse("{\"subsonic-response\":{\"status\":\"ok\",\"album\":{\"id\":\"a/1\",\"name\":\"专辑\",\"song\":[{\"id\":\"s&1\",\"title\":\"歌曲\",\"duration\":-1},{\"id\":\"2\",\"duration\":1e99}]}}}","getAlbum")==MS_OK&&r.count==2&&r.items[0].duration==0&&r.items[1].duration==0&&!strcmp(r.parent.title,"专辑"));
 assert(parse("{\"subsonic-response\":{\"status\":\"ok\",\"searchResult3\":{\"artist\":[{\"id\":\"a\",\"name\":\"Artist\"}],\"album\":[{\"id\":\"b\",\"name\":\"Album\"}],\"song\":[{\"id\":\"c\",\"title\":\"Song\"}]}}}","search3")==MS_OK&&r.count==3&&r.items[0].kind==MS_ARTIST&&r.items[2].kind==MS_SONG);
 assert(parse("{\"subsonic-response\":{\"status\":\"ok\",\"artist\":{\"id\":\"artist-1\",\"name\":\"Artist\",\"coverArt\":null,\"album\":[{\"id\":\"album-1\",\"name\":\"Album\",\"coverArt\":null}]}}}","getArtist")==MS_OK&&r.count==1&&r.items[0].kind==MS_ALBUM);
 assert(parse("{\"subsonic-response\":{\"status\":\"ok\",\"albumList2\":{\"album\":[{\"id\":\"album/id\",\"name\":\"Home\",\"coverArt\":\"cover&id\",\"albumArt\":\"unused\"},{\"id\":\"no-art\",\"coverArt\":null},{\"id\":\"absent-art\"}]}}}","getAlbumList2")==MS_OK&&r.count==3);
 assert(!strcmp(r.items[0].id,"album/id")&&!strcmp(r.items[0].cover,"cover&id")&&r.items[0].kind==MS_ALBUM&&!r.items[1].cover[0]&&!r.items[2].cover[0]);
 const char *bad[]={"", "[]", "{}", "null", "{", "{\"subsonic-response\":{\"status\":true}}", "{\"subsonic-response\":{\"status\":\"ok\"}}garbage", "{\"subsonic-response\":{\"status\":\"ok\",\"album\":{\"id\":\"a\",\"song\":{}}}}", "{\"subsonic-response\":{\"status\":\"ok\",\"album\":{\"id\":\"a\",\"song\":[{\"title\":\"missing id\"}]}}}"};
 for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);i++)assert(parse(bad[i],"getAlbum")==MS_PROTOCOL);
 char nul[]={'{','}',0,'x'};assert(ms_parse(nul,sizeof(nul),"ping",&r)==MS_PROTOCOL);
 char *large=calloc(1,65536);strcpy(large,"{\"subsonic-response\":{\"status\":\"ok\",\"album\":{\"id\":\"a\",\"song\":[");
 for(int i=0;i<MS_MAX_ITEMS+1;i++)strcat(large,i?",{\"id\":\"s\"}":"{\"id\":\"s\"}");strcat(large,"]}}}");assert(parse(large,"getAlbum")==MS_OK&&r.count==MS_MAX_ITEMS&&r.full);
 strcpy(large,"{\"subsonic-response\":{\"status\":\"ok\",\"album\":{\"id\":\"");memset(large+strlen(large),'a',MS_ID);strcat(large,"\"}}}");assert(parse(large,"getAlbum")==MS_PROTOCOL);free(large);
 char encoded[64];assert(ms_encode("a&b /中",encoded,sizeof(encoded))&&!strcmp(encoded,"a%26b%20%2F%E4%B8%AD"));assert(!ms_encode("abcd",encoded,4));
 ms_config cfg={.url="https://music.example.com/subpath",.user="fixture",.password="fixture"};assert(ms_config_valid(&cfg));
 const char *urls[]={"ftp://example.com","https://user@example.com","http://example.com?x=1","https://example.com/#fragment","http:///", "http://bad host", "http://example.com\\rest"};for(size_t i=0;i<sizeof(urls)/sizeof(urls[0]);i++){snprintf(cfg.url,sizeof(cfg.url),"%s",urls[i]);assert(!ms_config_valid(&cfg));}
 const char *seed="{\"subsonic-response\":{\"status\":\"ok\",\"albumList2\":{\"album\":[{\"id\":\"a\",\"name\":\"Album\"}]}}}";size_t len=strlen(seed);
 for(size_t i=0;i<len;i++)assert(ms_parse(seed,i,"getAlbumList2",&r)!=MS_OK);
 for(size_t i=0;i<len;i++){char copy[256];strcpy(copy,seed);copy[i]=(char)(i%127+1);ms_parse(copy,len,"getAlbumList2",&r);}
 puts("Subsonic parser: UTF-8, categories, auth errors, bounds, malformed input, truncation and mutation PASS");return 0;
}
