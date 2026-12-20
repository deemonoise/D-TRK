#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [[ -z "${DTRK_DATA:-}" ]]; then
  if [[ -w "$HERE" ]]; then
    export DTRK_DATA="$HERE/userdata"
  else
    export DTRK_DATA="${XDG_DATA_HOME:-$HOME/.local/share}/d-trk"
  fi
fi
mkdir -p "$DTRK_DATA"

IS_DECK=0
if [[ "${SteamDeck:-0}" == "1" ]] || [[ "${DTRK_DEVICE:-}" == "steamdeck" ]]; then
  IS_DECK=1
elif [[ -r /etc/os-release ]] && grep -qi 'steamos' /etc/os-release; then
  IS_DECK=1
fi

if [[ "$IS_DECK" == "1" ]]; then
  export DTRK_DEVICE="${DTRK_DEVICE:-steamdeck}"
  export DTRK_DECK="${DTRK_DECK:-1}"
  export DTRK_FACE_LAYOUT="${DTRK_FACE_LAYOUT:-xbox}"
  # Prevent SteamOS / SDL from double-reporting touchscreen taps as mouse clicks.
  export SDL_TOUCH_MOUSE_EVENTS=0
  # In Steam Deck Desktop Mode (outside Gaming Mode / Gamescope), Steam mirrors
  # controller A -> Enter, D-pad -> Arrow keys, Select -> Tab, and R2 -> Left Mouse.
  if [[ -z "${GAMESCOPE_WAYLAND_DISPLAY:-}" && -z "${SteamGamepadUI:-}" ]]; then
    export DTRK_STEAM_DESKTOP="${DTRK_STEAM_DESKTOP:-1}"
  fi
else
  export DTRK_DEVICE="${DTRK_DEVICE:-linux-x64}"
  export DTRK_FACE_LAYOUT="${DTRK_FACE_LAYOUT:-xbox}"
fi

exec "$HERE/d-trk" "$@"
