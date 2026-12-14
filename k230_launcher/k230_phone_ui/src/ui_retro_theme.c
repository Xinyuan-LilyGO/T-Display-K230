#include "ui_retro_theme.h"
#include "ui_minecraft.h"
#include "ui_theme.h"
#include <stdint.h>

typedef struct binding {
    struct binding *next;
    lv_obj_t *obj;
} binding_t;
static binding_t *bindings;

int ui_retro_theme_active(void)
{
    return ui_theme_current() == UI_THEME_MARIO || ui_theme_current() == UI_THEME_EVA || ui_theme_current() == UI_THEME_MINECRAFT;
}

static void deleted(lv_event_t *e)
{
    binding_t **p = &bindings;
    while(*p) {
        binding_t *b = *p;
        if(b->obj == lv_event_get_target(e)) { *p = b->next; lv_free(b); }
        else p = &b->next;
    }
}

void ui_retro_theme_state(lv_obj_t *obj)
{
    for(binding_t *b = bindings; b; b = b->next) if(b->obj == obj) return;
    binding_t *b = lv_malloc(sizeof(*b));
    if(!b) return;
    b->obj = obj; b->next = bindings; bindings = b;
    lv_obj_add_event_cb(obj, deleted, LV_EVENT_DELETE, NULL);
    lv_obj_set_state(obj, LV_STATE_USER_3, ui_retro_theme_active());
}

void ui_retro_theme_apply(void)
{
    ui_minecraft_apply();
    for(binding_t *b = bindings; b; b = b->next)
        lv_obj_set_state(b->obj, LV_STATE_USER_3, ui_retro_theme_active());
}

static void rect(lv_layer_t *l, int x, int y, int w, int h, int radius,
                 uint32_t fill, uint32_t edge, int rim)
{
    lv_area_t a = {x,y,x+w-1,y+h-1};
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(fill); d.bg_opa = LV_OPA_COVER;
    d.radius = radius; d.border_color = lv_color_hex(edge); d.border_width = rim;
    lv_draw_rect(l, &d, &a);
}

static void line(lv_layer_t *l, int x1, int y1, int x2, int y2, uint32_t c)
{
    lv_draw_line_dsc_t d; lv_draw_line_dsc_init(&d);
    d.p1.x=x1; d.p1.y=y1; d.p2.x=x2; d.p2.y=y2;
    d.color=lv_color_hex(c); d.width=1; lv_draw_line(l,&d);
}

/* A convex polygon fan, used for clipped mechanical corners and hills. */
static void polygon(lv_layer_t *l, const lv_point_t *p, int n, uint32_t c)
{
    for(int i=1;i<n-1;++i) {
        lv_draw_triangle_dsc_t d; lv_draw_triangle_dsc_init(&d);
        d.p[0].x=p[0].x; d.p[0].y=p[0].y;
        d.p[1].x=p[i].x; d.p[1].y=p[i].y;
        d.p[2].x=p[i+1].x; d.p[2].y=p[i+1].y;
        d.color=lv_color_hex(c); lv_draw_triangle(l,&d);
    }
}

static void octagon(lv_layer_t *l, int x,int y,int w,int h,int cut,uint32_t fill,uint32_t edge)
{
    lv_point_t p[]={{x+cut,y},{x+w-cut-1,y},{x+w-1,y+cut},{x+w-1,y+h-cut-1},
                    {x+w-cut-1,y+h-1},{x+cut,y+h-1},{x,y+h-cut-1},{x,y+cut}};
    /* Rectangular core plus four corner triangles avoids diagonal seams in
     * the RGB565 software renderer when large triangle fans share an edge. */
    rect(l,x+cut,y,w-2*cut,h,0,fill,0,0);
    rect(l,x,y+cut,w,h-2*cut,0,fill,0,0);
    lv_point_t corners[4][3]={
        {{x+cut,y},{x+cut,y+cut},{x,y+cut}},
        {{x+w-cut-1,y},{x+w-1,y+cut},{x+w-cut-1,y+cut}},
        {{x,y+h-cut-1},{x+cut,y+h-cut-1},{x+cut,y+h-1}},
        {{x+w-cut-1,y+h-cut-1},{x+w-1,y+h-cut-1},{x+w-cut-1,y+h-1}}};
    for(int i=0;i<4;i++)polygon(l,corners[i],3,fill);
    for(int i=0;i<8;i++)line(l,p[i].x,p[i].y,p[(i+1)%8].x,p[(i+1)%8].y,edge);
}

static unsigned palette_index(int index)
{
    static const unsigned char seq[]={0,1,2,0,1,1,2,0,1,2,2,0,1,2,0};
    unsigned i=index<0?(unsigned)(-(int64_t)index):(unsigned)index;
    return seq[i % sizeof(seq)];
}

uint32_t ui_retro_theme_ink(int index)
{
    if(ui_theme_current()==UI_THEME_MINECRAFT) return ui_minecraft_ink(index);
    static const uint32_t mario[]={0x754109,0x842F21,0x216237};
    static const uint32_t eva[]={0xC4F45C,0xBDA0EF,0xFFA45C};
    if(ui_theme_current()==UI_THEME_MARIO)return mario[palette_index(index)];
    /* The reference mixes lime, violet and occasional orange across each row. */
    static const unsigned char seq[]={0,1,0,1,2,1,0,1,2,0,0,1,2,0,1};
    unsigned i=index<0?(unsigned)(-(int64_t)index):(unsigned)index;
    return eva[seq[i % sizeof(seq)]];
}

static void wallpaper(lv_event_t *e)
{
    if(ui_theme_current()==UI_THEME_MINECRAFT) { ui_minecraft_wallpaper(e); return; }
    if(!ui_retro_theme_active())return;
    lv_obj_t *o=lv_event_get_target(e); lv_layer_t *l=lv_event_get_layer(e);
    int w=lv_display_get_horizontal_resolution(lv_obj_get_display(o));
    int h=lv_display_get_vertical_resolution(lv_obj_get_display(o));
    if(ui_theme_current()==UI_THEME_EVA) {
        rect(l,0,0,w,h,0,0x141020,0,0);
        for(int x=0;x<w;x+=32)line(l,x,0,x,h-1,0x2B203E);
        for(int y=0;y<h;y+=32)line(l,0,y,w-1,y,0x2B203E);
    } else {
        rect(l,0,0,w,h,0,0xA5D4FA,0,0);
        rect(l,0,54,w,h/8,0,0x79B7F0,0,0);
        rect(l,w/5,78,w/4,46,0,0xDDF3FF,0,0);
        rect(l,w*3/4,100,w/4,40,0,0xDDF3FF,0,0);
        lv_point_t hill[]={{0,h-60},{w/12,h-160},{w/5,h-28},{0,h-28}};
        polygon(l,hill,4,0x6EB8C4);
        lv_point_t hill2[]={{w*3/4,h-28},{w*7/8,h-178},{w,h-36},{w,h-28}};
        polygon(l,hill2,4,0x6EB8C4);
        rect(l,0,h-28,w,8,0,0xF5C26D,0,0);
        rect(l,0,h-20,w,20,0,0xB26843,0,0);
        for(int y=h-20;y<h;y+=10) {
            line(l,0,y,w-1,y,0x71442E);
            for(int x=(y==h-20?0:20);x<w;x+=40)line(l,x,y,x,y+9,0x71442E);
        }
    }
}

static void status(lv_event_t *e)
{
    if(ui_theme_current()==UI_THEME_MINECRAFT) { ui_minecraft_status(e); return; }
    if(!ui_retro_theme_active())return;
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);
    lv_layer_t *l=lv_event_get_layer(e);int eva=ui_theme_current()==UI_THEME_EVA;
    rect(l,a.x1,a.y1,lv_area_get_width(&a),lv_area_get_height(&a),0,eva?0x101018:0x192F4D,0,0);
    if(eva) {
        for(int i=0;i<5;i++) {
            lv_point_t p[]={{a.x1+25+i*12,a.y1+24},{a.x1+31+i*12,a.y1+24},
                            {a.x1+38+i*12,a.y1+34},{a.x1+32+i*12,a.y1+34}};
            polygon(l,p,4,0xFFA45C);
        }
    } else {
        rect(l,a.x1+29,a.y1+20,20,15,0,0xF5A13E,0,0);
        rect(l,a.x1+34,a.y1+15,10,25,0,0xFFD36C,0,0);
    }
    if(lv_area_get_width(&a)>900) {
        lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);
        d.text=eva?"EVA / UNIT-01":"T-DISPLAY-K230";
        d.font=&lv_font_montserrat_14;d.color=lv_color_hex(eva?0xC4F45C:0xFFF4CC);
        lv_area_t text={a.x1+(eva?91:61),a.y1+18,a.x1+300,a.y1+42};
        lv_draw_label(l,&d,&text);
    }
    line(l,a.x1+24,a.y2,a.x2-24,a.y2,eva?0x594376:0x5B85AB);
}

/* Sixteen-column pixel sprite, deliberately kept sharp at integer scale. */
static void plumber(lv_layer_t *l,int x,int y,int scale)
{
    static const char *rows[]={
        ".....RRRRR......","....RRRRRRRRR...","....BBBSSBS.....","...BSBSSSBSSSS..",
        "...BSBBSSSBSSS..","....BSSSSBBBB...",".....SSSSSS.....","....RRBRR.......",
        "...RRRBRRBRRR...","..RRRRBBBBRRRR..","..SSRBYYBYBRSS..","..SSSBBBBBBSSS..",
        "....BBBBBBBB....","...BBBB..BBBB...","..BBB......BBB..","..BBBB....BBBB.."};
    static const uint32_t colors[]={0xD74C2B,0x643E29,0xF4B879,0x2876AF,0xFFD256};
    for(int r=0;r<16;r++)for(int c=0;c<16 && rows[r][c];c++) {
        char v=rows[r][c];int k=v=='R'?0:v=='B'?1:v=='S'?2:v=='Y'?4:-1;
        if(k>=0) {
            /* Blue overalls in the lower half. */
            if(v=='B' && r>=7 && r<=13)k=3;
            rect(l,x+c*scale,y+r*scale,scale,scale,0,colors[k],0,0);
        }
    }
}

static void helmet(lv_layer_t *l,int x,int y)
{
    lv_point_t horn[]={{x+32,y+34},{x+55,y},{x+47,y+35}};polygon(l,horn,3,0x594376);
    lv_point_t head[]={{x+13,y+44},{x+37,y+31},{x+64,y+34},{x+82,y+64},{x+58,y+103},{x+19,y+95},{x,y+74}};
    polygon(l,head,7,0x4F356D);
    lv_point_t face[]={{x+22,y+49},{x+47,y+44},{x+70,y+65},{x+53,y+96},{x+30,y+93},{x+14,y+70}};
    polygon(l,face,6,0x735096);
    lv_point_t eye1[]={{x+17,y+67},{x+31,y+61},{x+42,y+70},{x+29,y+75}};
    lv_point_t eye2[]={{x+46,y+68},{x+66,y+57},{x+71,y+64},{x+52,y+75}};
    polygon(l,eye1,4,0xC4F45C);polygon(l,eye2,4,0xB5DD53);
    lv_point_t jaw[]={{x+36,y+74},{x+50,y+73},{x+58,y+86},{x+46,y+100},{x+29,y+90}};
    polygon(l,jaw,5,0x292035);
}

static void dashboard(lv_event_t *e)
{
    if(ui_theme_current()==UI_THEME_MINECRAFT) { ui_minecraft_dashboard(e); return; }
    if(!ui_retro_theme_active())return;
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);
    int w=lv_area_get_width(&a),h=lv_area_get_height(&a);
    lv_layer_t *l=lv_event_get_layer(e);
    if(ui_theme_current()==UI_THEME_MARIO) {
        rect(l,a.x1,a.y1+5,w,h-5,10,0x294F70,0,0);
        rect(l,a.x1,a.y1,w,h-7,9,0xFFF4CC,0x294F70,3);
        rect(l,a.x1+11,a.y1+11,w-22,h-29,6,0xFFF4CC,0xF5B747,1);
        if(h>300) {
            int qx=a.x2-72,qy=a.y1+22;
            rect(l,qx,qy,42,48,0,0xFFC34E,0x814C25,6);
            rect(l,qx+12,qy+11,16,6,0,0xFFF2B9,0,0);
            rect(l,qx+23,qy+17,5,7,0,0xFFF2B9,0,0);
            rect(l,qx+17,qy+24,6,9,0,0xFFF2B9,0,0);
            rect(l,qx+17,qy+36,6,6,0,0xFFF2B9,0,0);
        }
        if(h>300) {
            int floor=a.y2-100;
            line(l,a.x1+15,floor,a.x2-15,floor,0xD9BE89);
            plumber(l,a.x1+52,floor-54,3);
            rect(l,a.x2-100,floor-44,60,44,0,0x25804D,0x1C5E36,3);
            rect(l,a.x2-91,floor-40,11,38,0,0x68BF67,0,0);
            rect(l,a.x2-106,floor-47,72,14,0,0x42AA55,0x1C5E36,2);
        }
    } else {
        octagon(l,a.x1,a.y1,w,h,18,0x251B39,0x8260AA);
        line(l,a.x1+18,a.y1,a.x1+108,a.y1,0xC4F45C);
        if(h>300) {
            helmet(l,a.x2-116,a.y1+13);
            line(l,a.x1+24,a.y2-132,a.x2-24,a.y2-132,0x594376);
            for(int i=0;i<5;i++) {
                line(l,a.x1+24+i*10,a.y2-127,a.x1+29+i*10,a.y2-120,0xFFA45C);
            }
        }
    }
}

static void grid(lv_event_t *e)
{
    if(ui_theme_current()==UI_THEME_MINECRAFT) { ui_minecraft_grid(e); return; }
    if(!ui_retro_theme_active())return;
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);
    int w=lv_area_get_width(&a),h=lv_area_get_height(&a);lv_layer_t *l=lv_event_get_layer(e);
    if(ui_theme_current()==UI_THEME_MARIO) {
        rect(l,a.x1,a.y1,w,h,12,0xE7F4FF,0x5B85AB,2);
        rect(l,a.x1+8,a.y1+8,w-16,h-16,7,0xE7F4FF,0xB5D4ED,1);
    } else octagon(l,a.x1,a.y1,w,h,18,0x151320,0x594376);
}

static void icon(lv_event_t *e)
{
    if(ui_theme_current()==UI_THEME_MINECRAFT) { ui_minecraft_icon(e); return; }
    if(!ui_retro_theme_active())return;
    intptr_t data=(intptr_t)lv_event_get_user_data(e);int index=data>>1,settings=data&1;
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);
    int s=lv_area_get_width(&a),x=a.x1,y=a.y1;lv_layer_t *l=lv_event_get_layer(e);
    if(ui_theme_current()==UI_THEME_MARIO) {
        static const uint32_t fill[]={0xFFC34E,0xEE6C50,0x71C878};
        static const uint32_t rim[]={0x9D5631,0x943A32,0x25834D};
        unsigned k=palette_index(index);int p=s/16;
        rect(l,x+2,y+s/10,s-4,s-s/10,0,0x294F70,0,0);
        rect(l,x,y,s-3,s-s/12,0,fill[k],rim[k],s/18);
        rect(l,x+p,y+p,s-3*p,s-s/12-2*p,0,fill[k],k==0?0xFFE29B:k==1?0xFFAD8B:0xABE7A3,2);
        for(int i=0;i<2;i++)for(int j=0;j<2;j++)
            rect(l,x+s/8+i*s*5/8,y+s/8+j*s*5/8,3,3,0,rim[k],0,0);
    } else {
        uint32_t ink=ui_retro_theme_ink(index);
        octagon(l,x,y,s,s,s/6,0x30243F,0x8260AA);
        octagon(l,x+6,y+6,s-12,s-12,s/8,0x201A2D,0x594376);
        line(l,x+s/6,y+1,x+s*3/5,y+1,ink);
        line(l,x+1,y+s/6,x+1,y+s*2/5,ink);
        if(!settings)line(l,x+s*5/6,y+s-1,x+s-1,y+s*5/6,ink);
    }
}

void ui_retro_theme_wallpaper(lv_obj_t *o) {lv_obj_add_event_cb(o,wallpaper,LV_EVENT_DRAW_MAIN,NULL);}
void ui_retro_theme_status(lv_obj_t *o) {lv_obj_add_event_cb(o,status,LV_EVENT_DRAW_MAIN,NULL);}
void ui_retro_theme_dashboard(lv_obj_t *o) {
    lv_obj_set_style_bg_opa(o,LV_OPA_TRANSP,LV_STATE_USER_3);
    lv_obj_set_style_border_width(o,0,LV_STATE_USER_3);
    lv_obj_set_style_radius(o,0,LV_STATE_USER_3);
    ui_retro_theme_state(o);lv_obj_add_event_cb(o,dashboard,LV_EVENT_DRAW_MAIN,NULL);
}
void ui_retro_theme_grid(lv_obj_t *o) {
    lv_obj_set_style_bg_opa(o,LV_OPA_TRANSP,LV_STATE_USER_3);
    ui_retro_theme_state(o);lv_obj_add_event_cb(o,grid,LV_EVENT_DRAW_MAIN,NULL);
}
void ui_retro_theme_icon(lv_obj_t *o,int i,int settings) {
    lv_obj_add_event_cb(o,icon,LV_EVENT_DRAW_MAIN,(void *)(intptr_t)(((unsigned)i<<1)|!!settings));
}
