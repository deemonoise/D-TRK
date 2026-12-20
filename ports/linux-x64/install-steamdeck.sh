#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
chmod +x "$HERE/d-trk" "$HERE/d-trk.sh"

APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/256x256/apps"
mkdir -p "$APP_DIR" "$ICON_DIR"

ICON_LINE=""
if [[ -f "$HERE/d-trk.png" ]]; then
  cp "$HERE/d-trk.png" "$ICON_DIR/d-trk.png"
  ICON_LINE="Icon=$HERE/d-trk.png"
fi

DESKTOP_FILE="$APP_DIR/d-trk.desktop"
cat > "$DESKTOP_FILE" <<EOF
[Desktop Entry]
Type=Application
Name=D-TRK
Comment=16-track pocket MIDI tracker & synthesizer
Exec=$HERE/d-trk.sh
Path=$HERE
$ICON_LINE
StartupWMClass=d-trk
Terminal=false
Categories=AudioVideo;Audio;Music;
EOF
chmod +x "$DESKTOP_FILE"

if [[ -d "$HOME/Desktop" ]]; then
  cp "$DESKTOP_FILE" "$HOME/Desktop/D-TRK.desktop"
  chmod +x "$HOME/Desktop/D-TRK.desktop"
fi
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true

# Install Steam Gaming Mode artwork (capsule, wide, hero, logo, icon) and shortcut if Steam is present.
if command -v python3 >/dev/null 2>&1; then
  python3 - "$HERE" "$DESKTOP_FILE" <<'PY'
import glob, os, shutil, struct, sys, zlib

here = sys.argv[1]
desktop_file = sys.argv[2]
steam_roots = [
    os.path.expanduser("~/.local/share/Steam/userdata"),
    os.path.expanduser("~/.steam/steam/userdata"),
]
seen = set()
user_dirs = []
for root in steam_roots:
    for cfg in sorted(glob.glob(os.path.join(root, "*", "config"))):
        uid = os.path.basename(os.path.dirname(cfg))
        if uid == "0" or not uid.isdigit():
            continue
        real = os.path.realpath(cfg)
        if real not in seen:
            seen.add(real)
            user_dirs.append(cfg)

art_map = [
    ("steam-wide.png", "{appid}.png"),
    ("steam-capsule.png", "{appid}p.png"),
    ("steam-hero.png", "{appid}_hero.png"),
    ("steam-logo.png", "{appid}_logo.png"),
    ("d-trk.png", "{appid}_icon.png"),
]

def read_vdf_map(data, pos):
    items = []
    while pos < len(data):
        t = data[pos]
        pos += 1
        if t == 0x08:
            break
        nul = data.index(0, pos)
        key = data[pos:nul].decode("utf-8", "replace")
        pos = nul + 1
        if t == 0x00:
            val, pos = read_vdf_map(data, pos)
        elif t == 0x01:
            end = data.index(0, pos)
            val = data[pos:end].decode("utf-8", "replace")
            pos = end + 1
        elif t == 0x02:
            val = struct.unpack_from("<I", data, pos)[0]
            pos += 4
        else:
            raise ValueError(f"Unsupported VDF type 0x{t:02x}")
        items.append((t, key, val))
    return items, pos

def write_vdf_map(items):
    out = bytearray()
    for t, key, val in items:
        out.append(t)
        out.extend(key.encode("utf-8") + b"\x00")
        if t == 0x00:
            out.extend(write_vdf_map(val))
        elif t == 0x01:
            out.extend(val.encode("utf-8") + b"\x00")
        elif t == 0x02:
            out.extend(struct.pack("<I", val & 0xFFFFFFFF))
    out.append(0x08)
    return bytes(out)

def find_dtrk_appids(shortcuts_items):
    appids = []
    for t, _, entry in shortcuts_items:
        if t != 0x00:
            continue
        kv = {k.lower(): v for _, k, v in entry}
        name = str(kv.get("appname", ""))
        exe = str(kv.get("exe", ""))
        if name.lower() == "d-trk" or "d-trk.sh" in exe or "/d-trk\"" in exe or exe.endswith("/d-trk"):
            if "appid" in kv:
                appids.append(int(kv["appid"]) & 0xFFFFFFFF)
    return appids

for cfg in user_dirs:
    vdf_path = os.path.join(cfg, "shortcuts.vdf")
    grid_dir = os.path.join(cfg, "grid")
    os.makedirs(grid_dir, exist_ok=True)
    appids = []
    root_items = None
    if os.path.isfile(vdf_path):
        try:
            raw = open(vdf_path, "rb").read()
            root_items, _ = read_vdf_map(raw, 0)
            for t, k, v in root_items:
                if t == 0x00 and k.lower() == "shortcuts":
                    appids = find_dtrk_appids(v)
                    break
        except Exception as exc:
            print(f"Warning: could not parse {vdf_path}: {exc}")

    # If D-TRK isn't in shortcuts.vdf yet, add it cleanly (only for active Steam profiles with localconfig.vdf).
    if not appids and os.path.isfile(os.path.join(cfg, "localconfig.vdf")):
        exe_str = f'"{os.path.join(here, "d-trk.sh")}"'
        appname = "D-TRK"
        appid = (zlib.crc32((exe_str + appname).encode("utf-8")) | 0x80000000) & 0xFFFFFFFF
        if root_items is None:
            root_items = [(0x00, "shortcuts", [])]
        sc_list = None
        for idx, (t, k, v) in enumerate(root_items):
            if t == 0x00 and k.lower() == "shortcuts":
                sc_list = v
                break
        if sc_list is None:
            sc_list = []
            root_items.append((0x00, "shortcuts", sc_list))
        next_idx = str(len(sc_list))
        icon_path = os.path.join(here, "d-trk.png") if os.path.isfile(os.path.join(here, "d-trk.png")) else ""
        entry = [
            (0x02, "appid", appid),
            (0x01, "AppName", appname),
            (0x01, "Exe", exe_str),
            (0x01, "StartDir", here + "/"),
            (0x01, "icon", icon_path),
            (0x01, "ShortcutPath", desktop_file),
            (0x01, "LaunchOptions", ""),
            (0x02, "IsHidden", 0),
            (0x02, "AllowDesktopConfig", 1),
            (0x02, "AllowOverlay", 1),
            (0x02, "OpenVR", 0),
            (0x02, "Devkit", 0),
            (0x01, "DevkitGameID", ""),
            (0x02, "DevkitOverrideAppID", 0),
            (0x02, "LastPlayTime", 0),
            (0x01, "FlatpakAppID", ""),
            (0x00, "tags", []),
        ]
        sc_list.append((0x00, next_idx, entry))
        if os.path.isfile(vdf_path):
            shutil.copy2(vdf_path, vdf_path + ".bak")
        with open(vdf_path, "wb") as f:
            f.write(write_vdf_map(root_items))
        appids = [appid]
        print(f"Added D-TRK to Steam shortcuts ({vdf_path}, appid={appid})")

    for appid in appids:
        copied = 0
        for src_name, dst_fmt in art_map:
            src_path = os.path.join(here, src_name)
            if os.path.isfile(src_path):
                shutil.copy2(src_path, os.path.join(grid_dir, dst_fmt.format(appid=appid)))
                copied += 1
        if copied:
            print(f"Installed {copied} Steam Gaming Mode artwork files for appid={appid} in {grid_dir}")
PY
fi

echo "Installed D-TRK desktop shortcut:"
echo "  $DESKTOP_FILE"
echo "Return to Steam Gaming Mode (or restart Steam) to see D-TRK with full artwork."
