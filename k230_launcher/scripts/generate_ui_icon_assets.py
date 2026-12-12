#!/usr/bin/env python3
"""Build the Launcher monochrome icon masks from its app icon SVGs."""

import argparse
import math
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
ICON_DIR = ROOT / "k230_phone_ui/src/icons/app"
OUTPUT = ROOT / "k230_phone_ui/src/ui_icon_assets.c"
SIZE = 96
SKINS = ("obsidian", "midnight", "cloud", "mint", "sakura")


def skin_shape_svg(name: str) -> bytes:
    if name == "obsidian":
        shape = '<polygon points="15,0 81,0 96,15 96,81 81,96 15,96 0,81 0,15"/>'
    elif name == "midnight":
        shape = '<circle cx="48" cy="48" r="45"/>'
    elif name == "cloud":
        shape = '<rect x="2" y="2" width="92" height="92" rx="22"/>'
    elif name == "mint":
        shape = '<rect x="2" y="2" width="92" height="92" rx="26"/>'
    else:
        shape = '<ellipse cx="48" cy="48" rx="43" ry="45"/>'
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{SIZE}" '
            f'height="{SIZE}" viewBox="0 0 {SIZE} {SIZE}">'
            f'<g fill="#FFFFFF">{shape}</g></svg>').encode()


def skin_outline_svg(name: str) -> bytes:
    if name == "sakura":
        dashes = []
        for index in range(30):
            angle = index * 2 * math.pi / 30
            center_x = 48 + 28 * math.cos(angle)
            center_y = 48 + 28 * math.sin(angle)
            tangent_x = -28 * math.sin(angle)
            tangent_y = 28 * math.cos(angle)
            tangent_length = math.hypot(tangent_x, tangent_y)
            tangent_x /= tangent_length
            tangent_y /= tangent_length
            normal_x = math.cos(angle)
            normal_y = math.sin(angle)
            normal_length = math.hypot(normal_x, normal_y)
            normal_x /= normal_length
            normal_y /= normal_length
            points = []
            for along, across in ((-2.4, -1.2), (2.4, -1.2),
                                  (2.4, 1.2), (-2.4, 1.2)):
                x = center_x + tangent_x * along + normal_x * across
                y = center_y + tangent_y * along + normal_y * across
                points.append(f'{x:.2f},{y:.2f}')
            dashes.append(
                f'<polygon points="{" ".join(points)}" '
                'fill="#FFFFFF"/>')
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{SIZE}" '
                f'height="{SIZE}" viewBox="0 0 {SIZE} {SIZE}">'
                '<rect width="96" height="96" fill="#000000"/>'
                + ''.join(dashes) + '</svg>').encode()

    outer, inner = {
        "obsidian": (
            '<polygon points="15,0 81,0 96,15 96,81 81,96 15,96 0,81 0,15"/>',
            '<polygon points="18,3 79,3 93,16 93,79 79,93 17,93 3,79 3,16"/>',
        ),
        "midnight": (
            '<circle cx="48" cy="48" r="45"/>',
            '<circle cx="48" cy="48" r="41"/>',
        ),
        "cloud": (
            '<rect x="2" y="2" width="92" height="92" rx="22"/>',
            '<rect x="5" y="5" width="86" height="86" rx="18"/>',
        ),
        "mint": (
            '<rect x="2" y="2" width="92" height="92" rx="26"/>',
            '<rect x="5" y="5" width="86" height="86" rx="23"/>',
        ),
    }[name]
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{SIZE}" '
            f'height="{SIZE}" viewBox="0 0 {SIZE} {SIZE}">'
            f'<rect width="96" height="96" fill="#000000"/>'
            f'<g fill="#FFFFFF">{outer}</g>'
            f'<g fill="#000000">{inner}</g></svg>').encode()


def c_identifier(name: str) -> str:
    return "".join(char if char.isalnum() else "_" for char in name)


def glyph_svg(path: Path) -> bytes:
    root = ET.parse(path).getroot()
    paths = [child for child in list(root)
             if child.tag.rsplit("}", 1)[-1] == "path"]
    if not paths:
        raise ValueError(f"No glyph path in {path}")

    for child in list(root):
        if child not in paths:
            root.remove(child)
    for glyph in paths:
        glyph.set("fill", "#FFFFFF")
        glyph.attrib.pop("stroke", None)

    ET.register_namespace("", "http://www.w3.org/2000/svg")
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)


def alpha_mask(svg: bytes, converter: str) -> bytes:
    with tempfile.NamedTemporaryFile(suffix=".svg") as source:
        source.write(svg)
        source.flush()
        result = subprocess.run(
            [converter, "-background", "none", "-density", "384",
             source.name, "-resize", f"{SIZE}x{SIZE}!", "-alpha", "extract",
             "-depth", "8", "gray:-"],
            check=True,
            stdout=subprocess.PIPE,
        )
    data = result.stdout
    expected = SIZE * SIZE
    if len(data) != expected:
        raise ValueError(f"Expected {expected} mask bytes, got {len(data)}")
    if not any(data):
        raise ValueError("Rendered glyph is empty")
    return data


def skin_mask(svg: bytes, converter: str, outline: bool = False) -> bytes:
    with tempfile.NamedTemporaryFile(suffix=".svg") as source:
        source.write(svg)
        source.flush()
        background = "black" if outline else "none"
        command = [converter, "-background", background, "-density", "384",
                   source.name,
                   "-resize", f"{SIZE}x{SIZE}!", "-depth", "8"]
        if outline:
            command += ["-alpha", "remove", "-alpha", "off", "-colorspace",
                        "Gray", "gray:-"]
        else:
            command += ["-alpha", "extract", "gray:-"]
        result = subprocess.run(
            command,
            check=True,
            stdout=subprocess.PIPE,
        )
    if len(result.stdout) != SIZE * SIZE or not any(result.stdout):
        raise ValueError("Invalid skin icon mask")
    return result.stdout


def format_bytes(data: bytes) -> str:
    lines = []
    for offset in range(0, len(data), 16):
        values = ", ".join(f"0x{byte:02X}" for byte in data[offset:offset + 16])
        lines.append(f"    {values},")
    return "\n".join(lines)


def generate(converter: str) -> str:
    skin_entries = []
    for skin in SKINS:
        for layer in ("background", "outline"):
            svg = skin_outline_svg(skin) if layer == "outline" else \
                skin_shape_svg(skin)
            mask = skin_mask(svg, converter, outline=layer == "outline")
            skin_entries.append(f"""static const uint8_t skin_{skin}_{layer}_data[{SIZE * SIZE}] = {{
{format_bytes(mask)}
}};

static const lv_image_dsc_t skin_{skin}_{layer} = {{
    .header = {{
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_A8,
        .flags = 0,
        .w = {SIZE},
        .h = {SIZE},
        .stride = {SIZE},
    }},
    .data_size = sizeof(skin_{skin}_{layer}_data),
    .data = skin_{skin}_{layer}_data,
}};""")

    entries = []
    for svg_path in sorted(ICON_DIR.glob("*.svg")):
        name = svg_path.stem
        identifier = c_identifier(name)
        mask = alpha_mask(glyph_svg(svg_path), converter)
        entries.append(f"""static const uint8_t glyph_{identifier}_data[{SIZE * SIZE}] = {{
{format_bytes(mask)}
}};

static const lv_image_dsc_t glyph_{identifier} = {{
    .header = {{
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_A8,
        .flags = 0,
        .w = {SIZE},
        .h = {SIZE},
        .stride = {SIZE},
    }},
    .data_size = sizeof(glyph_{identifier}_data),
    .data = glyph_{identifier}_data,
}};""")

    lookup = "\n".join(
        f'    {{"{path.stem}", &glyph_{c_identifier(path.stem)}}},'
        for path in sorted(ICON_DIR.glob("*.svg"))
    )
    return f'''#include "ui_icon_assets.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define UI_ICON_GLYPH_SIZE {SIZE}

typedef struct {{
    const char *name;
    const lv_image_dsc_t *image;
}} glyph_entry_t;

{chr(10).join(skin_entries)}

{chr(10).join(entries)}

static const lv_image_dsc_t *const skin_assets[] = {{
    &skin_obsidian_background, &skin_midnight_background,
    &skin_cloud_background, &skin_mint_background, &skin_sakura_background,
}};
static const lv_image_dsc_t *const skin_outline_assets[] = {{
    &skin_obsidian_outline, &skin_midnight_outline,
    &skin_cloud_outline, &skin_mint_outline, &skin_sakura_outline,
}};

static const glyph_entry_t glyphs[] = {{
{lookup}
}};

const lv_image_dsc_t *ui_icon_asset_for_name(const char *name)
{{
    if(!name) return NULL;
    for(size_t i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i) {{
        if(strcmp(name, glyphs[i].name) == 0) return glyphs[i].image;
    }}
    return NULL;
}}

const lv_image_dsc_t *ui_icon_asset_for_name_size(const char *name,
                                                  int size_px)
{{
    (void)size_px;
    return ui_icon_asset_for_name(name);
}}

const lv_image_dsc_t *ui_icon_skin_asset(int theme_index)
{{
    if(theme_index < 0) theme_index = 0;
    if(theme_index >= {len(SKINS)}) theme_index = {len(SKINS) - 1};
    return skin_assets[theme_index];
}}

const lv_image_dsc_t *ui_icon_skin_outline_asset(int theme_index)
{{
    if(theme_index < 0) theme_index = 0;
    if(theme_index >= {len(SKINS)}) theme_index = {len(SKINS) - 1};
    return skin_outline_assets[theme_index];
}}
'''


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--converter", default="magick")
    parser.add_argument("--output", type=Path, default=OUTPUT)
    args = parser.parse_args()
    contents = generate(args.converter)
    args.output.write_text(contents, encoding="utf-8")
    print(f"Generated {len(SKINS)} skin masks and "
          f"{len(list(ICON_DIR.glob('*.svg')))} glyph masks")


if __name__ == "__main__":
    main()
