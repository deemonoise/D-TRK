#!/usr/bin/env python3
"""Compile the Dice menu and its stable saved-selection keys from data/dice-menu.json."""
import argparse
import binascii
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def identifier(name):
    result = "".join(word.capitalize() for word in re.findall(r"[a-zA-Z0-9]+", name))
    return "Style" + result if result[0].isdigit() else result


def generate(menu, legacy):
    ids = {}
    genres = []
    rows = []
    for group, styles in menu.items():
        genres.append(f"  {{{json.dumps(group)}, {len(rows)}, {len(styles)}}},")
        for style in styles:
            key = binascii.crc_hqx(f"{group}/{style}".encode("utf-8"), 0xFFFF)
            if not key or key in ids.values() or style in ids:
                raise ValueError(f"duplicate saved selection key for {group}/{style}")
            ids[style] = key
            rows.append(f"  {{Style::{identifier(style)}, {json.dumps(style)}}},")
    enums = "\n".join(f"  {identifier(style)} = 0x{key:04x}," for style, key in ids.items())
    migration = "\n".join(
        f"  {{{coord.replace('/', ', ')}, Style::{identifier(style)}}}," for coord, style in legacy.items()
    )
    head = f"""// Generated from data/dice-menu.json by scripts/generate_dice_menu.py.
#pragma once
#include <stdint.h>

namespace mt {{
enum class Style : uint16_t {{
  Invalid = 0,
{enums}
}};
struct DiceSelection {{ uint8_t genre, style; }};

constexpr int kDiceRoles = 6;
constexpr int kDiceVariants = 16;
constexpr uint8_t kDiceVariantAuto = kDiceVariants;

int diceGenreCount();
const char* diceGenreName(int genre);
int diceStyleCount(int genre);
const char* diceStyleName(int genre, int style);
Style diceStyleKey(int genre, int style);
DiceSelection diceSelection(Style key);
Style diceLegacyStyleKey(int genre, int style);
const char* diceTrackName(int genre, int style, int track);
}}  // namespace mt
"""
    groups = "\n".join(genres)
    entries = "\n".join(rows)
    data = f"""// Generated from the menu and legacy selection map by scripts/generate_dice_menu.py.
constexpr Genre kGenres[] = {{
{groups}
}};
constexpr MenuEntry kMenu[] = {{
{entries}
}};
constexpr LegacySelection kLegacySelections[] = {{
{migration}
}};
"""
    return { "dice_menu.h": head, "dice_menu_data.inc": data }


def main():
    cli = argparse.ArgumentParser()
    cli.add_argument("--check", action="store_true")
    args = cli.parse_args()
    menu = json.loads((ROOT / "data/dice-menu.json").read_text())
    legacy = json.loads((ROOT / "data/dice-legacy-selection.json").read_text())
    for name, content in generate(menu, legacy).items():
        target = ROOT / "lib/core/src" / name
        if args.check:
            if not target.is_file() or target.read_text() != content:
                raise SystemExit(f"{target} needs to be regenerated")
        else:
            target.write_text(content)


if __name__ == "__main__":
    main()
