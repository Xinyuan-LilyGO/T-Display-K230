#include "ui_christmas.h"
#include "ui_theme.h"
#include <stdint.h>

static const uint32_t fills[] = {0x4B2832, 0x1E4235, 0x443728};
static const uint32_t rims[] = {0x9E5363, 0x56876B, 0xA87842};
static const uint32_t inks[] = {0xF4AFB8, 0x9FD5B5, 0xF1C778};

static unsigned color_index(int index)
{
    /* A balanced red, green, gold sequence across the five-column desktop. */
    static const unsigned char sequence[] = {0,1,2,1,0,2,0,1,0,1,1,2,0,1,2};
    unsigned value = index < 0 ? (unsigned)(-(int64_t)index) : (unsigned)index;
    return sequence[value % sizeof(sequence)];
}

uint32_t ui_christmas_ink(int index)
{
    return inks[color_index(index)];
}

static void rect(lv_layer_t *layer, int x, int y, int w, int h, int radius,
                 uint32_t fill, uint32_t border, int border_width, lv_opa_t opa)
{
    lv_draw_rect_dsc_t d;
    lv_area_t a = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(fill);
    d.bg_opa = opa;
    d.radius = radius;
    d.border_color = lv_color_hex(border);
    d.border_width = border_width;
    d.border_opa = LV_OPA_COVER;
    lv_draw_rect(layer, &d, &a);
}

static void line(lv_layer_t *layer, int x1, int y1, int x2, int y2,
                 uint32_t color, lv_opa_t opa)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = x1; d.p1.y = y1; d.p2.x = x2; d.p2.y = y2;
    d.color = lv_color_hex(color);
    d.opa = opa;
    d.width = 1;
    lv_draw_line(layer, &d);
}

static void star(lv_layer_t *layer, int x, int y, int r, uint32_t color,
                 lv_opa_t opa)
{
    line(layer, x-r, y, x+r, y, color, opa);
    line(layer, x, y-r, x, y+r, color, opa);
}

static void snow(lv_layer_t *layer, int x, int y, int r)
{
    line(layer, x-r, y, x+r, y, 0x9FD5B5, LV_OPA_30);
    line(layer, x-r/2, y-r, x+r/2, y+r, 0x9FD5B5, LV_OPA_30);
    line(layer, x+r/2, y-r, x-r/2, y+r, 0x9FD5B5, LV_OPA_30);
    for(int i = -1; i <= 1; i += 2) {
        line(layer, x+i*r*3/4, y, x+i*r, y-2, 0x9FD5B5, LV_OPA_30);
        line(layer, x+i*r*3/4, y, x+i*r, y+2, 0x9FD5B5, LV_OPA_30);
    }
}

static void triangle(lv_layer_t *layer, int x, int y, int half_w, int h)
{
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.p[0].x = x; d.p[0].y = y;
    d.p[1].x = x-half_w; d.p[1].y = y+h;
    d.p[2].x = x+half_w; d.p[2].y = y+h;
    d.color = lv_color_hex(0x39684F);
    lv_draw_triangle(layer, &d);
}

static void status_draw(lv_event_t *event)
{
    if(ui_theme_current() != UI_THEME_CHRISTMAS) return;
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(event), &a);
    lv_layer_t *l = lv_event_get_layer(event);
    rect(l, a.x1, a.y1, lv_area_get_width(&a), lv_area_get_height(&a),
         0, 0x321B24, 0, 0, LV_OPA_COVER);
    for(int i = 0; i < 3; ++i)
        star(l, a.x1+28+i*19, a.y1+27, 4, inks[(i+2)%3], LV_OPA_80);
    line(l, a.x1+24, a.y2, a.x2-24, a.y2, 0x78534E, LV_OPA_70);
}

static void dashboard_draw(lv_event_t *event)
{
    if(ui_theme_current() != UI_THEME_CHRISTMAS) return;
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(event), &a);
    lv_layer_t *l = lv_event_get_layer(event);
    int w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    int x = a.x2-52, y = a.y1+29;
    /* The compact portrait dashboard leaves its information unobscured. */
    if(h < 240) {
        star(l, a.x2-28, a.y1+20, 4, 0xF1C778, LV_OPA_80);
        return;
    }
    triangle(l, x, y, 12, 24);
    triangle(l, x, y+12, 16, 25);
    triangle(l, x, y+24, 20, 26);
    star(l, x, y-4, 5, 0xF1C778, LV_OPA_COVER);
    line(l, x-20, y+53, x+20, y+53, 0x56876B, LV_OPA_60);
    for(int i = 0; i < 5; ++i)
        rect(l, x-10+(i*7)%23, y+15+i*5, 3, 3, 2, inks[i%3], 0, 0, LV_OPA_COVER);
    static const unsigned char flakes[][3] = {{18,33,7},{82,28,10},{12,63,5},{82,67,7},{71,38,4}};
    for(unsigned i = 0; i < sizeof(flakes)/sizeof(flakes[0]); ++i)
        snow(l, a.x1+w*flakes[i][0]/100, a.y1+h*flakes[i][1]/100, flakes[i][2]);
    for(int i = 0; i < 34; ++i) {
        int px = a.x1+22+(i*61)%(w-44);
        int py = a.y1+118+(i*37)%(h-222);
        rect(l, px, py, 2, 2, 1, 0x9FD5B5, 0, 0, LV_OPA_20);
    }
}

static void section_draw(lv_event_t *event)
{
    if(ui_theme_current() != UI_THEME_CHRISTMAS) return;
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(event), &a);
    lv_layer_t *l = lv_event_get_layer(event);
    int y = a.y1+(int)(intptr_t)lv_event_get_user_data(event);
    /* Follow the scrolling section rather than painting over its rows. */
    y -= lv_obj_get_scroll_y(lv_event_get_target(event));
    for(int i = 0; i < 5; ++i)
        star(l, a.x2-138+i*22, y+25+(i%2)*4, i == 2 ? 6 : 3,
             inks[(i+2)%3], LV_OPA_90);
    line(l, a.x1+24, y+56, a.x2-24, y+56, 0x426650, LV_OPA_COVER);
}

static void icon_draw(lv_event_t *event)
{
    if(ui_theme_current() != UI_THEME_CHRISTMAS) return;
    intptr_t data = (intptr_t)lv_event_get_user_data(event);
    int settings = data & 1;
    unsigned index = color_index((int)(data >> 1));
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(event), &a);
    lv_layer_t *l = lv_event_get_layer(event);
    int s = lv_area_get_width(&a), x = a.x1, y = a.y1;
    if(settings) {
        static const uint32_t settings_fills[] = {0x42242C, 0x112B23, 0x352A23};
        static const uint32_t settings_rims[] = {0x895463, 0x436B54, 0x785D3D};
        rect(l, x, y, s, s, 16, settings_fills[index], settings_rims[index], 1, LV_OPA_COVER);
        return;
    }
    /* Inset double rim, a metal cap, and a tiny reflected star. */
    rect(l, x, y+s*6/96+3, s, s*90/96, s*24/96, 0x06130F, 0, 0, LV_OPA_70);
    rect(l, x, y+s*6/96, s, s*90/96, s*24/96, fills[index], rims[index], 1, LV_OPA_COVER);
    rect(l, x+5*s/96, y+11*s/96, s-10*s/96, s*80/96, s*19/96, 0,
         inks[index], 1, LV_OPA_TRANSP);
    rect(l, x+s*38/96, y+2*s/96, s*20/96, s*7/96, 2, rims[index], inks[index], 1, LV_OPA_COVER);
    star(l, x+s*85/96, y+s*22/96, 4*s/96, inks[index], LV_OPA_70);
}

void ui_christmas_status(lv_obj_t *obj)
{
    lv_obj_add_event_cb(obj, status_draw, LV_EVENT_DRAW_MAIN, NULL);
}
void ui_christmas_dashboard(lv_obj_t *obj)
{
    lv_obj_add_event_cb(obj, dashboard_draw, LV_EVENT_DRAW_MAIN, NULL);
}
void ui_christmas_section(lv_obj_t *obj, int y)
{
    lv_obj_add_event_cb(obj, section_draw, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)y);
}
void ui_christmas_icon(lv_obj_t *obj, int index, int settings)
{
    lv_obj_add_event_cb(obj, icon_draw, LV_EVENT_DRAW_MAIN,
                        (void *)(intptr_t)(((unsigned)index << 1) | !!settings));
}

static void grid_draw(lv_event_t *event)
{
    if(ui_theme_current() != UI_THEME_CHRISTMAS) return;
    lv_obj_t *obj = lv_event_get_target(event);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    rect(lv_event_get_layer(event), a.x1, a.y1, lv_area_get_width(&a),
         lv_area_get_height(&a), 16, 0x112C22, 0x2E503D, 1, LV_OPA_COVER);
}
static void grid_footer(lv_event_t *event)
{
    if(ui_theme_current() != UI_THEME_CHRISTMAS) return;
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(event), &a);
    lv_layer_t *l = lv_event_get_layer(event);
    rect(l, a.x1+1, a.y2-27, lv_area_get_width(&a)-2, 27, 0,
         0x112C22, 0, 0, LV_OPA_COVER);
    rect(l, a.x1, a.y1, lv_area_get_width(&a), lv_area_get_height(&a),
         16, 0, 0x2E503D, 1, LV_OPA_TRANSP);
}
void ui_christmas_grid(lv_obj_t *obj)
{
    lv_obj_add_event_cb(obj, grid_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(obj, grid_footer, LV_EVENT_DRAW_POST, NULL);
}

/* Small, object-owned style bindings keep geometry and typography reversible
 * when a skin is changed without rebuilding the current page. */
typedef struct holiday_style {
    struct holiday_style *next;
    lv_obj_t *obj;
    const lv_font_t *normal_font, *holiday_font;
    int normal_radius, holiday_radius;
} holiday_style_t;
static holiday_style_t *holiday_styles;

static void holiday_style_deleted(lv_event_t *event)
{
    holiday_style_t **p = &holiday_styles;
    while(*p) {
        holiday_style_t *s = *p;
        if(s->obj == lv_event_get_target(event)) {
            *p = s->next;
            lv_free(s);
        } else p = &s->next;
    }
}

static void holiday_style_apply(holiday_style_t *s)
{
    int active = ui_theme_current() == UI_THEME_CHRISTMAS;
    if(s->normal_font)
        ui_theme_set_text_font(s->obj, active ? s->holiday_font : s->normal_font, 0);
    else if(s->normal_radius == -1)
        lv_obj_set_state(s->obj, LV_STATE_USER_1, active);
    else
        lv_obj_set_style_radius(s->obj, active ? s->holiday_radius : s->normal_radius, 0);
}

static holiday_style_t *holiday_style_new(lv_obj_t *obj)
{
    holiday_style_t *s = lv_malloc_zeroed(sizeof(*s));
    if(!s) return NULL;
    s->obj = obj;
    s->next = holiday_styles;
    holiday_styles = s;
    lv_obj_add_event_cb(obj, holiday_style_deleted, LV_EVENT_DELETE, NULL);
    return s;
}

void ui_christmas_font(lv_obj_t *obj, const lv_font_t *normal, const lv_font_t *holiday)
{
    holiday_style_t *s = holiday_style_new(obj);
    if(!s) return;
    s->normal_font = normal; s->holiday_font = holiday;
    holiday_style_apply(s);
}

void ui_christmas_radius(lv_obj_t *obj, int normal, int holiday)
{
    holiday_style_t *s = holiday_style_new(obj);
    if(!s) return;
    s->normal_radius = normal; s->holiday_radius = holiday;
    holiday_style_apply(s);
}

void ui_christmas_apply(void)
{
    for(holiday_style_t *s = holiday_styles; s; s = s->next)
        holiday_style_apply(s);
}

void ui_christmas_state(lv_obj_t *obj)
{
    holiday_style_t *s = holiday_style_new(obj);
    if(!s) return;
    s->normal_radius = -1;
    holiday_style_apply(s);
}
