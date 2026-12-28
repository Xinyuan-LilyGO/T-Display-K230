#include "ui_aquarium.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#define STEP_MS 40
#define FISH_COUNT 7
#define FOOD_MAX 128
#define TAU 6.28318530718f
#define MAX_SPEED 0.215f
#define MAX_ACCEL 0.018f
#define MAX_TURN 0.16f

typedef struct {
    float x, y;
    float vx, vy;
    float heading;
    float visual_heading;
    float turn_rate;
    int facing;
    float draw_side;
    float target_x, target_y;
    unsigned respond_at;
    unsigned leave_at;
    bool responding;
    int target_food;
    unsigned target_food_id;
} fish_state_t;

typedef struct {
    bool active;
    unsigned id;
    float x, y;
    float vx, vy;
    float drift;
    unsigned born;
    unsigned settled_at;
    int target_fish;
    unsigned group;
} food_particle_t;

typedef struct {
    lv_obj_t *tank;
    lv_timer_t *timer;
    unsigned tick;
    unsigned next_food_id;
    unsigned eaten_total, exhausted_total;
    bool night;
    bool daylight_valid;
    bool edge_tracking;
    bool edge_cancel_click;
    bool edge_back_pending;
    int edge_start_x, edge_start_y;
    fish_state_t fish[FISH_COUNT];
    food_particle_t food[FOOD_MAX];
} aquarium_t;

typedef struct {
    lv_layer_t *layer;
    lv_area_t area;
    int w, h, scale;
    float time;
} view_t;

typedef struct { float x, y; } point_t;

static aquarium_t tank;
/* LVGL can finish dispatching the input event that started a page change
 * after app_nav_back() returns.  Keep lifecycle state outside tank because
 * cleanup deliberately clears that structure. */
static unsigned aquarium_generation;
static bool aquarium_closing;
static const float fish_sizes[FISH_COUNT]={.126f,.165f,.107f,.189f,.138f,.119f,.181f};

static bool aquarium_is_active(void)
{
    return !aquarium_closing && tank.tank != NULL;
}

static bool aquarium_event_is_current(lv_event_t *event)
{
    return event != NULL && aquarium_is_active() &&
           lv_event_get_target(event) == tank.tank;
}

static bool aquarium_timer_is_current(const lv_timer_t *timer)
{
    return timer != NULL && aquarium_is_active() && timer == tank.timer &&
           (unsigned)(uintptr_t)lv_timer_get_user_data((lv_timer_t *)timer) ==
               aquarium_generation;
}

static int browser_hour(void)
{
    time_t now = time(NULL);
    struct tm local;
    if(now < 0 || localtime_r(&now, &local) == NULL) return 12;
    return local.tm_hour;
}

static bool browser_night(void)
{
    int hour = browser_hour();
    return !(hour >= 6 && hour < 18);
}

static float clampf(float value, float low, float high)
{
    return value < low ? low : value > high ? high : value;
}

static float wrap_angle(float value)
{
    while(value > 3.14159265f) value -= TAU;
    while(value < -3.14159265f) value += TAU;
    return value;
}

static void fish_mouth_normalized(const fish_state_t *f, int index, int width,
                                  int height, float *mx, float *my)
{
    float body=((float)(width<height?width:height)/(float)width)*fish_sizes[index]*.52f;
    float body_y=body*(float)width/(float)(height>0?height:1);
    float tilt=atan2f(sinf(f->visual_heading), fabsf(cosf(f->visual_heading))+.0001f);
    float side=f->draw_side; if(fabsf(side)<.50f) side=side>=0.f?.50f:-.50f;
    *mx=f->x+side*cosf(tilt)*body*.54f;
    *my=f->y+sinf(tilt)*body_y*.54f;
}

static void box(const view_t *v, int x, int y, int w, int h, int radius,
                uint32_t ink, lv_opa_t alpha, uint32_t border, int stroke)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = radius;
    d.bg_color = lv_color_hex(ink);
    d.bg_opa = alpha;
    d.border_width = stroke;
    d.border_color = lv_color_hex(border);
    d.border_opa = LV_OPA_70;
    lv_area_t a = {v->area.x1 + x, v->area.y1 + y,
                   v->area.x1 + x + w - 1, v->area.y1 + y + h - 1};
    lv_draw_rect(v->layer, &d, &a);
}

static void line(const view_t *v, float x1, float y1, float x2, float y2,
                 int width, uint32_t ink, lv_opa_t alpha)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1 = (lv_point_precise_t){v->area.x1 + x1, v->area.y1 + y1};
    d.p2 = (lv_point_precise_t){v->area.x1 + x2, v->area.y1 + y2};
    d.width = width;
    d.color = lv_color_hex(ink);
    d.opa = alpha;
    d.round_start = d.round_end = 1;
    lv_draw_line(v->layer, &d);
}

static void triangle(const view_t *v, point_t a, point_t b, point_t c,
                     uint32_t ink, lv_opa_t alpha)
{
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.p[0] = (lv_point_precise_t){v->area.x1 + a.x, v->area.y1 + a.y};
    d.p[1] = (lv_point_precise_t){v->area.x1 + b.x, v->area.y1 + b.y};
    d.p[2] = (lv_point_precise_t){v->area.x1 + c.x, v->area.y1 + c.y};
    d.color = lv_color_hex(ink);
    d.opa = alpha;
    lv_draw_triangle(v->layer, &d);
}

static void dot(const view_t *v, int x, int y, int diameter,
                uint32_t ink, lv_opa_t alpha)
{
    box(v, x - diameter / 2, y - diameter / 2, diameter, diameter,
        LV_RADIUS_CIRCLE, ink, alpha, 0, 0);
}

static void water(const view_t *v)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = 0;
    d.bg_opa = LV_OPA_COVER;
    d.bg_grad.dir = LV_GRAD_DIR_VER;
    d.bg_grad.stops_count = 2;
    d.bg_grad.stops[0] = (lv_grad_stop_t){.color=lv_color_hex(tank.night ? 0x15345C : 0x1F777A),
                                         .frac=0, .opa=LV_OPA_COVER};
    d.bg_grad.stops[1] = (lv_grad_stop_t){.color=lv_color_hex(tank.night ? 0x0A1127 : 0x091E29),
                                         .frac=255, .opa=LV_OPA_COVER};
    lv_draw_rect(v->layer, &d, &v->area);

    uint32_t light = tank.night ? 0x9FAEFF : 0xA4F5CB;
    static const float beams[][3] = {{.15f,.23f,.29f},{.33f,.45f,.53f},
                                     {.50f,.60f,.77f},{.70f,.77f,.88f}};
    for(unsigned i = 0; i < sizeof(beams) / sizeof(beams[0]); ++i) {
        float x = v->w * (beams[i][0] + .015f * sinf(v->time * .55f + i));
        float end = v->w * beams[i][2];
        float height = v->h * (.68f + .055f * i);
        triangle(v,(point_t){x,25},(point_t){v->w*beams[i][1],25},
                 (point_t){end,height},light,tank.night ? 12 : 19);
        triangle(v,(point_t){x+v->w*.023f,28},
                 (point_t){v->w*(beams[i][1]-.018f),28},
                 (point_t){end,height*.68f},light,tank.night ? 10 : 16);
    }
    for(int strand = 0; strand < 4; ++strand) {
        for(int x = 26; x + 20 < v->w - 26; x += 20) {
            float phase = x*.027f + v->time*(1.2f-strand*.12f) + strand*1.6f;
            int y = 26 + strand*9;
            line(v,x,y+4*sinf(phase),x+20,y+4*sinf(phase+.54f),
                 strand == 0 ? 2 : 1,light,strand == 0 ? 110 : 42);
        }
    }
    for(int i = 0; i < 28; ++i) {
        int x = 20 + (i*199+81) % (v->w-40);
        int y = 45 + (i*79+67) % (v->h-115);
        dot(v,x+4*sinf(v->time*.7f+i),y,i%5==0?3:2,light,28+i%5*9);
    }
}

static void stone(const view_t *v, int x, int y, int width, int height, bool front)
{
    point_t a={x-width*.53f,y}, b={x-width*.37f,y-height*.70f};
    point_t c={x-width*.11f,y-height}, d={x+width*.29f,y-height*.80f};
    point_t e={x+width*.57f,y}, f={x+width*.13f,y-height*.52f};
    uint32_t top=tank.night?0x293E61:front?0x3C6969:0x276266;
    uint32_t shadow=tank.night?0x182640:front?0x18363C:0x20454E;
    triangle(v,a,b,f,shadow,LV_OPA_COVER); triangle(v,b,c,f,top,LV_OPA_COVER);
    triangle(v,c,d,f,top,LV_OPA_COVER); triangle(v,d,e,f,shadow,LV_OPA_COVER);
    triangle(v,a,e,f,shadow,LV_OPA_COVER);
    line(v,b.x,b.y,c.x,c.y,2,0x9FC6AF,tank.night?42:89);
    line(v,c.x,c.y,d.x,d.y,2,0x9FC6AF,tank.night?28:62);
}

static void plants(const view_t *v, int x, int y, int height, int number, bool front)
{
    for(int i=0;i<number;++i) {
        int reach=height*(66+(i*23)%34)/100;
        float slope=(i-(number-1)*.5f)*reach*.155f;
        float sway=sinf(v->time*.75f+i*.85f+x*.02f)*reach*.11f;
        uint32_t ink=tank.night?(front?0x356C6E:0x21505A):
            (front?(i%2?0x4D9271:0x50A283):0x2D7D77);
        point_t prev={x+i*5,y};
        for(int j=1;j<=6;++j) {
            float k=j/6.f; point_t now={x+i*5+slope*k+sway*k*k,y-reach*k};
            line(v,prev.x,prev.y,now.x,now.y,j<4?3:2,ink,LV_OPA_80);
            if(j>1) {
                int side=j%2==0?1:-1, span=reach*(7-j)/22;
                triangle(v,prev,now,(point_t){now.x+side*span,now.y-span*.52f},
                         ink,front?LV_OPA_90:LV_OPA_60);
            }
            prev=now;
        }
    }
}

static void bed(const view_t *v)
{
    int y=v->h-36, s=v->scale;
    box(v,12,y-16,v->w-24,38,14,tank.night?0x18263D:0x274C4E,LV_OPA_COVER,0,0);
    plants(v,v->w*.18f,y,s*45/100,6,false); plants(v,v->w*.79f,y+4,s*49/100,6,false);
    plants(v,v->w*.57f,y,s*24/100,4,false);
    stone(v,v->w*.17f,y+8,s*34/100,s*22/100,false);
    stone(v,v->w*.28f,y+12,s*27/100,s*13/100,true);
    stone(v,v->w*.73f,y+9,s*24/100,s*16/100,false);
    stone(v,v->w*.86f,y+10,s*31/100,s*21/100,true);
    plants(v,v->w*.10f,y+8,s*32/100,5,true); plants(v,v->w*.69f,y+10,s*23/100,4,true);
    uint32_t pebbles[]={0x365A5B,0x527478,0x60817E,0x3A6670};
    for(int i=0;i<35;++i) {
        int x=22+(i*157+23)%(v->w-45), size=3+(i*19)%7;
        box(v,x,y+(i*79)%20,size*2,size,LV_RADIUS_CIRCLE,pebbles[i%4],
            tank.night?LV_OPA_40:LV_OPA_70,0,0);
    }
}

static void bubbles(const view_t *v)
{
    for(int i=0;i<23;++i) {
        float cycle=fmodf(v->time*(.14f+(i%4)*.021f)+i*.167f,1.f);
        float source=i%3==0?.23f:i%3==1?.81f:.58f;
        int x=v->w*source+(i%5-2)*10+8*sinf(i+cycle*7);
        int y=v->h-44-cycle*(v->h-91), d=4+i%5*2;
        lv_opa_t alpha=cycle<.12f?(lv_opa_t)(170*cycle/.12f):
            cycle>.83f?(lv_opa_t)(170*(1-cycle)/.17f):170;
        box(v,x,y,d,d,LV_RADIUS_CIRCLE,0x83CCE2,alpha/6,0xA3E7E5,1);
        dot(v,x+d/3,y+d/3,d>7?2:1,0xE5F8F7,alpha);
    }
}

static void init_fish(void)
{
    static const float xs[FISH_COUNT]={.22f,.40f,.61f,.78f,.31f,.54f,.70f};
    static const float ys[FISH_COUNT]={.28f,.42f,.34f,.54f,.66f,.58f,.73f};
    for(int i=0;i<FISH_COUNT;++i) {
        fish_state_t *f=&tank.fish[i];
        f->x=xs[i]; f->y=ys[i]; f->heading=(i%2)?3.1f:0.0f;
        f->visual_heading=f->heading; f->turn_rate=0.f; f->facing=cosf(f->heading)>=0.f?1:-1; f->draw_side=(float)f->facing;
        f->vx=cosf(f->heading)*.055f; f->vy=sinf(f->heading)*.055f;
        f->target_x=f->x; f->target_y=f->y; f->respond_at=0; f->leave_at=0;
        f->responding=false; f->target_food=-1; f->target_food_id=0;
    }
}

static void feed_particles(const view_t *v)
{
    for(int i=0;i<FOOD_MAX;++i) {
        const food_particle_t *p=&tank.food[i];
        if(!p->active) continue;
        float age=(tank.tick-p->born)*.04f;
        lv_opa_t alpha=(lv_opa_t)(220.f-clampf(age/22.f,0.f,1.f)*130.f);
        int x=(int)(p->x*v->w), y=(int)(p->y*v->h);
        int size=(i%3==0)?5:((i%3==1)?4:3);
        dot(v,x,y,size,0xF2D5A3,alpha);
        if(p->target_fish>=0) dot(v,x,y+size/2,2,0xFFF0C7,alpha);
    }
}

static point_t fish_point(float cx, float cy, float tilt, float side, float lx, float ly)
{
    float c=cosf(tilt), s=sinf(tilt);
    return (point_t){cx + side*(c*lx - s*ly), cy + s*lx + c*ly};
}

static void draw_fish(const view_t *v, int index)
{
    static const uint32_t hues[][3]={
        {0x3796AC,0x5FC9D6,0xCAF2E4},{0x206E82,0x3FBCC1,0xC3F4DE},
        {0x3E73B5,0x68A9E4,0xD8F0FB},{0x487C77,0x76C5AF,0xE2F2CA},
        {0xA15E59,0xE29674,0xFFE3B1},{0x2D7B8F,0x62C6D7,0xBEF7E6},
        {0x517D9A,0x83C4E8,0xD0F6F3}};
    const fish_state_t *f=&tank.fish[index];
    float size=v->scale*fish_sizes[index], cx=v->w*f->x, cy=v->h*f->y;
    float heading=f->visual_heading, tilt=atan2f(sinf(heading),fabsf(cosf(heading))+.0001f), side=f->draw_side, body=size*.52f;
    /* Never collapse the body to a vertical needle during a side transition. */
    if(fabsf(side)<.50f) side=side>=0.f?.50f:-.50f;
    float phase=v->time*10.f+index*2.f, sweep=size*.10f*sinf(phase);
    const uint32_t *hue=hues[index];
    lv_opa_t alpha=tank.night?(index<3?179:225):(index<3?211:255);
    point_t nose=fish_point(cx,cy,tilt,side,body*.54f,0);
    point_t crown=fish_point(cx,cy,tilt,side,body*.12f,-size*.22f);
    point_t shoulder=fish_point(cx,cy,tilt,side,-body*.22f,-size*.16f);
    point_t center=fish_point(cx,cy,tilt,side,body*.08f,size*.025f);
    point_t belly=fish_point(cx,cy,tilt,side,body*.02f,size*.19f);
    point_t tail=fish_point(cx,cy,tilt,side,-body*.54f,size*.035f*sinf(phase));
    point_t fork=fish_point(cx,cy,tilt,side,-body*.80f,size*.035f*sinf(phase)+size*.05f*sinf(phase));
    point_t top=fish_point(cx,cy,tilt,side,-body*.93f,-size*.22f+sweep);
    point_t bottom=fish_point(cx,cy,tilt,side,-body*.94f,size*.25f+sweep);
    triangle(v,tail,top,fork,hue[1],alpha*.70f); triangle(v,tail,fork,bottom,hue[0],alpha*.84f);
    triangle(v,shoulder,crown,center,hue[1],alpha); triangle(v,crown,nose,center,hue[1],alpha);
    triangle(v,nose,belly,center,hue[0],alpha); triangle(v,belly,tail,center,hue[0],alpha);
    triangle(v,tail,shoulder,center,hue[0],alpha);
    triangle(v,shoulder,crown,fish_point(cx,cy,tilt,side,-body*.04f,-size*.34f),hue[1],alpha*.64f);
    triangle(v,center,fish_point(cx,cy,tilt,side,-body*.19f,size*.17f),fish_point(cx,cy,tilt,side,-body*.21f,size*(.25f+.06f*sinf(phase))),hue[1],alpha*.70f);
    point_t g1=fish_point(cx,cy,tilt,side,-body*.22f,size*.09f), g2=fish_point(cx,cy,tilt,side,body*.32f,-size*.035f);
    line(v,g1.x,g1.y,g2.x,g2.y,2,hue[2],alpha*.71f);
    int eye=size>49?7:5;
    point_t eye_p=fish_point(cx,cy,tilt,side,body*.31f,-size*.047f);
    dot(v,eye_p.x,eye_p.y,eye,hue[2],alpha);
    point_t pupil=fish_point(cx,cy,tilt,side,body*.33f,-size*.047f+1);
    dot(v,pupil.x,pupil.y,eye/2,0x0B2634,alpha);
}

static void draw(lv_event_t *event)
{
    if(!aquarium_event_is_current(event)) return;
    view_t v={.layer=lv_event_get_layer(event),.time=tank.tick*(STEP_MS/1000.f)};
    lv_obj_get_coords(tank.tank,&v.area); v.w=lv_area_get_width(&v.area); v.h=lv_area_get_height(&v.area);
    v.scale=LV_MIN(v.w,v.h); water(&v); bed(&v); bubbles(&v); feed_particles(&v);
    for(int i=0;i<FISH_COUNT;++i) draw_fish(&v,i);
    box(&v,0,0,v.w,v.h,0,0,LV_OPA_TRANSP,tank.night?0x586FAC:0x71BEBD,2);
    line(&v,25,13,v.w-27,13,3,0xC0F9E4,tank.night?35:108);
    line(&v,13,35,13,v.h-38,3,0xA0DDE9,tank.night?35:63);
    line(&v,v.w-13,38,v.w-13,v.h-41,2,0xB8E0E6,45);
    line(&v,23,v.h-14,v.w-23,v.h-14,2,0x8ABBBB,107);
}

static void update_visual_heading(fish_state_t *f)
{
    /* Keep the drawn side stable while a fish crosses vertical. The physical
     * heading may pass through +/-pi/2, but the visual side only changes once
     * horizontal velocity clears a hysteresis band. */
    if (fabsf(f->vx) > .020f) {
        int side = f->vx >= 0.f ? 1 : -1;
        if (side != f->facing) f->facing = side;
    }
    float delta = wrap_angle(f->heading - f->visual_heading);
    delta = clampf(delta, -MAX_TURN, MAX_TURN);
    f->turn_rate = delta;
    f->visual_heading = wrap_angle(f->visual_heading + delta);
    float target_side = cosf(f->heading) >= 0.f ? 1.f : -1.f;
    float side_delta = clampf(target_side - f->draw_side, -.12f, .12f);
    f->draw_side += side_delta;
    if(fabsf(f->draw_side)<.08f) f->draw_side = target_side > 0.f ? .08f : -.08f;
}

static void steer(fish_state_t *f, float tx, float ty, float dt)
{
    float dx=tx-f->x, dy=ty-f->y, distance=sqrtf(dx*dx+dy*dy);
    if(distance<.015f && f->responding) f->responding=false;
    if(distance>.001f) {
        float desired=atan2f(dy,dx);
        if(f->responding && distance < .045f) desired=f->heading;
        float delta=wrap_angle(desired-f->heading);
        delta=clampf(delta,-MAX_TURN,MAX_TURN); f->heading=wrap_angle(f->heading+delta);
    }
    float speed=f->responding?clampf(.10f+distance*.42f,.10f,MAX_SPEED):.065f;
    float current=sqrtf(f->vx*f->vx+f->vy*f->vy);
    float next=current+clampf(speed-current,-MAX_ACCEL,MAX_ACCEL);
    f->vx=cosf(f->heading)*next; f->vy=sinf(f->heading)*next;
    f->x+=f->vx*dt; f->y+=f->vy*dt;
    if(f->x<.11f){f->x=.11f;f->vx=fabsf(f->vx);f->heading=atan2f(f->vy,f->vx);}
    if(f->x>.89f){f->x=.89f;f->vx=-fabsf(f->vx);f->heading=atan2f(f->vy,f->vx);}
    if(f->y<.15f){f->y=.15f;f->vy=fabsf(f->vy);f->heading=atan2f(f->vy,f->vx);}
    if(f->y>.84f){f->y=.84f;f->vy=-fabsf(f->vy);f->heading=atan2f(f->vy,f->vx);}
    f->heading=wrap_angle(f->heading);
    update_visual_heading(f);
}

static void update_daylight(void)
{
    bool night=browser_night();
    if(!tank.daylight_valid || tank.night!=night) {
        tank.night=night; tank.daylight_valid=true;
        if(tank.tank) lv_obj_invalidate(tank.tank);
    }
}

static int active_food_count(void)
{
    int count=0;
    for(int i=0;i<FOOD_MAX;++i) if(tank.food[i].active) ++count;
    return count;
}

static void clear_food_target(fish_state_t *f)
{
    if(f->target_food>=0 && f->target_food<FOOD_MAX &&
       tank.food[f->target_food].target_fish>=0) {
        tank.food[f->target_food].target_fish=-1;
    }
    f->target_food=-1; f->target_food_id=0; f->responding=false;
}

static int choose_food(fish_state_t *f, int fish_index)
{
    int best=-1; float best_distance=999.f;
    for(int i=0;i<FOOD_MAX;++i) {
        food_particle_t *p=&tank.food[i];
        if(!p->active || (p->target_fish>=0 && p->target_fish!=fish_index)) continue;
        /* A local drop admits at most two fish at once. Later fish remain in
         * cruise and retry after a staggered delay instead of piling up. */
        unsigned local=0;
        float cluster=65.f/(float)(lv_obj_get_width(tank.tank)>0?lv_obj_get_width(tank.tank):1232);
        for(int j=0;j<FOOD_MAX;++j) {
            const food_particle_t *q=&tank.food[j];
            if(!q->active || q->target_fish<0) continue;
            float qx=q->x-p->x, qy=q->y-p->y;
            if(qx*qx+qy*qy<=cluster*cluster) ++local;
        }
        if(local>=2) continue;
        float dx=p->x-f->x, dy=p->y-f->y;
        float distance=dx*dx+dy*dy;
        if(distance<best_distance) { best_distance=distance; best=i; }
    }
    if(best>=0) {
        tank.food[best].target_fish=fish_index;
        f->target_food=best; f->target_food_id=tank.food[best].id;
        f->responding=true;
    }
    return best;
}

static void move_food_particles(float dt)
{
    for(int i=0;i<FOOD_MAX;++i) {
        food_particle_t *p=&tank.food[i];
        if(!p->active) continue;
        float age=(tank.tick-p->born)*.04f;
        p->x+= (p->vx+sinf(tank.tick*.011f+p->drift)*.0015f)*dt;
        p->y+=p->vy*dt;
        p->vx*=.998f;
        if(p->x<.12f) { p->x=.12f; p->vx=fabsf(p->vx); }
        if(p->x>.88f) { p->x=.88f; p->vx=-fabsf(p->vx); }
        if(p->y>.82f) {
            p->y=.82f;
            if(!p->settled_at) p->settled_at=tank.tick;
            if(tank.tick-p->settled_at>120u || age>28.f) {
                p->active=false; ++tank.exhausted_total;
                for(int j=0;j<FISH_COUNT;++j)
                    if(tank.fish[j].target_food==i) clear_food_target(&tank.fish[j]);
            }
        }
    }
}

static void step(lv_timer_t *timer)
{
    if(!aquarium_timer_is_current(timer)) return;
    ++tank.tick; update_daylight();
    const float dt=STEP_MS/1000.f;
    move_food_particles(dt);
    for(int i=0;i<FISH_COUNT;++i) {
        fish_state_t *f=&tank.fish[i];
        float tx=.50f+.28f*sinf(tank.tick*.0043f+i*.91f);
        float ty=.32f+.07f*i+.10f*sinf(tank.tick*.0061f+i*1.27f);
        if(f->target_food<0 || f->target_food>=FOOD_MAX || !tank.food[f->target_food].active) {
            clear_food_target(f);
            if(tank.tick>=f->respond_at && choose_food(f,i)<0)
                f->respond_at=tank.tick+6u+(unsigned)(i%3)*4u;
        }
        if(f->target_food>=0 && tank.food[f->target_food].active) {
            food_particle_t *p=&tank.food[f->target_food];
            int tank_w=lv_obj_get_width(tank.tank), tank_h=lv_obj_get_height(tank.tank);
            float body=((float)(tank_w<tank_h?tank_w:tank_h)/(float)tank_w)*fish_sizes[i]*.52f;
            float body_y=body*(float)tank_w/(float)(tank_h>0?tank_h:1);
            float tilt=atan2f(sinf(f->visual_heading),fabsf(cosf(f->visual_heading))+.0001f);
            /* Aim at the same continuous upright nose used by draw/mouth. */
            float side=f->draw_side; if(fabsf(side)<.50f) side=side>=0.f?.50f:-.50f;
            tx=p->x-side*cosf(tilt)*body*.54f;
            ty=p->y-sinf(tilt)*body_y*.54f;
            f->target_x=tx; f->target_y=ty;
        }
        steer(f,tx,ty,dt);
        if(f->target_food>=0 && tank.food[f->target_food].active) {
            food_particle_t *p=&tank.food[f->target_food];
            int tank_w=lv_obj_get_width(tank.tank), tank_h=lv_obj_get_height(tank.tank);
            float mouth_x, mouth_y;
            fish_mouth_normalized(f,i,tank_w,tank_h,&mouth_x,&mouth_y);
            float dx=(p->x-mouth_x)*tank_w, dy=(p->y-mouth_y)*tank_h;
            if(dx*dx+dy*dy<18.f*18.f) {
                p->active=false; p->target_fish=-1; ++tank.eaten_total;
                clear_food_target(f);
                f->respond_at=tank.tick+10u+(unsigned)(i%3)*5u;
                f->leave_at=tank.tick+35u;
            }
        }
    }
    /* Keep nearby fish from collapsing onto one food cluster. This is a small
     * positional separation, so their individual pursuit and inertia remain. */
    for(int i=0;i<FISH_COUNT;++i) for(int j=i+1;j<FISH_COUNT;++j) {
        float dx=tank.fish[i].x-tank.fish[j].x, dy=tank.fish[i].y-tank.fish[j].y;
        float d2=dx*dx+dy*dy;
        if(d2<.075f*.075f) {
            float d=sqrtf(d2), nx, ny;
            if(d<.001f) { nx=cosf((float)(i*3+j)); ny=sinf((float)(i*3+j)); }
            else { nx=dx/d; ny=dy/d; }
            float push=.0015f*(.075f-(d>.001f?d:0.f))/.075f;
            tank.fish[i].x=clampf(tank.fish[i].x+nx*push,.11f,.89f);
            tank.fish[i].y=clampf(tank.fish[i].y+ny*push,.15f,.84f);
            tank.fish[j].x=clampf(tank.fish[j].x-nx*push,.11f,.89f);
            tank.fish[j].y=clampf(tank.fish[j].y-ny*push,.15f,.84f);
        }
    }
    if(tank.tank) lv_obj_invalidate(tank.tank);
}

static void aquarium_edge_back_async(void *user_data)
{
    unsigned generation=(unsigned)(uintptr_t)user_data;
    if(!aquarium_is_active() || generation != aquarium_generation) return;
    tank.edge_back_pending=false;
    tank.edge_cancel_click=true;
    app_nav_back();
}

static void edge_event(lv_event_t *event)
{
    if(!aquarium_event_is_current(event)) return;
    lv_event_code_t code=lv_event_get_code(event); lv_indev_t *indev=lv_indev_active();
    if(!indev) return; lv_point_t p; lv_indev_get_point(indev,&p);
    if(code==LV_EVENT_PRESSED) {
        if(tank.edge_back_pending) return;
        tank.edge_cancel_click=false;
        tank.edge_tracking=(p.x<=56 || p.x>=ui_screen_width()-56);
        tank.edge_start_x=p.x; tank.edge_start_y=p.y;
    } else if((code==LV_EVENT_RELEASED || code==LV_EVENT_PRESS_LOST) && tank.edge_tracking) {
        int dx=p.x-tank.edge_start_x, dy=p.y-tank.edge_start_y;
        tank.edge_tracking=false;
        if(code==LV_EVENT_RELEASED && abs(dx)>96 && abs(dx)>abs(dy)*12/10 &&
           !tank.edge_back_pending) {
            /* Do not destroy the event target while LVGL is still dispatching
             * RELEASED and the CLICKED generated from the same input sample.
             * feed() consumes edge_cancel_click, then this async callback
             * changes page after the current dispatch has unwound. */
            tank.edge_cancel_click=true;
            tank.edge_back_pending=true;
            lv_async_call(aquarium_edge_back_async,
                          (void *)(uintptr_t)aquarium_generation);
        }
    }
}

static void feed(lv_event_t *event)
{
    (void)event;
    if(!aquarium_event_is_current(event)) return;
    if(tank.edge_tracking || tank.edge_cancel_click) { tank.edge_cancel_click=false; return; }
    lv_indev_t *indev=lv_indev_active(); if(!indev) return;
    lv_point_t p; lv_area_t area; lv_indev_get_point(indev,&p); lv_obj_get_coords(tank.tank,&area);
    float feed_x=clampf((p.x-area.x1)/(float)lv_area_get_width(&area),.10f,.90f);
    float feed_y=clampf((p.y-area.y1)/(float)lv_area_get_height(&area),.10f,.82f);
    unsigned batch=tank.next_food_id;
    for(int n=0;n<6;++n) {
        int slot=-1;
        for(int i=0;i<FOOD_MAX;++i) if(!tank.food[i].active) { slot=i; break; }
        if(slot<0) break;
        food_particle_t *food=&tank.food[slot];
        float angle=(float)(batch+n)*1.731f+n*2.407f;
        float radius=.010f+.006f*(n%3);
        food->active=true; food->id=++tank.next_food_id; food->born=tank.tick;
        food->x=clampf(feed_x+cosf(angle)*radius,.08f,.92f);
        food->y=clampf(feed_y+sinf(angle)*radius,.08f,.82f);
        food->vx=((n%3)-1)*.0042f + sinf((float)(batch+n)*.91f)*.0015f;
        food->vy=.016f + (n%4)*.0035f;
        food->drift=(float)(batch+n)*.73f; food->settled_at=0; food->target_fish=-1; food->group=batch;
    }
    lv_obj_invalidate(tank.tank);
}

void ui_aquarium_cleanup(void)
{
    if(aquarium_closing && tank.timer == NULL && tank.tank == NULL) return;
    /* Publish the inactive state before touching LVGL.  A timer or event
     * callback that is already queued can therefore only return, even if it
     * runs after the timer is deleted or while the old object is being
     * removed from its parent. */
    aquarium_closing=true;
    tank.edge_tracking=false;
    tank.edge_cancel_click=true;
    lv_timer_t *timer=tank.timer;
    tank.timer=NULL;
    tank.tank=NULL;
    if(timer) lv_timer_delete(timer);
    tank=(aquarium_t){0};
}

static void leave(lv_event_t *event) { (void)event; ui_aquarium_cleanup(); }

void ui_aquarium_create(lv_obj_t *parent)
{
    int top=54, width=ui_screen_width(), height=ui_screen_height();
    ui_aquarium_cleanup();
    if(++aquarium_generation == 0) aquarium_generation=1;
    aquarium_closing=false;
    tank=(aquarium_t){0}; init_fish(); tank.night=browser_night(); tank.daylight_valid=true;
    tank.tank=lv_obj_create(parent); lv_obj_remove_style_all(tank.tank);
    lv_obj_remove_flag(tank.tank,LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_flag(tank.tank,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(tank.tank,0,top); lv_obj_set_size(tank.tank,width,height-top);
    lv_obj_add_event_cb(tank.tank,draw,LV_EVENT_DRAW_MAIN,NULL);
    lv_obj_add_event_cb(tank.tank,feed,LV_EVENT_CLICKED,NULL);
    lv_obj_add_event_cb(tank.tank,edge_event,LV_EVENT_PRESSED,NULL);
    lv_obj_add_event_cb(tank.tank,edge_event,LV_EVENT_RELEASED,NULL);
    lv_obj_add_event_cb(tank.tank,edge_event,LV_EVENT_PRESS_LOST,NULL);
    lv_obj_add_event_cb(tank.tank,leave,LV_EVENT_DELETE,NULL);
    tank.timer=lv_timer_create(step,STEP_MS,
                               (void *)(uintptr_t)aquarium_generation);
    lv_obj_invalidate(tank.tank);
}

/* Read-only observation fields for deterministic browser smoke. */
int aquarium_observe(int field, int index)
{
    if(!aquarium_is_active()) return -1;
    if(field==0) return (int)tank.tick;
    if(field==1) return tank.night ? 1 : 0;
    if(field==2) return active_food_count();
    if(field==3) {
        int count=0; for(int i=0;i<FISH_COUNT;++i) if(tank.fish[i].responding) ++count; return count;
    }
    if(field==4 || field==5 || field==6 || field==7) {
        lv_area_t a; lv_obj_get_coords(tank.tank,&a);
        if(field==4) return a.x1; if(field==5) return a.y1;
        if(field==6) return lv_area_get_width(&a); return lv_area_get_height(&a);
    }
    if(field>=20 && field<=27) {
        if(index<0 || index>=FOOD_MAX) return -1;
        const food_particle_t *p=&tank.food[index];
        if(field==20) return p->active ? 1 : 0;
        if(field==21) return p->active ? (int)lroundf(p->x*100000.f) : -1;
        if(field==22) return p->active ? (int)lroundf(p->y*100000.f) : -1;
        if(field==23) return p->active ? (int)lroundf(p->vx*100000.f) : 0;
        if(field==24) return p->active ? (int)lroundf(p->vy*100000.f) : 0;
        if(field==25) return p->active ? (p->settled_at ? 2 : 1) : 0;
        if(field==26) return p->active ? (int)p->id : -1;
        return p->active ? p->target_fish : -1;
    }
    if(index<0 || index>=FISH_COUNT) return -1;
    const fish_state_t *f=&tank.fish[index];
    if(field==8) return (int)lroundf(f->x*100000.f);
    if(field==9) return (int)lroundf(f->y*100000.f);
    if(field==10) return (int)lroundf(f->vx*100000.f);
    if(field==11) return (int)lroundf(f->vy*100000.f);
    if(field==12) return (int)lroundf(f->heading*100000.f);
    if(field==19) return (int)lroundf(f->visual_heading*100000.f);
    if(field==29) return (int)lroundf(f->turn_rate*100000.f);
    if(field==30) return f->facing;
    if(field==13) return f->responding ? 1 : 0;
    if(field==14) return f->target_food>=0 ? (int)f->target_food_id : -1;
    if(field==15 || field==16) {
        int width=lv_obj_get_width(tank.tank), height=lv_obj_get_height(tank.tank);
        float mx,my; fish_mouth_normalized(f,index,width,height,&mx,&my);
        return (int)lroundf((field==15?mx:my)*100000.f);
    }
    if(field==17) return (int)tank.eaten_total;
    if(field==18) return (int)tank.exhausted_total;
    return -1;
}
