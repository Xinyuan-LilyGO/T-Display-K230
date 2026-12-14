#include "ui_minecraft.h"
#include "ui_theme.h"
#include <stdint.h>
#include <string.h>

typedef struct {
    lv_obj_t *strip, *dashboard, *weather[3];
    lv_timer_t *timer;
    uint32_t elapsed, last_tick;
} chase_t;
static chase_t home;
typedef struct label_binding { struct label_binding *next; lv_obj_t *obj; } label_binding_t;
static label_binding_t *labels;
static void label_deleted(lv_event_t *e)
{
    label_binding_t **p=&labels;
    while(*p) {label_binding_t *b=*p;if(b->obj==lv_event_get_target(e)){*p=b->next;lv_free(b);}else p=&b->next;}
}
void ui_minecraft_grid_label(lv_obj_t *label)
{
    label_binding_t *b=lv_malloc(sizeof(*b));if(!b)return;
    b->obj=label;b->next=labels;labels=b;
    lv_obj_set_local_style_prop(label,LV_STYLE_TEXT_COLOR,
        (lv_style_value_t){.color=lv_color_hex(0xECEEDD)},LV_STATE_USER_4);
    lv_obj_set_state(label,LV_STATE_USER_4,ui_theme_current()==UI_THEME_MINECRAFT);
    lv_obj_add_event_cb(label,label_deleted,LV_EVENT_DELETE,NULL);
}

static void rect(lv_layer_t *l,int x,int y,int w,int h,uint32_t color)
{
    if(w<=0 || h<=0)return;
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
    lv_area_t a={x,y,x+w-1,y+h-1};
    d.bg_color=lv_color_hex(color); d.bg_opa=LV_OPA_COVER;
    lv_draw_rect(l,&d,&a);
}

static void polygon(lv_layer_t *l,const lv_point_t *p,int n,uint32_t color)
{
    for(int i=1;i<n-1;i++) {
        lv_draw_triangle_dsc_t d;lv_draw_triangle_dsc_init(&d);
        d.p[0].x=p[0].x; d.p[0].y=p[0].y;
        d.p[1].x=p[i].x; d.p[1].y=p[i].y;
        d.p[2].x=p[i+1].x; d.p[2].y=p[i+1].y;
        d.color=lv_color_hex(color);lv_draw_triangle(l,&d);
    }
}

static void cube(lv_layer_t *l,int x,int y,int size)
{
    int h=size/4;
    lv_point_t top[]={{x,y+h},{x+size/2,y},{x+size,y+h},{x+size/2,y+2*h}};
    lv_point_t left[]={{x,y+h},{x+size/2,y+2*h},{x+size/2,y+4*h},{x,y+3*h}};
    lv_point_t right[]={{x+size/2,y+2*h},{x+size,y+h},{x+size,y+3*h},{x+size/2,y+4*h}};
    polygon(l,top,4,0x80B347);polygon(l,left,4,0x795A37);polygon(l,right,4,0x5C402C);
    rect(l,x,y+h+1,size/2,h/2,0x61983A);
    rect(l,x+size/2,y+2*h+1,size/3,h/2,0x4A7930);
}

uint32_t ui_minecraft_ink(int index)
{
    static const uint32_t ink[]={0xE8F3D6,0xFFE1A0,0xE8F3D6};
    unsigned i=index<0?(unsigned)(-(int64_t)index):(unsigned)index;
    return ink[i%3];
}

void ui_minecraft_wallpaper(lv_event_t *e)
{
    lv_obj_t *o=lv_event_get_target(e);lv_layer_t *l=lv_event_get_layer(e);
    int w=lv_display_get_horizontal_resolution(lv_obj_get_display(o));
    int h=lv_display_get_vertical_resolution(lv_obj_get_display(o));
    rect(l,0,0,w,h,0x75B8DF);
    rect(l,0,h/3,w,h*2/3,0x9ACDDF);
    rect(l,w*3/4,66,170,8,0xDBEDF0);
    rect(l,w*3/4+34,58,102,8,0xDBEDF0);
    /* Stepped distant hills and a repeating grass/dirt edge. */
    for(int x=0;x<w;x+=56) {
        int y=h*2/3-22+(x/56%5)*18;
        rect(l,x,y,56,h-y,0x759E79);
        rect(l,x,h*4/5+(x/56%3)*11,56,h/5,0x557C51);
    }
    rect(l,0,h-28,w,10,0x5F903D);rect(l,0,h-18,w,18,0x795333);
    static const uint32_t dirt[]={0x976A40,0x654831,0x88603D,0xAD7D47};
    for(int y=h-28;y<h;y+=6)for(int x=0;x<w;x+=8) {
        unsigned n=(unsigned)(x/8*17+y*31);
        rect(l,x,y,8,6,y<h-18 ? (n%3?0x739E43:0x8EB953) : dirt[n%4]);
    }
}

void ui_minecraft_status(lv_event_t *e)
{
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);
    lv_layer_t *l=lv_event_get_layer(e);
    rect(l,a.x1,a.y1,lv_area_get_width(&a),lv_area_get_height(&a),0x252C27);
    rect(l,a.x1,a.y2-2,lv_area_get_width(&a),3,0x8AA658);
    cube(l,a.x1+28,a.y1+8,44);
    if(lv_area_get_width(&a)>900) {
        lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);
        d.text="T-DISPLAY-K230";d.font=&lv_font_montserrat_14;d.color=lv_color_hex(0xE9EDDB);
        lv_area_t text={a.x1+84,a.y1+17,a.x1+310,a.y1+42};lv_draw_label(l,&d,&text);
    }
}

void ui_minecraft_dashboard(lv_event_t *e)
{
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);lv_layer_t *l=lv_event_get_layer(e);
    int w=lv_area_get_width(&a),h=lv_area_get_height(&a);
    rect(l,a.x1,a.y1,w,h,0x28372D);
    rect(l,a.x1+2,a.y1+2,w-4,h-4,0xC2B894);
    rect(l,a.x1+8,a.y1+8,w-16,h-16,0xE3DABE);
    rect(l,a.x1+15,a.y1+15,w-30,h-30,0xF0E8CF);
    rect(l,a.x1+2,a.y1+2,w-4,5,0xF8F0D8);
    rect(l,a.x2-6,a.y1+7,5,h-9,0xA79E81);
    cube(l,a.x2-78,a.y1+34,44);
    if(h>300) {
        int ground=a.y1+h-110;
        rect(l,a.x1+23,ground,w-46,4,0x7D693E);
        for(int x=a.x1+23;x<a.x2-22;x+=6) {
            rect(l,x,ground-3,6,3,((x/6)%3)?0x68933D:0x9AB84F);
            if((x/6)%7==0)rect(l,x,ground-8,3,5,0x789A3F);
        }
    }
}

void ui_minecraft_grid(lv_event_t *e)
{
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);lv_layer_t *l=lv_event_get_layer(e);
    int w=lv_area_get_width(&a),h=lv_area_get_height(&a);
    rect(l,a.x1,a.y1,w,h,0x252F28);rect(l,a.x1+2,a.y1+2,w-4,h-4,0x515E50);
    rect(l,a.x1+8,a.y1+8,w-16,h-16,0x3E493E);
    rect(l,a.x1+16,a.y1+16,w-32,h-24,0x343E34);
    rect(l,a.x1+2,a.y1+2,w-4,5,0x85937F);
    rect(l,a.x2-7,a.y1+7,6,h-9,0x222D25);
}

void ui_minecraft_icon(lv_event_t *e)
{
    intptr_t data=(intptr_t)lv_event_get_user_data(e);int index=data>>1;
    unsigned k=(unsigned)(index<0?-(int64_t)index:index)%3;
    static const uint32_t base[]={0x8C9D8D,0x897A52,0x698656};
    static const uint32_t rim[]={0xCEDBC8,0xB6A479,0xA8C58D};
    static const uint32_t dark[]={0x566556,0x574B32,0x3C5B36};
    static const uint32_t grain_dark[]={0x7D8D7E,0x7A6C4B,0x5D784C};
    static const uint32_t grain_light[]={0x97A793,0x97865D,0x76935F};
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);lv_layer_t *l=lv_event_get_layer(e);
    int size=lv_area_get_width(&a),p=size/16;
    if(p<1)p=1;
    rect(l,a.x1,a.y1,size,size,0x26352A);
    rect(l,a.x1+2,a.y1+2,size-4,size-4,dark[k]);
    rect(l,a.x1+5,a.y1+5,size-10,size-10,base[k]);
    for(int y=0;y<10;y++)for(int x=0;x<10;x++) {
        unsigned n=(unsigned)x*73856093u ^ (unsigned)y*19349663u ^ (unsigned)index*83492791u;
        n^=n>>13;n*=1274126177u;n^=n>>16;
        if(n%4<2)rect(l,a.x1+8+x*(size-16)/10,a.y1+8+y*(size-16)/10,
                      (size-16)/10+1,(size-16)/10+1,n%4?grain_light[k]:grain_dark[k]);
    }
    rect(l,a.x1+2,a.y1+2,size-4,4,rim[k]);
    rect(l,a.x1+2,a.y1+2,4,size-4,rim[k]);
    rect(l,a.x2-5,a.y1+6,4,size-8,dark[k]);
    rect(l,a.x1+6,a.y2-5,size-8,4,dark[k]);
}

uint32_t ui_minecraft_cycle_ms(int right)
{
    if(right<100)right=100;
    return 11200u+(uint32_t)(right+10-80)*1000u/52u;
}

void ui_minecraft_pose(uint32_t ms,int right,ui_minecraft_pose_t *p)
{
    memset(p,0,sizeof(*p));ms%=ui_minecraft_cycle_ms(right);
    int frame=(ms/120)%4;
    p->steve.frame=p->pig.frame=p->creeper.frame=p->ocelot.frame=frame;
    p->steve.direction=p->pig.direction=p->creeper.direction=-1;p->ocelot.direction=1;
    if(ms<4500) {
        p->phase=0;int step=(int)ms*52/1000;
        p->steve.x=80-step;p->pig.x=148-step;p->creeper.x=245-step;
        p->steve.visible=p->steve.x+40>0;p->pig.visible=p->pig.x+48>0;p->creeper.visible=1;
    } else if(ms<5200) {
        p->phase=1;p->creeper.x=11;p->creeper.visible=1;
    } else if(ms<11200) {
        p->phase=2;int step=(int)(ms-5200)*72/1000;
        p->creeper.direction=1;p->creeper.x=11+step;p->ocelot.x=-64+step;
        p->creeper.visible=p->creeper.x<right;
        p->ocelot.visible=p->ocelot.x+56>0 && p->ocelot.x<right;
    } else {
        p->phase=3;int step=(int)(ms-11200)*52/1000;
        p->steve.x=right+10-step;p->pig.x=right+78-step;p->creeper.x=right+175-step;
        p->steve.visible=p->steve.x<right;p->pig.visible=p->pig.x<right;p->creeper.visible=p->creeper.x<right;
    }
}

/* All sprites face right in local coordinates. Mirroring every rectangle,
 * including eyes, snouts and alternating feet, keeps facing tied to velocity. */
typedef struct {lv_layer_t *l;int x,y,w,direction;} sprite_t;
static void pixel(sprite_t *s,int x,int y,int w,int h,uint32_t c)
{
    if(s->direction<0)x=s->w-x-w;
    rect(s->l,s->x+x*2,s->y+y*2,w*2,h*2,c);
}
static void steve(lv_layer_t *l,int x,int ground,int direction,int frame)
{
    sprite_t s={l,x,ground-64,20,direction};
    static const int step[]={-2,-1,2,1};int leg=step[frame];
    pixel(&s,5,23,5,7,0x493B80);pixel(&s,10,23,4,7,0x6552A0);
    pixel(&s,5-leg,27,4,5,0x493B80);pixel(&s,10+leg,27,4,5,0x6552A0);
    pixel(&s,4-leg,30,5,2,0x4B443D);pixel(&s,10+leg,30,5,2,0x625649);
    pixel(&s,3,14,14,10,0x2CA6AD);pixel(&s,4,15,3,8,0x247F85);
    pixel(&s,2+leg,17,4,7,0xB97D59);pixel(&s,14-leg,16,4,7,0xD89A6A);
    pixel(&s,5,0,12,12,0xB67A54);pixel(&s,5,0,12,4,0x644831);
    pixel(&s,5,3,3,6,0x644831);pixel(&s,10,5,7,4,0xD99F70);
    pixel(&s,15,6,2,2,0xDCE8E4);pixel(&s,16,6,1,2,0x3E5E82);
    pixel(&s,15,9,3,2,0x925B3E);pixel(&s,11,11,5,3,0xA46C49);
}
static void pig(lv_layer_t *l,int x,int ground,int direction,int frame)
{
    sprite_t s={l,x,ground-32,24,direction};static const int step[]={-2,-1,2,1};int leg=step[frame];
    pixel(&s,4-leg,11,3,5,0xAD6070);pixel(&s,16+leg,11,3,5,0xBE7080);
    pixel(&s,5+leg,12,3,4,0xE09AA1);pixel(&s,18-leg,12,3,4,0xE09AA1);
    pixel(&s,2,4,17,9,0xD88696);pixel(&s,3,4,15,2,0xECA3AC);
    pixel(&s,16,2,8,10,0xE29AA5);pixel(&s,18,0,3,3,0xD88999);
    pixel(&s,22,5,2,2,0x3C3F32);pixel(&s,22,8,2,3,0xB96E7A);
    pixel(&s,0,6,2,4,0xBF7181);pixel(&s,7,6,3,2,0xE9A4AC);pixel(&s,12,6,3,2,0xE9A4AC);
}
static void creeper(lv_layer_t *l,int x,int ground,int direction,int frame)
{
    sprite_t s={l,x,ground-56,16,direction};static const int step[]={-2,-1,2,1};int leg=step[frame];
    pixel(&s,3-leg,22,5,6,0x4D7E2E);pixel(&s,9+leg,22,5,6,0x65953B);
    pixel(&s,2-leg,26,6,2,0x355C26);pixel(&s,9+leg,26,6,2,0x355C26);
    pixel(&s,5,11,8,13,0x72A63D);pixel(&s,6,13,3,4,0x8FB74B);pixel(&s,10,18,3,4,0x46782D);
    pixel(&s,1,0,15,13,0x72A63D);pixel(&s,2,1,4,3,0x9BC256);pixel(&s,9,2,4,3,0x537F30);
    pixel(&s,4,5,4,4,0x294D22);pixel(&s,11,5,4,4,0x294D22);
    pixel(&s,8,8,3,4,0x294D22);pixel(&s,6,10,2,3,0x294D22);pixel(&s,11,10,2,3,0x294D22);
}
static void ocelot(lv_layer_t *l,int x,int ground,int direction,int frame)
{
    sprite_t s={l,x,ground-36,28,direction};static const int step[]={-2,-1,2,1};int leg=step[frame];
    pixel(&s,8-leg,11,3,7,0xBC893D);pixel(&s,19+leg,11,3,7,0xBC893D);
    pixel(&s,9+leg,12,3,6,0xE7BC68);pixel(&s,22-leg,12,3,6,0xE7BC68);
    pixel(&s,0,6,9,3,0xCE9C4D);pixel(&s,0,3,3,4,0x9B6B32);
    pixel(&s,7,6,17,8,0xDCAE59);pixel(&s,19,2,9,9,0xE5B969);
    pixel(&s,20,0,3,3,0x9A7037);pixel(&s,25,0,3,3,0x9A7037);
    pixel(&s,26,5,2,2,0x4D5D32);pixel(&s,26,8,2,2,0xF3DCA3);
    static const unsigned char spots[][2]={{9,7},{13,10},{17,7},{20,11},{23,3},{7,11}};
    for(unsigned i=0;i<sizeof(spots)/sizeof(spots[0]);i++)pixel(&s,spots[i][0],spots[i][1],2,2,0x8D6B34);
}

static void draw_chase(lv_event_t *e)
{
    if(ui_theme_current()!=UI_THEME_MINECRAFT)return;
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);lv_layer_t *l=lv_event_get_layer(e);
    ui_minecraft_pose_t p;ui_minecraft_pose(home.elapsed,lv_area_get_width(&a),&p);
    int ground=a.y2+1;
    if(p.steve.visible)steve(l,a.x1+p.steve.x,ground,p.steve.direction,p.steve.frame);
    if(p.pig.visible)pig(l,a.x1+p.pig.x,ground,p.pig.direction,p.pig.frame);
    if(p.creeper.visible)creeper(l,a.x1+p.creeper.x,ground,p.creeper.direction,p.creeper.frame);
    if(p.ocelot.visible)ocelot(l,a.x1+p.ocelot.x,ground,p.ocelot.direction,p.ocelot.frame);
}
static void advance(lv_timer_t *timer)
{
    (void)timer;
    if(!home.strip || ui_theme_current()!=UI_THEME_MINECRAFT)return;
    uint32_t now=lv_tick_get();home.elapsed+=now-home.last_tick;home.last_tick=now;
    home.elapsed%=ui_minecraft_cycle_ms(lv_obj_get_width(home.strip));
    lv_obj_invalidate(home.strip);
}
static void strip_deleted(lv_event_t *e)
{
    (void)e;
    if(home.timer)lv_timer_delete(home.timer);
    memset(&home,0,sizeof(home));
}
void ui_minecraft_home_leave(void)
{
    if(home.strip)lv_obj_delete(home.strip);
}
void ui_minecraft_apply(void)
{
    int active=ui_theme_current()==UI_THEME_MINECRAFT;
    for(label_binding_t *b=labels;b;b=b->next)lv_obj_set_state(b->obj,LV_STATE_USER_4,active);
    if(!home.strip)return;
    lv_obj_set_flag(home.strip,LV_OBJ_FLAG_HIDDEN,!active);
    /* The 112 px icon starts at summary y=3. Keep its entire canvas inside
     * that parent's clip; leave room below it for the temperature and city,
     * and above the unchanged chase strip. Other skins use the base layout. */
    static const int weather_y[]={-3,-8,-20};
    for(int i=0;i<3;i++)if(home.weather[i])
        lv_obj_set_style_translate_y(home.weather[i],active?weather_y[i]:0,0);
    home.last_tick=lv_tick_get();
    if(home.timer) {if(active)lv_timer_resume(home.timer);else lv_timer_pause(home.timer);}
}
void ui_minecraft_home_bind(lv_obj_t *page,lv_obj_t *dashboard,
                            lv_obj_t *weather,lv_obj_t *temperature,lv_obj_t *city)
{
    ui_minecraft_home_leave();lv_obj_update_layout(dashboard);
    home.dashboard=dashboard;home.weather[0]=weather;home.weather[1]=temperature;home.weather[2]=city;
    home.strip=lv_obj_create(page);lv_obj_remove_style_all(home.strip);
    /* The page owns this strip rather than the card: its left edge reaches
     * screen x=0 while the card's right edge remains a hard clipping boundary.
     * The 66 px band ends above BATTERY and below the translated city label. */
    lv_obj_set_pos(home.strip,0,lv_obj_get_y(dashboard)+lv_obj_get_height(dashboard)-110-66);
    lv_obj_set_size(home.strip,lv_obj_get_x(dashboard)+lv_obj_get_width(dashboard),66);
    lv_obj_clear_flag(home.strip,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(home.strip,draw_chase,LV_EVENT_DRAW_MAIN,NULL);
    lv_obj_add_event_cb(home.strip,strip_deleted,LV_EVENT_DELETE,NULL);
    home.last_tick=lv_tick_get();home.timer=lv_timer_create(advance,30,NULL);
    ui_minecraft_apply();
}
