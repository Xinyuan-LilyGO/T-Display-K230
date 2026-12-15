#include "ui_backup.h"
#include "app_backup.h"
#include "ui_input.h"
#include "ui_i18n.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static int busy,result,operation;
static char archive[512]="/root/backups/latest.k230backup";
static lv_obj_t *status,*path_button;
#if K230_PAGE_SMOKE_TEST
static lv_obj_t *test_export,*test_import;
#endif
static lv_timer_t *timer;
static void *run(void *unused)
{
    (void)unused;
    mkdir("/root/backups",0700);
    const char *source="/root";
#if K230_PAGE_SMOKE_TEST
    if(getenv("K230_BACKUP_TEST_ROOT"))source=getenv("K230_BACKUP_TEST_ROOT");
#endif
    int rc=operation?app_backup_import(source,archive):app_backup_export(source,archive);
    pthread_mutex_lock(&lock);result=rc?rc:operation?2:1;busy=0;pthread_mutex_unlock(&lock);
    return NULL;
}
static void update(lv_timer_t *unused)
{
    (void)unused;pthread_mutex_lock(&lock);int b=busy,r=result;pthread_mutex_unlock(&lock);
    if(status)lv_label_set_text(status,ui_tr(b?"Working...":r<0?"Backup operation failed. Check file and free space.":r==2?"Restore complete. Restart the device to apply settings.":r==1?"Backup saved. Copy it to your computer using MTP.":"Ready"));
}
static void start(lv_event_t *e)
{
    pthread_mutex_lock(&lock);if(busy){pthread_mutex_unlock(&lock);return;}
    operation=(int)(intptr_t)lv_event_get_user_data(e);busy=1;result=0;pthread_mutex_unlock(&lock);
    pthread_t worker;if(pthread_create(&worker,NULL,run,NULL)){pthread_mutex_lock(&lock);busy=0;result=-1;pthread_mutex_unlock(&lock);}else pthread_detach(worker);
    update(NULL);
}
static void set_path(const char *value,void *unused)
{
    (void)unused;pthread_mutex_lock(&lock);
    if(!busy){snprintf(archive,sizeof(archive),"%s",value);if(path_button)lv_label_set_text(lv_obj_get_child(path_button,0),archive);}
    pthread_mutex_unlock(&lock);
}
static void edit_path(lv_event_t *e)
{
    (void)e;pthread_mutex_lock(&lock);int b=busy;pthread_mutex_unlock(&lock);if(b)return;
    ui_input_dialog_config_t c={0};c.title="Backup file";c.initial_text=archive;c.max_length=sizeof(archive)-1;c.submit_text="OK";c.submit_cb=set_path;ui_input_dialog_open(&c);
}
static lv_obj_t *button(lv_obj_t *body,int y,const char *caption,lv_event_cb_t cb,int action)
{
    lv_obj_t *b=ui_command_button(body,24,y,ui_screen_width()-96,caption,0x25C281);
    lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,(void *)(intptr_t)action);return b;
}
void ui_backup_create(lv_obj_t *scr)
{
#if K230_PAGE_SMOKE_TEST
    const char *test_archive=getenv("K230_BACKUP_TEST_ARCHIVE");
    if(test_archive)snprintf(archive,sizeof(archive),"%s",test_archive);
#endif
    ui_create_header(scr,"Backup & restore");lv_obj_t *body=ui_page_body(scr,144);
    lv_obj_t *help=ui_label(body,"Back up Home Assistant, music settings, NES and Game Boy ROMs and saves. Backups contain private server credentials.",&lv_font_montserrat_22,0xF2F5F8);
    lv_obj_set_pos(help,24,8);lv_obj_set_width(help,ui_screen_width()-96);lv_label_set_long_mode(help,LV_LABEL_LONG_WRAP);
    lv_obj_update_layout(help);int y=lv_obj_get_height(help)+32;
    path_button=button(body,y,archive,edit_path,0);
    lv_obj_t *export_button=button(body,y+84,"Export backup",start,0);
    lv_obj_t *import_button=button(body,y+168,"Import backup and replace application data",start,1);
#if K230_PAGE_SMOKE_TEST
    test_export=export_button;test_import=import_button;
#else
    (void)export_button;(void)import_button;
#endif
    status=ui_label(body,"",&lv_font_montserrat_20,0x25C281);lv_obj_set_pos(status,24,y+252);lv_obj_set_width(status,ui_screen_width()-96);lv_label_set_long_mode(status,LV_LABEL_LONG_WRAP);
    update(NULL);timer=lv_timer_create(update,200,NULL);
}
void ui_backup_cleanup(void)
{
    if(timer)lv_timer_delete(timer);timer=NULL;status=path_button=NULL;
}

#if K230_PAGE_SMOKE_TEST
void ui_backup_test_tick(void)
{
    FILE *f=fopen("/tmp/k230-backup-command","r");int action;
    if(f){int n=fscanf(f,"%d",&action);fclose(f);unlink("/tmp/k230-backup-command");
        if(n==1&&status)lv_obj_send_event(action?test_import:test_export,LV_EVENT_CLICKED,NULL);
    }
}
#endif
