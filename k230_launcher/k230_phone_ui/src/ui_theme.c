#define UI_THEME_IMPLEMENTATION
#include "ui_theme.h"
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
};

static const theme_map_t midnight_map[] = {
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

static const theme_map_t *theme_maps[UI_THEME_COUNT] = {
    NULL, midnight_map, cloud_map, mint_map, sakura_map,
};
static const size_t theme_map_counts[UI_THEME_COUNT] = {
    0,
    sizeof(midnight_map) / sizeof(midnight_map[0]),
    sizeof(cloud_map) / sizeof(cloud_map[0]),
    sizeof(mint_map) / sizeof(mint_map[0]),
    sizeof(sakura_map) / sizeof(sakura_map[0]),
};

/* Tracked object colors: one entry per (object, selector, property). */
typedef struct color_entry {
    struct color_entry *next;
    lv_obj_t *obj;
    lv_color_t canonical;
    lv_style_selector_t selector;
    unsigned char property;
} color_entry_t;

static color_entry_t *entries;
static int current;
static void (*global_style_hook)(int theme_index);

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
    return current;
}

void ui_theme_set_global_style_hook(void (*hook)(int theme_index))
{
    global_style_hook = hook;
}

void ui_theme_init(void)
{
    char id[24];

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
    return 0;
}

static lv_color_t mapped(lv_color_t c, int property)
{
    int index = current;
    uint32_t hex = (uint32_t)c.red << 16 | (uint32_t)c.green << 8 |
                   (uint32_t)c.blue;
    uint32_t found;
    int r = c.red;
    int g = c.green;
    int b = c.blue;
    int max = r > g ? r : g;
    int min = r < g ? r : g;
    int l;

    if(b > max) {
        max = b;
    }
    if(b < min) {
        min = b;
    }

    if(index != 0) {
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

    if(current != 0) {
        found = lookup_map(current, canonical);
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
    if(theme_index != 0) {
        found = lookup_map(theme_index, canonical);
        if(found) {
            return lv_color_hex(found);
        }
    }
    return lv_color_hex(canonical);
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
    default:
        lv_obj_set_style_outline_color(e->obj, c, e->selector);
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

    if(index < 0 || index >= UI_THEME_COUNT) {
        index = 0;
    }
    current = index;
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
