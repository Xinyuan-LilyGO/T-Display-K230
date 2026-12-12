#include "ui_iphone_glass.h"
#include "ui_theme.h"
#include <math.h>
#include <stdint.h>

/* Original procedural artwork. The RGB565 wallpaper costs
 * 1.4 MB, is generated only on first use and is reused across pages/rotations.
 * No screenshot pixels, text or application data are baked into the artwork. */
#define WALL_W 1232
#define WALL_H 568
static uint16_t *wall_pixels;
static lv_image_dsc_t wallpaper;
static uint16_t *liquid_pixels;
static lv_image_dsc_t liquid_wallpaper;

static int glass_theme(void)
{
    return ui_theme_current() == UI_THEME_IPHONE_GLASS ||
           ui_theme_current() == UI_THEME_LIQUID_GLASS;
}

typedef struct glass_binding {
    struct glass_binding *next;
    lv_obj_t *obj;
} glass_binding_t;
static glass_binding_t *bindings;

static float glow(float distance, float width)
{
    float t = distance / width;
    return expf(-t * t);
}

static void prepare_wallpaper(void)
{
    if(wall_pixels) return;
    wall_pixels = lv_malloc(WALL_W * WALL_H * 2);
    if(!wall_pixels) return;
    for(int y = 0; y < WALL_H; ++y) {
        for(int x = 0; x < WALL_W; ++x) {
            float u = (float)x / (WALL_W - 1), v = (float)y / (WALL_H - 1);
            float purple = glow(u - .91f, .48f) * (1.f - .36f * v);
            float blue = glow(v - (.4f + 1.0667f * (1.f - u) * (1.f - u)), .12f);
            float cyan = glow(v - (1.9f - .98f * u), .12f);
            float rim = glow(v - (.4f + 1.0667f * (1.f - u) * (1.f - u)), .009f);
            float edge = glow(v - (1.9f - .98f * u), .005f);
            float arc_x = .52f + .45f * (v - .42f) * (v - .42f);
            float arc = glow(u - arc_x, .035f) * (1.f - .65f * v);
            float arc_rim = glow(u - arc_x + .014f, .002f) * .55f;
            int r = 25 + 23 * purple + 10 * blue + 3 * cyan + 17 * rim + 16 * arc;
            int g = 27 + 9 * purple + 41 * blue + 59 * cyan + 31 * rim + 25 * edge + 20 * arc;
            int b = 66 + 45 * purple + 94 * blue + 85 * cyan + 59 * rim + 33 * edge + 66 * arc + 22 * arc_rim;
            if(r > 255) r = 255;
            if(g > 255) g = 255;
            if(b > 255) b = 255;
            /* A fine deterministic dither keeps the dark light trails smooth
             * on the panel's RGB565 output without coarse contour bands. */
            uint32_t hash = (uint32_t)(y * WALL_W + x) * 747796405u + 2891336453u;
            hash = ((hash >> ((hash >> 28) + 4)) ^ hash) * 277803737u;
            int noise = ((hash >> 22) ^ hash) & 7;
            r += noise; g += noise / 2; b += noise;
            if(r > 255) r = 255;
            if(g > 255) g = 255;
            if(b > 255) b = 255;
            wall_pixels[y * WALL_W + x] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
        }
    }
    wallpaper.header.magic = LV_IMAGE_HEADER_MAGIC;
    wallpaper.header.cf = LV_COLOR_FORMAT_RGB565;
    wallpaper.header.w = WALL_W;
    wallpaper.header.h = WALL_H;
    wallpaper.header.stride = WALL_W * 2;
    wallpaper.data_size = WALL_W * WALL_H * 2;
    wallpaper.data = (const uint8_t *)wall_pixels;
}

/* Generated once, shared across launcher and shades. No live framebuffer
 * readback/blur: a low-cost refractive rim approximates glass on RGB565. */
static void prepare_liquid_wallpaper(void)
{
    if(liquid_pixels) return;
    liquid_pixels = lv_malloc(WALL_W * WALL_H * 2);
    if(!liquid_pixels) return;
    for(int y = 0; y < WALL_H; ++y) for(int x = 0; x < WALL_W; ++x) {
        float u = (float)x / (WALL_W-1), v = (float)y / (WALL_H-1);
        float path = .90f - .25f*u - .55f*u*u;
        float blue = glow(v-path, .065f), rim = glow(v-path+.012f, .005f);
        float echo = glow(v-path-.14f, .034f);
        float teal_path = .86f + .20f*sinf(u*3.14159f) - .23f*u;
        float teal = glow(v-teal_path, .042f), edge = glow(v-teal_path, .005f);
        float wash = glow(u-.9f,.45f)*(1.f-.5f*v);
        uint32_t hash = (uint32_t)(y*WALL_W+x)*747796405u+2891336453u;
        hash = ((hash >> ((hash >> 28)+4))^hash)*277803737u;
        int noise = ((hash>>22)^hash)&3;
        int r = 7+18*wash+13*blue+12*rim+3*teal+noise;
        int g = 27+22*wash+76*blue+45*rim+41*echo+59*teal+28*edge+noise;
        int b = 43+43*wash+113*blue+52*rim+68*echo+52*teal+20*edge+noise;
        if(r>255)r=255;if(g>255)g=255;if(b>255)b=255;
        liquid_pixels[y*WALL_W+x] = ((r>>3)<<11)|((g>>2)<<5)|(b>>3);
    }
    liquid_wallpaper.header.magic = LV_IMAGE_HEADER_MAGIC;
    liquid_wallpaper.header.cf = LV_COLOR_FORMAT_RGB565;
    liquid_wallpaper.header.w = WALL_W;
    liquid_wallpaper.header.h = WALL_H;
    liquid_wallpaper.header.stride = WALL_W*2;
    liquid_wallpaper.data_size = WALL_W*WALL_H*2;
    liquid_wallpaper.data = (const uint8_t *)liquid_pixels;
}

static void wallpaper_draw(lv_event_t *event)
{
    if(!glass_theme()) return;
    int liquid = ui_theme_current() == UI_THEME_LIQUID_GLASS;
    if(liquid) prepare_liquid_wallpaper(); else prepare_wallpaper();
    if(liquid ? !liquid_pixels : !wall_pixels) return;
    lv_obj_t *obj = lv_event_get_target(event);
    lv_area_t a;
    a.x1 = a.y1 = 0;
    lv_display_t *display = lv_obj_get_display(obj);
    int w = lv_display_get_horizontal_resolution(display);
    int h = lv_display_get_vertical_resolution(display);
    /* The status bar draws the same top slice even when lifted onto layer_top. */
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = &wallpaper;
    if(ui_theme_current() == UI_THEME_LIQUID_GLASS) {
        prepare_liquid_wallpaper();
        if(liquid_pixels) d.src = &liquid_wallpaper;
    }
    d.scale_x = (w * 256 + WALL_W - 1) / WALL_W;
    d.scale_y = (h * 256 + WALL_H - 1) / WALL_H;
    d.pivot.x = d.pivot.y = 0;
    d.antialias = 1;
    a.x2 = a.x1 + WALL_W - 1;
    a.y2 = a.y1 + WALL_H - 1;
    lv_draw_image(lv_event_get_layer(event), &d, &a);
}

static void glass_draw(lv_event_t *event)
{
    if(!glass_theme()) return;
    lv_obj_t *obj = lv_event_get_target(event);
    int icon = (int)(intptr_t)lv_event_get_user_data(event);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int liquid = ui_theme_current() == UI_THEME_LIQUID_GLASS;
    if(icon == -1 && liquid) return;
    icon = icon > 0;
    if(icon && lv_area_get_width(&a) > 80) {
        a.x1 += 2; a.y1 += 2; a.x2 -= 2; a.y2 -= 2;
    }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = icon ? lv_area_get_width(&a) / 4 :
               lv_area_get_height(&a) > 200 ? 28 : 22;
    d.bg_color = lv_color_hex(icon ? 0xB6C9FF : 0xABC8FF);
    lv_color_t colors[] = {d.bg_color, lv_color_hex(icon ? 0x657AC8 : 0x416BAB)};
    lv_grad_init_stops(&d.bg_grad, colors, NULL, NULL, 2);
    d.bg_grad.dir = LV_GRAD_DIR_VER;
    d.bg_opa = icon ? 85 : 45;
    d.border_color = lv_color_hex(0xC4D8FF);
    d.border_opa = icon ? 150 : 110;
    d.border_width = 1;
    d.shadow_color = lv_color_hex(0x070D35);
    d.shadow_opa = 100;
    d.shadow_width = icon ? 12 : 16;
    d.shadow_offset_y = 4;
    if(liquid) {
        d.bg_color = lv_color_hex(0x65C9DF);
        lv_color_t colors[] = {lv_color_hex(0x7AD8E8), lv_color_hex(0x1C6279)};
        lv_grad_init_stops(&d.bg_grad, colors, NULL, NULL, 2);
        /* A uniform translucent tint avoids tile boundaries in the SDK
         * software gradient renderer; the two rims carry the highlight. */
        d.bg_grad.dir = LV_GRAD_DIR_NONE;
        d.bg_opa = icon ? 70 : 40;
        d.border_color = lv_color_hex(0xA1E9F4);
        d.border_opa = icon ? 115 : 90;
        d.shadow_color = lv_color_hex(0x020D14);
    }
    lv_draw_rect(lv_event_get_layer(event), &d, &a);
    if(liquid) {
        a.x1 += 3; a.y1 += 3; a.x2 -= 3; a.y2 -= 3;
        d.bg_opa = LV_OPA_TRANSP; d.shadow_width = 0;
        d.radius -= 2; d.border_opa = 35; d.border_width = 2;
        lv_draw_rect(lv_event_get_layer(event), &d, &a);
    }
}

static void binding_deleted(lv_event_t *event)
{
    glass_binding_t **p = &bindings;
    while(*p) {
        glass_binding_t *s = *p;
        if(s->obj == lv_event_get_target(event)) {
            *p = s->next;
            lv_free(s);
        } else p = &s->next;
    }
}

void ui_iphone_glass_state(lv_obj_t *obj)
{
    for(glass_binding_t *s = bindings; s; s = s->next)
        if(s->obj == obj) return;
    glass_binding_t *s = lv_malloc(sizeof(*s));
    if(!s) return;
    s->obj = obj;
    s->next = bindings;
    bindings = s;
    lv_obj_add_event_cb(obj, binding_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_set_state(obj, LV_STATE_USER_2, glass_theme());
}

void ui_iphone_glass_font(lv_obj_t *obj, const lv_font_t *font)
{
    lv_obj_set_style_text_font(obj, font, LV_STATE_USER_2);
    ui_iphone_glass_state(obj);
}

void ui_iphone_glass_wallpaper(lv_obj_t *obj)
{
    lv_obj_add_event_cb(obj, wallpaper_draw, LV_EVENT_DRAW_MAIN, NULL);
}

void ui_iphone_glass_surface(lv_obj_t *obj, int icon)
{
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_STATE_USER_2);
    lv_obj_set_style_border_width(obj, 0, LV_STATE_USER_2);
    lv_obj_set_style_outline_width(obj, 0, LV_STATE_USER_2);
    lv_obj_set_style_shadow_width(obj, 0, LV_STATE_USER_2);
    lv_obj_set_style_radius(obj, icon > 0 ? 24 : 28, LV_STATE_USER_2);
    lv_obj_add_event_cb(obj, glass_draw, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)icon);
    ui_iphone_glass_state(obj);
}

void ui_iphone_glass_apply(void)
{
    for(glass_binding_t *s = bindings; s; s = s->next)
        lv_obj_set_state(s->obj, LV_STATE_USER_2, glass_theme());
}

void ui_iphone_glass_grid(lv_obj_t *obj)
{
    ui_iphone_glass_surface(obj, -1);
}
