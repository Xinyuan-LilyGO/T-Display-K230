#include "ui_status_model.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static ui_notification_t records[UI_NOTIFICATION_CAPACITY];
static size_t count;
static uint64_t sequence;
static unsigned generation;
/* Truncate on a UTF-8 boundary; labels never receive a split multibyte tail. */
static void copy_text(char *dst,size_t cap,const char *src) {
    size_t len=strlen(src); if(len>=cap) {
        len=cap-1;
        while(len && (((unsigned char)src[len]&0xc0)==0x80)) --len;
    }
    memcpy(dst,src,len);dst[len]=0;
}
void ui_notification_post(const char *source,const char *text) {
    if(!source || !text || !*text) return;
    pthread_mutex_lock(&lock);
    if(count==UI_NOTIFICATION_CAPACITY) { memmove(records,records+1,(count-1)*sizeof(*records)); --count; }
    ui_notification_t *n=&records[count++]; memset(n,0,sizeof(*n));
    n->sequence=++sequence;n->timestamp=time(NULL);n->unread=1;
    copy_text(n->source,sizeof(n->source),source);copy_text(n->text,sizeof(n->text),text);
    ++generation;pthread_mutex_unlock(&lock);
}
size_t ui_notification_snapshot(ui_notification_t *out,size_t cap,unsigned *gen) {
    pthread_mutex_lock(&lock);size_t n=count<cap?count:cap;
    for(size_t i=0;i<n;++i) out[i]=records[count-i-1];
    if(gen) *gen=generation;
    pthread_mutex_unlock(&lock);return n;
}
void ui_notification_clear(void){pthread_mutex_lock(&lock);count=0;++generation;pthread_mutex_unlock(&lock);}
void ui_notification_mark_read(void){pthread_mutex_lock(&lock);for(size_t i=0;i<count;++i)records[i].unread=0;++generation;pthread_mutex_unlock(&lock);}
unsigned ui_notification_unread(void){unsigned n=0;pthread_mutex_lock(&lock);for(size_t i=0;i<count;++i)n+=records[i].unread!=0;pthread_mutex_unlock(&lock);return n;}
