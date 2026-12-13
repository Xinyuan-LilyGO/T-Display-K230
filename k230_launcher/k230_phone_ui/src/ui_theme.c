#define UI_THEME_IMPLEMENTATION
#include "ui_theme.h"
#include "ui_theme_config.h"
#include "ui_prefs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *id;
    const char *name;
} theme_meta_t;

/* Canonical launcher colors and their per-theme replacements. The tables
 * come from the approved V3 design (launcher-status-shade-skins v3):
 * every entry maps one neutral chrome color used by the launcher UI to the
 * matching surface color of each skin. Obsidian is the default theme and
 * maps colors to themselves. Colors absent from these tables fall back to a
 * luminance heuristic that keeps light/dark contrast intact. */
typedef struct {
    uint32_t canonical;
    uint32_t mapped;
} theme_map_t;

static const theme_meta_t theme_meta[UI_THEME_COUNT] = {
    {"obsidian", "Obsidian"},
    {"midnight", "Deep Sea Blue"},
    {"cloud", "Cloud White"},
    {"mint", "Mint Green"},
    {"sakura", "Sakura Pink"},
    {"christmas", "Christmas"},
    {"iphone-glass", "iPhone Glass"},
    {"liquid-glass", "Liquid Glass"},
    {"mario", "Mario"},
    {"eva", "EVA Unit-01"},
    {"minecraft", "Minecraft"},
    {"custom", "Custom"},
};

static const theme_map_t midnight_map[] = {
    {0xF5A524, 0xFFCB7B}, {0xEF4D5A, 0xFF8391},
    {0x0B0F14, 0x0A1526}, {0x0B0D10, 0x081221}, {0x05070A, 0x070F1E},
    {0x171F28, 0x172A40}, {0x293440, 0x2C4460}, {0xF2F5F8, 0xF0F6FF},
    {0x8B98A8, 0xA1B3CB}, {0x25C281, 0x72BCFF}, {0x203B32, 0x203F61},
    {0x2B6852, 0x497DB2}, {0x2A3542, 0x2A405D}, {0xC0CCD9, 0xC6D9EF},
    {0x0C241A, 0x0D2740}, {0x9AC6B3, 0xB6D9FB}, {0x19222C, 0x182B41},
    {0x26323F, 0x304762}, {0x243C3A, 0x203F61}, {0x26364A, 0x2C3B5C},
    {0x79ACF7, 0xB5C1FF}, {0x1B332B, 0x203F61}, {0x1A242E, 0x1D324C},
    {0x111A22, 0x112137}, {0x1B2631, 0x213850}, {0x2B3642, 0x2F4660},
    {0xE9F7F0, 0xF0F7FF}, {0x141B23, 0x15263C}, {0x687582, 0x879CB7},
};

static const theme_map_t cloud_map[] = {
    {0xF5A524, 0x825700}, {0xEF4D5A, 0xAD303F},
    {0x0B0F14, 0xF2F5F8}, {0x0B0D10, 0xE9EEF3}, {0x05070A, 0xEDF2F6},
    {0x171F28, 0xFFFFFF}, {0x293440, 0xD3DDE7}, {0xF2F5F8, 0x1C2B3A},
    {0x8B98A8, 0x5B6C7D}, {0x25C281, 0x167A58}, {0x203B32, 0xDEF2E8},
    {0x2B6852, 0xA5D3BC}, {0x2A3542, 0xE6EDF4}, {0xC0CCD9, 0x405C72},
    {0x0C241A, 0xFFFFFF}, {0x9AC6B3, 0x356D56}, {0x19222C, 0xFFFFFF},
    {0x26323F, 0xD9E2EB}, {0x243C3A, 0xDEF2E8}, {0x26364A, 0xE5EDFA},
    {0x79ACF7, 0x3A66A8}, {0x1B332B, 0xDCEEE3}, {0x1A242E, 0xE3EBF2},
    {0x111A22, 0xE4EBF1}, {0x1B2631, 0xDCE6EE}, {0x2B3642, 0xD9E2EB},
    {0xE9F7F0, 0xFFFFFF}, {0x141B23, 0xFFFFFF}, {0x687582, 0x8899AA},
};

static const theme_map_t mint_map[] = {
    {0xF5A524, 0x835A16}, {0xEF4D5A, 0xA53E4A},
    {0x0B0F14, 0xECF6F0}, {0x0B0D10, 0xE1EEE5}, {0x05070A, 0xE8F2EC},
    {0x171F28, 0xFAFFFC}, {0x293440, 0xC8DED0}, {0xF2F5F8, 0x183A2A},
    {0x8B98A8, 0x52705E}, {0x25C281, 0x22694B}, {0x203B32, 0xCFE8D8},
    {0x2B6852, 0x96BDA4}, {0x2A3542, 0xE1EEE6}, {0xC0CCD9, 0x476553},
    {0x0C241A, 0xFFFFFF}, {0x9AC6B3, 0x38654B}, {0x19222C, 0xFAFFFC},
    {0x26323F, 0xCCDFD3}, {0x243C3A, 0xD4EADD}, {0x26364A, 0xE2EFEB},
    {0x79ACF7, 0x3D7772}, {0x1B332B, 0xD0E7D8}, {0x1A242E, 0xDCEDE3},
    {0x111A22, 0xDDEDE3}, {0x1B2631, 0xD5E8DC}, {0x2B3642, 0xD2E3D9},
    {0xE9F7F0, 0xFFFFFF}, {0x141B23, 0xFAFFFC}, {0x687582, 0x7F9A8A},
};

static const theme_map_t sakura_map[] = {
    {0xF5A524, 0x86561B}, {0xEF4D5A, 0xA83160},
    {0x0B0F14, 0xFFF2F7}, {0x0B0D10, 0xF8E5EF}, {0x05070A, 0xFAEDF4},
    {0x171F28, 0xFFFBFD}, {0x293440, 0xE1C1D2}, {0xF2F5F8, 0x4D2B40},
    {0x8B98A8, 0x865E73}, {0x25C281, 0xB63E78}, {0x203B32, 0xF6D7E6},
    {0x2B6852, 0xD998B7}, {0x2A3542, 0xF3E4EC}, {0xC0CCD9, 0x87516C},
    {0x0C241A, 0xFFFFFF}, {0x9AC6B3, 0x8C3E64}, {0x19222C, 0xFFFBFD},
    {0x26323F, 0xEAD1DE}, {0x243C3A, 0xF7DEEA}, {0x26364A, 0xF0E2F1},
    {0x79ACF7, 0x9857A1}, {0x1B332B, 0xF2D3E1}, {0x1A242E, 0xF4DFE9},
    {0x111A22, 0xF8E4ED}, {0x1B2631, 0xF0DAE6}, {0x2B3642, 0xEACFDA},
    {0xE9F7F0, 0xFFFFFF}, {0x141B23, 0xFFFBFD}, {0x687582, 0xB68DA2},
    {0x0E141C, 0xF6EAF0}, {0xA6B6C8, 0x8C667A}, {0x384554, 0xC9A9BC},
};

/* Christmas palette follows the Launcher and Connections reference artwork. */
static const theme_map_t christmas_map[] = {
    {UI_THEME_HA_BAR_INK, 0xF7EFDF},
    /* Approved Home Assistant character-panel colors. */
    {UI_THEME_HA_BG, 0x0A2019},
    {UI_THEME_HA_BAR, 0x0A2019},
    {UI_THEME_HA_SURFACE, 0x183B30},
    {UI_THEME_HA_EDGE, 0x426650},
    {UI_THEME_HA_INK, 0xF7EFDF},
    {UI_THEME_HA_MUTED, 0xAEC9B9},
    {UI_THEME_HA_ACCENT, 0x9FD5B5},
    {UI_THEME_HA_ON, 0x254E3E},
    {UI_THEME_HA_DANGER, 0xF4AFB8},

    {0x0B0F14, 0x0A2019}, {0x0B0D10, 0x0A2019}, {0x05070A, 0x091D17},
    {0x101418, 0x0A2019}, {0x0B1016, 0x0A2019},
    {0x171F28, 0x183B30}, {0x171B20, 0x18372D},
    {0x151B22, 0x18372D}, {0x101820, 0x18372D},
    {0x293440, 0x426650}, {0x25303A, 0x426650}, {0x2A3037, 0x426650},
    {0xF2F5F8, 0xF7EFDF}, {0x8B98A8, 0xAEC9B9}, {0x9AA4AF, 0xAEC9B9},
    {0x25C281, 0x9FD5B5}, {0xF5A524, 0xF1C778}, {0xEF4D5A, 0xF4AFB8},
    {0x222832, 0x18372D}, {0x2D3744, 0x254E3E},
    {0x1B2631, 0x122C23}, {0x203B32, 0x254E3E}, {0x2B3642, 0x426650},
    {0x2B6852, 0x9FD5B5}, {0x2A3542, 0x284A3C}, {0xC0CCD9, 0xD7E6D9},
    {0x0C241A, 0x183B30}, {0x9AC6B3, 0xAEC9B9}, {0x19222C, 0x18372D},
    {0x26323F, 0x426650}, {0x243C3A, 0x254E3E}, {0x26364A, 0x4B2832},
    {0x79ACF7, 0xF4AFB8}, {0x1B332B, 0x254E3E}, {0x1A242E, 0x18372D},
    {0x111A22, 0x122C23}, {0xE9F7F0, 0xF7EFDF}, {0x141B23, 0x18372D},
    {0x687582, 0x648774},
};

/* Blue-violet neutral chrome keeps other pages readable over the wallpaper. */
static const theme_map_t iphone_glass_map[] = {
    {0x0B0F14, 0x1B1E4E}, {0x0B0D10, 0x191C46}, {0x05070A, 0x171A40},
    {0x171F28, 0x303A6B}, {0x171B20, 0x303A6B}, {0x151B22, 0x303A6B},
    {0x101820, 0x303A6B}, {0x293440, 0x7A8FB7}, {0x25303A, 0x7A8FB7},
    {0x2A3037, 0x7A8FB7}, {0xF2F5F8, 0xF0F5FF}, {0x8B98A8, 0xC7D7F4},
    {0x9AA4AF, 0xC7D7F4}, {0x25C281, 0xA8E9FF}, {0xC0CCD9, 0xDCE8FF},
    {0x222832, 0x303A6B}, {0x2D3744, 0x48639A}, {0x1B2631, 0x2C3B70},
    {0x203B32, 0x416CAB}, {0x2B3642, 0x607DB0}, {0x687582, 0x8A9EC5},
};

/* Cyan/teal liquid glass chrome, also used by the shared capsule controls. */
static const theme_map_t liquid_glass_map[] = {
    {0x0B0F14, 0x0A2130}, {0x0B0D10, 0x0A1D2B}, {0x05070A, 0x091A28},
    {0x171F28, 0x193D51}, {0x19222C, 0x193D51}, {0x171B20, 0x193D51},
    {0x151B22, 0x193D51}, {0x101820, 0x193D51},
    {0x293440, 0x568A9E}, {0x25303A, 0x568A9E}, {0x2A3037, 0x568A9E},
    {0xF2F5F8, 0xECFAFF}, {0x8B98A8, 0xB6D6E2}, {0x9AA4AF, 0xB6D6E2},
    {0x25C281, 0x9DEAE5}, {0xC0CCD9, 0xC0E1EC}, {0x222832, 0x193D51},
    {0x2D3744, 0x28637A}, {0x1B2631, 0x123342}, {0x203B32, 0x1B5363},
    {0x2B3642, 0x27546B}, {0x687582, 0x6D9FAF},
};

/* Reference-inspired pixel adventure and Unit-01 chrome. */
static const theme_map_t mario_map[] = {
    {UI_THEME_HA_BAR_INK, 0xFFF4CC},
    /* Approved Home Assistant character-panel colors. */
    {UI_THEME_HA_BG, 0xA5D4FA},
    {UI_THEME_HA_BAR, 0x192F4D},
    {UI_THEME_HA_SURFACE, 0xFFF4CC},
    {UI_THEME_HA_EDGE, 0xD9BE89},
    {UI_THEME_HA_INK, 0x1E3C5B},
    {UI_THEME_HA_MUTED, 0x705735},
    {UI_THEME_HA_ACCENT, 0x35975B},
    {UI_THEME_HA_ON, 0xCBE9CF},
    {UI_THEME_HA_DANGER, 0xAF372D},

    {0x0B0F14, 0xA5D4FA}, {0x0B0D10, 0x192F4D}, {0x05070A, 0x91C5F1},
    {0x171F28, 0xFFF4CC}, {0x19222C, 0xE7F4FF}, {0x171B20, 0xFFF4CC},
    {0x151B22, 0xFFF4CC}, {0x101820, 0xFFF4CC}, {0x293440, 0xD9BE89},
    {0x25303A, 0x5B85AB}, {0x2A3037, 0x5B85AB}, {0xF2F5F8, 0x1E3C5B},
    {0x8B98A8, 0x705735}, {0x9AA4AF, 0x705735}, {0x25C281, 0x35975B},
    {0xC0CCD9, 0x294F70}, {0x222832, 0xE6F4FF}, {0x2D3744, 0xCDE9FA},
    {0x1B2631, 0xD9ECFA}, {0x203B32, 0xCBE9CF}, {0x2B3642, 0xC9DAE7},
    {0x2B6852, 0x35975B}, {0xF5A524, 0x9A5D16}, {0xEF4D5A, 0xAF372D},
};
static const theme_map_t eva_map[] = {
    {UI_THEME_HA_BAR_INK, 0xEEE6FA},
    /* Approved Home Assistant character-panel colors. */
    {UI_THEME_HA_BG, 0x141220},
    {UI_THEME_HA_BAR, 0x101018},
    {UI_THEME_HA_SURFACE, 0x251B39},
    {UI_THEME_HA_EDGE, 0x594376},
    {UI_THEME_HA_INK, 0xEEE6FA},
    {UI_THEME_HA_MUTED, 0xB9ABCE},
    {UI_THEME_HA_ACCENT, 0xC4F45C},
    {UI_THEME_HA_ON, 0x3A3944},
    {UI_THEME_HA_DANGER, 0xF37592},

    {0x0B0F14, 0x141220}, {0x0B0D10, 0x101018}, {0x05070A, 0x100D1B},
    {0x171F28, 0x251B39}, {0x19222C, 0x201A2D}, {0x171B20, 0x251B39},
    {0x151B22, 0x251B39}, {0x101820, 0x251B39}, {0x293440, 0x594376},
    {0x25303A, 0x594376}, {0x2A3037, 0x594376}, {0xF2F5F8, 0xEEE6FA},
    {0x8B98A8, 0xB9ABCE}, {0x9AA4AF, 0xB9ABCE}, {0x25C281, 0xC4F45C},
    {0xC0CCD9, 0xBDA0EF}, {0x222832, 0x251B39}, {0x2D3744, 0x45345E},
    {0x1B2631, 0x251B39}, {0x203B32, 0x3A3944}, {0x2B3642, 0x49375D},
    {0x2B6852, 0xC4F45C}, {0xF5A524, 0xFFA45C}, {0xEF4D5A, 0xF37592},
};

/* Grass, parchment and stone from the Minecraft Launcher reference. */
static const theme_map_t minecraft_map[] = {
    {UI_THEME_HA_BAR_INK, 0xF0EDDC},
    /* Approved Home Assistant character-panel colors. */
    {UI_THEME_HA_BG, 0x242C23},
    {UI_THEME_HA_BAR, 0x202722},
    {UI_THEME_HA_SURFACE, 0x354238},
    {UI_THEME_HA_EDGE, 0x66755A},
    {UI_THEME_HA_INK, 0xF0EDDC},
    {UI_THEME_HA_MUTED, 0xBAC5AD},
    {UI_THEME_HA_ACCENT, 0xC6DF84},
    {UI_THEME_HA_ON, 0x42563B},
    {UI_THEME_HA_DANGER, 0xFFACA4},

    {0x0B0F14,0x74B8DF},{0x0B0D10,0x252C27},{0x05070A,0x6AB1D9},
    {0x171F28,0xF0E8CF},{0x171B20,0xF0E8CF},{0x151B22,0xF0E8CF},
    {0x101820,0xF0E8CF},{0x19222C,0xE4DBC0},{0x293440,0xA29B7D},
    {0x25303A,0x65715F},{0x2A3037,0x65715F},{0xF2F5F8,0x29372D},
    {0x8B98A8,0x665E47},{0x9AA4AF,0x665E47},{0x25C281,0x5B9F3D},
    {0xC0CCD9,0x344B33},{0x222832,0xDED8BD},{0x2D3744,0xC8D4AC},
    {0x1B2631,0xDED8BD},{0x203B32,0xC6D7B0},{0x2B3642,0x9EAA88},
    {0x2B6852,0x5B9F3D},{0xF5A524,0x7B612C},{0xEF4D5A,0xA5483D},
};

static const theme_map_t *theme_maps[UI_THEME_COUNT] = {
    NULL, midnight_map, cloud_map, mint_map, sakura_map, christmas_map, iphone_glass_map, liquid_glass_map, mario_map, eva_map, minecraft_map,
};
static const size_t theme_map_counts[UI_THEME_COUNT] = {
    0,
    sizeof(midnight_map) / sizeof(midnight_map[0]),
    sizeof(cloud_map) / sizeof(cloud_map[0]),
    sizeof(mint_map) / sizeof(mint_map[0]),
    sizeof(sakura_map) / sizeof(sakura_map[0]),
    sizeof(christmas_map) / sizeof(christmas_map[0]),
    sizeof(iphone_glass_map) / sizeof(iphone_glass_map[0]),
    sizeof(liquid_glass_map) / sizeof(liquid_glass_map[0]),
    sizeof(mario_map) / sizeof(mario_map[0]),
    sizeof(eva_map) / sizeof(eva_map[0]),
    sizeof(minecraft_map) / sizeof(minecraft_map[0]),
};

/* Tracked object colors: one entry per (object, selector, property). */
typedef struct color_entry {
    struct color_entry *next;
    lv_obj_t *obj;
    lv_color_t canonical;
    lv_style_selector_t selector;
    unsigned char property;
    unsigned char opacity;
} color_entry_t;

static color_entry_t *entries;
static int current;
static int render_index = -1;
static void (*global_style_hook)(int theme_index);
static const char *opacity_role_for_obj(lv_obj_t *obj);
static void track_opacity(lv_obj_t *obj, lv_opa_t opacity,
                          lv_style_selector_t selector, int property);

typedef ui_theme_config_t custom_theme_t;

static custom_theme_t custom_theme;
static custom_theme_t render_custom;

static custom_theme_t *active_custom(void)
{
    return render_index == UI_THEME_CUSTOM ? &render_custom : &custom_theme;
}

typedef struct opacity_role_entry {
    struct opacity_role_entry *next;
    lv_obj_t *obj;
    unsigned char role;
} opacity_role_entry_t;

static opacity_role_entry_t *opacity_roles;

static void custom_config_load(custom_theme_t *config)
{
    const char *path = getenv("K230_THEME_JSON");
    if(!path || !path[0]) path = "/root/app/k230_phone_ui/themes/custom.json";
    ui_theme_config_load(path, config);
}

static void custom_theme_load(void) { custom_config_load(&custom_theme); }
void ui_theme_render_load_custom(void) { custom_config_load(&render_custom); }

int ui_theme_render_begin(int index)
{
    int previous = render_index;
    render_index = index >= 0 && index < UI_THEME_COUNT ? index : -1;
    return previous;
}

void ui_theme_render_end(int previous) { render_index = previous; }

typedef struct { int index, previous; } render_scope_t;
static void render_scope_event(lv_event_t *event)
{
    render_scope_t *scope = lv_event_get_user_data(event);
    switch(lv_event_get_code(event)) {
    case LV_EVENT_DRAW_MAIN_BEGIN:
        scope->previous = ui_theme_render_begin(scope->index); break;
    case LV_EVENT_DRAW_MAIN_END:
        ui_theme_render_end(scope->previous); break;
    case LV_EVENT_DELETE:
        free(scope); break;
    default: break;
    }
}

void ui_theme_set_render_scope(lv_obj_t *obj, int index)
{
    render_scope_t *scope = calloc(1, sizeof(*scope));
    if(!scope) return;
    scope->index = index;
    lv_obj_add_event_cb(obj, render_scope_event, LV_EVENT_DRAW_MAIN_BEGIN, scope);
    lv_obj_add_event_cb(obj, render_scope_event, LV_EVENT_DRAW_MAIN_END, scope);
    lv_obj_add_event_cb(obj, render_scope_event, LV_EVENT_DELETE, scope);
}

int ui_theme_index(const char *id)
{
    int i;

    for(i = 0; id && i < UI_THEME_COUNT; ++i) {
        if(strcmp(id, theme_meta[i].id) == 0) {
            return i;
        }
    }
    return 0;
}

const char *ui_theme_id(int index)
{
    return theme_meta[index >= 0 && index < UI_THEME_COUNT ? index : 0].id;
}

const char *ui_theme_name(int index)
{
    return theme_meta[index >= 0 && index < UI_THEME_COUNT ? index : 0].name;
}

int ui_theme_current(void)
{
    return render_index >= 0 ? render_index : current;
}

void ui_theme_set_global_style_hook(void (*hook)(int theme_index))
{
    global_style_hook = hook;
}

void ui_theme_init(void)
{
    char id[24];

    custom_theme_load();
    render_custom = custom_theme;
    render_index = -1;
    if(ui_prefs_get("ui.theme", id, sizeof(id), "obsidian") != 0) {
        snprintf(id, sizeof(id), "%s", "obsidian");
    }
    current = ui_theme_index(id);
}

static uint32_t lookup_map(int theme, uint32_t canonical)
{
    const theme_map_t *map = theme_maps[theme];
    size_t i;

    for(i = 0; map && i < theme_map_counts[theme]; ++i) {
        if(map[i].canonical == canonical) {
            return map[i].mapped;
        }
    }
    /* Other skins inherit their existing Launcher roles. */
    switch(canonical) {
    case UI_THEME_HA_BG: return lookup_map(theme, 0x0B0F14);
    case UI_THEME_HA_BAR: return lookup_map(theme, 0x0B0D10);
    case UI_THEME_HA_BAR_INK:
    case UI_THEME_HA_INK: return lookup_map(theme, 0xF2F5F8);
    case UI_THEME_HA_SURFACE: return lookup_map(theme, 0x151B22);
    case UI_THEME_HA_EDGE: return lookup_map(theme, 0x293440);
    case UI_THEME_HA_MUTED: return lookup_map(theme, 0x9AA4AF);
    case UI_THEME_HA_ACCENT: return lookup_map(theme, 0x25C281);
    case UI_THEME_HA_ON: return lookup_map(theme, 0x203B32);
    case UI_THEME_HA_DANGER: return lookup_map(theme, 0xEF4D5A);
    default: break;
    }
    return 0;
}

static uint32_t custom_color(uint32_t canonical)
{
    switch(canonical) {
    case UI_THEME_HA_BG:
    case UI_THEME_HA_BAR:
    case 0x0B0F14:
    case 0x05070A:
    case 0x101418:
        return active_custom()->background;
    case 0x171F28: return active_custom()->surface;
    case UI_THEME_HA_SURFACE:
    case 0x171B20:
    case 0x151B22:
    case 0x101820:
    case 0x121923:
        return active_custom()->panel;
    case UI_THEME_HA_EDGE:
    case 0x293440: return active_custom()->border;
    case UI_THEME_HA_INK:
    case UI_THEME_HA_BAR_INK:
    case 0xF2F5F8: return active_custom()->text;
    case UI_THEME_HA_MUTED:
    case 0x8B98A8:
    case 0x9AA4AF: return active_custom()->muted;
    case UI_THEME_HA_ACCENT:
    case 0x25C281: return active_custom()->accent;
    case 0x1F3B2E: return active_custom()->success;
    case 0x2B6852: return active_custom()->success;
    case 0xF5A524: return active_custom()->warning;
    case UI_THEME_HA_DANGER:
    case 0xEF4D5A: return active_custom()->danger;
    case 0x222832: return active_custom()->button;
    case 0x2D3744: return active_custom()->button_pressed;
    case 0x1B2631: return active_custom()->control;
    case 0x2B3642:
    case 0xFFFFFF:
        return active_custom()->control;
    case UI_THEME_HA_ON:
    case 0x203B32: return active_custom()->control_active;
    default: return 0;
    }
}

static lv_color_t mapped(lv_color_t c, int property)
{
    int index = ui_theme_current();
    uint32_t hex = (uint32_t)c.red << 16 | (uint32_t)c.green << 8 |
                   (uint32_t)c.blue;
    uint32_t found;
    int r = c.red;
    int g = c.green;
    int b = c.blue;
    int max = r > g ? r : g;
    int min = r < g ? r : g;
    int l;

    if(index != 0 && (property == 0 || property == 1)) {
        switch(hex) {
        case 0x3DA5FF:
        case 0x2563EB:
        case 0x22D3EE:
        case 0x8B5CF6:
        case 0xEC4899:
        case 0xA855F7:
            return ui_theme_color(0x25C281);
        default:
            break;
        }
    }

    if(b > max) {
        max = b;
    }
    if(b < min) {
        min = b;
    }

    if(index == UI_THEME_CUSTOM) {
        found = custom_color(hex);
        if(found) {
            return lv_color_hex(found);
        }
    } else if(index != 0) {
        found = lookup_map(index, hex);
        if(found) {
            return lv_color_hex(found);
        }
    }

    /* Heuristic fallback for colors the design table does not cover:
     * neutral grays are re-slotted by luminance so old pages keep their
     * light/dark contrast; saturated semantic colors stay untouched. */
    if(max - min > 52) {
        return c;
    }
    l = (r + g + b) / 3;
    if(property == 1) { /* text */
        if(l >= 180) {
            return ui_theme_color(0xF2F5F8);
        }
        if(l >= 88) {
            return ui_theme_color(0x8B98A8);
        }
        return c;
    }
    if(property >= 2) { /* border / outline */
        if(l < 160) {
            return ui_theme_color(0x293440);
        }
        return c;
    }
    if(l < 21) {
        return ui_theme_color(0x0B0F14);
    }
    if(l < 36) {
        return ui_theme_color(0x171F28);
    }
    if(l < 88) {
        return ui_theme_color(0x293440);
    }
    return c;
}

lv_color_t ui_theme_map_color(uint32_t canonical, int property)
{
    return mapped(lv_color_hex(canonical), property);
}

lv_color_t ui_theme_color(uint32_t canonical)
{
    uint32_t found;

    if(ui_theme_current() == UI_THEME_CUSTOM) {
        found = custom_color(canonical);
        if(found) {
            return lv_color_hex(found);
        }
    }
    if(ui_theme_current() != 0) {
        found = lookup_map(ui_theme_current(), canonical);
        if(found) {
            return lv_color_hex(found);
        }
    }
    return lv_color_hex(canonical);
}

lv_color_t ui_theme_color_for_index(int theme_index, uint32_t canonical)
{
    uint32_t found;

    if(theme_index < 0 || theme_index >= UI_THEME_COUNT) {
        theme_index = 0;
    }
    if(theme_index == UI_THEME_CUSTOM) {
        found = custom_color(canonical);
        if(found) {
            return lv_color_hex(found);
        }
    } else if(theme_index != 0) {
        found = lookup_map(theme_index, canonical);
        if(found) {
            return lv_color_hex(found);
        }
    }
    return lv_color_hex(canonical);
}

int ui_theme_scrollbars_visible(void)
{
    return 0;
}

int ui_theme_status_icon_enabled(const char *id)
{
    static const char *const ids[] = {
        "volume", "gnss", "lte", "wifi", "bluetooth", "battery",
    };
    int i;

    if(ui_theme_current() != UI_THEME_CUSTOM || !id) {
        return 1;
    }
    for(i = 0; i < 6; i++) {
        if(strcmp(id, ids[i]) == 0) {
            return active_custom()->status_icon[i];
        }
    }
    return 1;
}

int ui_theme_font_size_delta(void)
{
    return ui_theme_current() == UI_THEME_CUSTOM ? active_custom()->font_delta : 0;
}

const char *ui_theme_font_path(const char *role)
{
    if(ui_theme_current() == UI_THEME_CUSTOM && role && strcmp(role, "ui") == 0 &&
       active_custom()->font_path[0]) {
        return active_custom()->font_path;
    }
    return NULL;
}

int ui_theme_opacity_for_role(const char *role, int value)
{
    int scale = 100;

    if(ui_theme_current() == UI_THEME_CUSTOM && role) {
        if(strcmp(role, "panel") == 0) {
            scale = active_custom()->panel_opa;
        } else if(strcmp(role, "control") == 0) {
            scale = active_custom()->control_opa;
        } else {
            scale = active_custom()->page_opa;
        }
    }
    value = value < 0 ? 0 : value > 255 ? 255 : value;
    return value * scale / 100;
}

static void opacity_role_deleted(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_target(event);
    opacity_role_entry_t **item = &opacity_roles;

    while(*item) {
        if((*item)->obj == obj) {
            opacity_role_entry_t *deleted_entry = *item;
            *item = deleted_entry->next;
            free(deleted_entry);
        } else {
            item = &(*item)->next;
        }
    }
}

void ui_theme_set_opacity_role(lv_obj_t *obj, const char *role)
{
    opacity_role_entry_t *entry;
    unsigned char kind = role && strcmp(role, "panel") == 0 ? 1 :
                         role && strcmp(role, "control") == 0 ? 2 : 0;

    if(!obj) {
        return;
    }
    for(entry = opacity_roles; entry; entry = entry->next) {
        if(entry->obj == obj) {
            entry->role = kind;
            lv_obj_set_style_bg_opa(
                obj, (lv_opa_t)ui_theme_opacity_for_role(
                         kind == 1 ? "panel" : kind == 2 ? "control" : "page",
                         LV_OPA_COVER), 0);
            return;
        }
    }
    entry = malloc(sizeof(*entry));
    if(!entry) {
        return;
    }
    entry->obj = obj;
    entry->role = kind;
    entry->next = opacity_roles;
    opacity_roles = entry;
    lv_obj_add_event_cb(obj, opacity_role_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_set_style_bg_opa(
        obj, (lv_opa_t)ui_theme_opacity_for_role(
                 kind == 1 ? "panel" : kind == 2 ? "control" : "page",
                 LV_OPA_COVER), 0);
}

static const char *opacity_role_for_obj(lv_obj_t *obj)
{
    opacity_role_entry_t *entry;

    for(entry = opacity_roles; entry; entry = entry->next) {
        if(entry->obj == obj) {
            return entry->role == 1 ? "panel" :
                   entry->role == 2 ? "control" : "page";
        }
    }
    return lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE) ? "control" : "page";
}

void ui_theme_set_bg_opa(lv_obj_t *obj, lv_opa_t value,
                         lv_style_selector_t selector)
{
    track_opacity(obj, value, selector, 4);
}

void ui_theme_set_text_opa(lv_obj_t *obj, lv_opa_t value,
                           lv_style_selector_t selector)
{
    track_opacity(obj, value, selector, 5);
}

void ui_theme_set_scrollbar_mode(lv_obj_t *obj, lv_scrollbar_mode_t mode)
{
    (void)mode;
    lv_obj_set_scrollbar_mode(
        obj, ui_theme_scrollbars_visible() ? LV_SCROLLBAR_MODE_AUTO :
                                             LV_SCROLLBAR_MODE_OFF);
}

static void write_entry(color_entry_t *e)
{
    lv_color_t c = mapped(e->canonical, e->property);

    switch(e->property) {
    case 0:
        lv_obj_set_style_bg_color(e->obj, c, e->selector);
        break;
    case 1:
        lv_obj_set_style_text_color(e->obj, c, e->selector);
        break;
    case 2:
        lv_obj_set_style_border_color(e->obj, c, e->selector);
        break;
    case 3:
        lv_obj_set_style_outline_color(e->obj, c, e->selector);
        break;
    case 4:
        lv_obj_set_style_bg_opa(
            e->obj, (lv_opa_t)ui_theme_opacity_for_role(
                        opacity_role_for_obj(e->obj), e->opacity), e->selector);
        break;
    default:
        lv_obj_set_style_text_opa(
            e->obj, (lv_opa_t)ui_theme_opacity_for_role("page", e->opacity),
            e->selector);
        break;
    }
}

static void deleted(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_target(event);
    color_entry_t **p = &entries;

    while(*p) {
        color_entry_t *e = *p;

        if(e->obj == obj) {
            *p = e->next;
            free(e);
        } else {
            p = &e->next;
        }
    }
}

static void track(lv_obj_t *obj, lv_color_t c, lv_style_selector_t selector,
                  int property)
{
    color_entry_t *e;
    int seen = 0;

    for(e = entries; e; e = e->next) {
        if(e->obj == obj) {
            seen = 1;
            if(e->selector == selector && e->property == property) {
                break;
            }
        }
    }
    if(!e) {
        e = calloc(1, sizeof(*e));
        if(!e) {
            return;
        }
        e->obj = obj;
        e->selector = selector;
        e->property = (unsigned char)property;
        e->next = entries;
        entries = e;
        if(!seen) {
            lv_obj_add_event_cb(obj, deleted, LV_EVENT_DELETE, NULL);
        }
    }
    e->canonical = c;
    write_entry(e);
}

static void track_opacity(lv_obj_t *obj, lv_opa_t opacity,
                          lv_style_selector_t selector, int property)
{
    color_entry_t *entry;
    int seen = 0;

    if(!obj) {
        return;
    }
    for(entry = entries; entry; entry = entry->next) {
        if(entry->obj == obj) {
            seen = 1;
            if(entry->selector == selector && entry->property == property) {
                break;
            }
        }
    }
    if(!entry) {
        entry = calloc(1, sizeof(*entry));
        if(!entry) {
            return;
        }
        entry->obj = obj;
        entry->selector = selector;
        entry->property = (unsigned char)property;
        entry->next = entries;
        entries = entry;
        if(!seen) {
            lv_obj_add_event_cb(obj, deleted, LV_EVENT_DELETE, NULL);
        }
    }
    entry->opacity = (unsigned char)opacity;
    write_entry(entry);
}

void ui_theme_set_bg(lv_obj_t *obj, lv_color_t c, lv_style_selector_t selector)
{
    track(obj, c, selector, 0);
}

void ui_theme_set_bg_fixed(lv_obj_t *obj, lv_color_t c,
                           lv_style_selector_t selector)
{
    lv_obj_set_style_bg_color(obj, c, selector);
}

void ui_theme_set_text(lv_obj_t *obj, lv_color_t c,
                       lv_style_selector_t selector)
{
    track(obj, c, selector, 1);
}

void ui_theme_set_border(lv_obj_t *obj, lv_color_t c,
                         lv_style_selector_t selector)
{
    track(obj, c, selector, 2);
}

void ui_theme_set_outline(lv_obj_t *obj, lv_color_t c,
                          lv_style_selector_t selector)
{
    track(obj, c, selector, 3);
}

int ui_theme_apply(int index)
{
    color_entry_t *e;
    opacity_role_entry_t *role;

    if(index < 0 || index >= UI_THEME_COUNT) {
        index = 0;
    }
    current = index;
    for(role = opacity_roles; role; role = role->next) {
        if(lv_obj_is_valid(role->obj)) {
            const char *name = role->role == 1 ? "panel" :
                               role->role == 2 ? "control" : "page";
            lv_obj_set_style_bg_opa(
                role->obj, (lv_opa_t)ui_theme_opacity_for_role(name,
                                                               LV_OPA_COVER),
                0);
        }
    }
    for(e = entries; e; e = e->next) {
        write_entry(e);
    }
    if(global_style_hook) {
        global_style_hook(index);
    }
    if(lv_display_get_default()) {
        lv_obj_invalidate(lv_screen_active());
        lv_obj_invalidate(lv_layer_top());
    }
    return 0;
}

int ui_theme_reload_custom(void)
{
    custom_theme_load();
    if(current == UI_THEME_CUSTOM) {
        return ui_theme_apply(UI_THEME_CUSTOM);
    }
    return 0;
}

uint32_t ui_theme_semantic_color(int index)
{
    static const uint32_t canonical[6] = {
        0x3DA5FF, 0x8B5CF6, 0x25C281, 0x8B98A8, 0x8B5CF6, 0xF59E0B,
    };

    if(index < 0) {
        index = -index;
    }
    index %= 6;
    return ui_theme_current() == UI_THEME_CUSTOM ? active_custom()->semantic[index] :
           ((uint32_t)ui_theme_color(canonical[index]).red << 16) |
           ((uint32_t)ui_theme_color(canonical[index]).green << 8) |
           ui_theme_color(canonical[index]).blue;
}
