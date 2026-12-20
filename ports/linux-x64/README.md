# D-TRK for Steam Deck & Linux x64

Native `x86_64` Linux build of **D-TRK** with full touchscreen + mouse support, Xbox/Steam Deck gamepad controls, left-stick navigation, USB/PipeWire audio & MIDI, and the **1280×800 Studio Deck** control surface.

## Running the Prebuilt Release

Extract the archive anywhere (for example `~/Applications/D-TRK`) and run:

```bash
./d-trk.sh                # fullscreen (auto-enables Studio Deck on Steam Deck)
./d-trk.sh --windowed     # 960x640 HD (or 1280x800 with --deck) resizable window
./d-trk.sh --deck         # force 1280x800 Studio Deck panels on any Linux PC
./d-trk.sh --no-deck      # classic 3:2 full-screen without side panels (still uses smooth 960x640 HD font; set DTRK_HD=0 for retro pixels)
```

Only `libSDL2-2.0.so.0` is required at runtime (preinstalled on SteamOS; on Ubuntu/Debian: `sudo apt install libsdl2-2.0-0`, on Arch: `sudo pacman -S sdl2`, on Fedora: `sudo dnf install SDL2`).

### Steam Deck Setup (Gaming Mode + Desktop Mode)

1. Copy the extracted folder to your Steam Deck (e.g. `/home/deck/Applications/D-TRK`).
2. Run `./install-steamdeck.sh` once in Desktop Mode — it creates the Desktop/Applications shortcut, adds **D-TRK** to Steam automatically (if not added yet), and installs all 5 Steam Gaming Mode artwork assets (portrait capsule, wide capsule, hero banner, transparent logo, and icon).
3. Switch back to **Gaming Mode** and launch **D-TRK** (recommended controller template: **Gamepad with Mouse Trackpad**, default).

## Studio Deck Layout (`1280×800`)

The core tracker renders smoothly at native **960×640 HD** (antialiased DejaVu Sans Mono typography, crisp anti-aliased waveforms and controls) with full direct touchscreen support (tap, drag faders, draw wavetables, move sample markers — just like the DIY hardware unit), surrounded by multitouch performance panels:

- **Bottom Panel (`960×160`) — 8 Multitouch Pads**:
  - **PERF**: 8 punch-in effects from `PROJ → PERF` with live names, depths, multitouch (hold several at once), **LATCH**, and **CLEAR**.
  - **MUTE**: Live track **Mute** / **Solo** (`1–8` / `9–16`) from any screen.
  - **PADS**: Live playable scale pads (with **OCT −/+**) or **KIT** drum pads (`1–8` / `9–16`), with live recording when **REC** is armed.
- **Right Panel (`320×800`) — Performance Deck**:
  - **PLAY / STOP**, **REC** (Notes + Motion), **FILL** (hold), **UNDO**, **LATCH**, and **FULL** (toggles between Studio Deck and `1200×800` fullscreen — tap the right-edge **DECK** strip to return).
  - **Scene Crossfader (`A1 ◄═══●═══► B2`)** + scene selectors available from every screen.
  - **XY PAD / KNOBS** tabs:
    - **XY PAD**: Touch-controlled dual-axis PERF pad (`PROJ → PERF`) usable directly alongside `GRID` / `MIX`.
    - **KNOBS**: 4 multitouch vertical sliders (**CUT**, **RES**, **DEC**, **SND**) for the active track's instrument, wired directly into **Motion REC**.

## Controls

- **Gamepad (Xbox / Steam Deck labels by default)**:
  - **D-pad / Left Stick**: Navigate / edit values
  - **Right Stick / R3**: Control **XY PAD** (deflect to engage, **R3** to latch/clear) and **KNOBS** (**R3** at center switches XY PAD ↔ KNOBS, Left/Right picks `CUT`/`RES`/`DEC`/`SND`, Up/Down adjusts with Motion REC)
  - **A**: Confirm / insert note / hold + D-pad to edit
  - **B**: Back / cancel / hold **Select + B** for Undo
  - **X**: Context menu (`DICE` on `PROJ`, `PREVIEW` on `INST`, `Select + X` for `PRESET`)
  - **Y**: Encoder click / toggle edit mode
  - **L1 / R1**: Switch tabs (`GRID / SONG / TRACK / MIX / INST / PROJ / BANK / FILE`)
  - **L2 / R2**: Switch pages / views / tracks (`Select + L2/R2` switches tracks)
  - **View (Select)**: Shift / ×8–×10 coarse step
  - **Menu (Start)**: Play / Stop
  - Override face layout anytime with `DTRK_FACE_LAYOUT=xbox` or `DTRK_FACE_LAYOUT=nintendo`, or remap in `FILE → SYSTEM → Buttons…`.
- **Keyboard**: Arrows = D-pad, `X` = A, `Z` = B, `S` = X, `A` = Y, `Q/W` = L1/R1, `LShift/E` = L2/R2, `Tab` = Select, `Enter` = Start, **`F11` / `Alt+Enter`** = Fullscreen toggle, **`F10`** = Studio Deck panels toggle.

## Building from Source on Linux x64

Install a C++17 compiler, `make`, and SDL2 development headers:

- **Ubuntu / Debian**: `sudo apt install build-essential libsdl2-dev`
- **Arch / Manjaro**: `sudo pacman -S base-devel sdl2`
- **Fedora**: `sudo dnf install gcc-c++ make SDL2-devel`

Then build and test from the repository root:

```bash
make -C ports/common -j"$(nproc)" BUILD=../../target/linux-x64 all
target/linux-x64/d-trk --self-test
```

Run it with `target/linux-x64/d-trk --windowed` (or `--deck`).
