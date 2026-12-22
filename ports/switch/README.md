# D-TRK for Nintendo Switch

Native homebrew (`.nro`) port of **D-TRK** for hacked Nintendo Switch consoles (Atmosphère / Horizon OS), built with `devkitA64`, `libnx`, and `switch-sdl2`, featuring the **1280×720 (16:9) Studio Deck** multitouch control surface and native 48 kHz `audout` audio on a dedicated CPU core.

## Installation

1. Copy `d-trk.nro` to your microSD card:
   ```text
   sdmc:/switch/d-trk/d-trk.nro
   ```
2. Launch **D-TRK** from the **Homebrew Menu** (Title Override mode — hold **R** while starting any game — is recommended for full memory access, though Applet Mode also works).
3. Your projects, samples, presets, renders, and settings are stored in:
   ```text
   sdmc:/switch/d-trk/userdata/
   ```
   Transfer WAV samples or projects via **DBI (MTP Responder)**, **Hekate USB**, or **FTPD**.

### Optional: Add D-TRK to the HOME Menu (NSP Forwarder)

- **On-console (Sphaira)**: Select **D-TRK** in Sphaira → press **X** (Options) → **Install Forwarder**.
- **Web / PC**: Generate a forwarder `.nsp` pointing to `/switch/d-trk/d-trk.nro` (for example with [nsp-forwarder.n8.io](https://nsp-forwarder.n8.io/) using your console's `prod.keys`), then install the `.nsp` via **DBI**. Future updates only require replacing `sdmc:/switch/d-trk/d-trk.nro`.

## Studio Deck Layout (`1280×720` / `1920×1080` Docked)

- **Tracker (`900×600`, exact 3:2)**: Smooth 960×640 HD rendering with full direct touchscreen support (tap steps, drag faders, draw wavetables, move sample markers).
- **Bottom Panel (`900×120`) — 8 Multitouch Pads**:
  - **PERF**: 8 punch-in effects with multitouch, **LATCH**, and **CLEAR**.
  - **MUTE**: Live track **Mute** / **Solo** (`1–8` / `9–16`) from any screen.
  - **PADS**: Playable scale pads (**OCT −/+**) or **KIT** drum pads (`1–8` / `9–16`), with live **REC**.
- **Right Panel (`380×720`) — Performance Deck**:
  - **PLAY / STOP**, **REC**, **FILL** (hold), **UNDO**, **LATCH**, and **FULL** (`1080×720` fullscreen; tap the right-edge **DECK** strip to return).
  - **Scene Crossfader (`A1 ◄═══●═══► B2`)** + scene selectors.
  - **XY PAD / KNOBS**: Dual-axis PERF XY pad and 4 multitouch sliders (**CUT**, **RES**, **DEC**, **SND**) with live FX automation readout and real-time **Motion REC**.

## Controls (Joy-Con / Pro Controller)

- **D-pad / Left Stick**: Navigate / edit values
- **Right Stick / R3**: Control **XY PAD** (deflect to engage, **R3** to lock/unlock) and **KNOBS** (**R3** at center switches XY PAD ↔ KNOBS, Left/Right picks `CUT`/`RES`/`DEC`/`SND`, Up/Down adjusts)
- **A**: Confirm / insert note / hold + D-pad to edit
- **B**: Back / cancel / **− + B** for Undo
- **X**: Context menu (`DICE` on `PROJ`, `PREVIEW` on `INST`, **− + X** for `PRESET`)
- **Y**: Encoder click / toggle edit mode
- **L / R**: Switch tabs (`GRID / SONG / TRACK / MIX / INST / PROJ / BANK / FILE`)
- **ZL / ZR**: Switch pages / views / tracks (**− + ZL/ZR** switches tracks)
- **− (Minus)**: Shift / ×8–×10 coarse step
- **+ (Plus)**: Play / Stop
- **HOME**: Exit cleanly back to Horizon OS

## Building from Source

Using the official `devkitpro/devkita64` Docker image (with `libnx` and `switch-sdl2` preinstalled):

```bash
docker run --rm --platform linux/amd64 -v "$PWD:/work" -w /work \
  devkitpro/devkita64 make -C ports/switch -j"$(nproc)"
```

The output `.nro` is created at `target/switch/d-trk.nro`. To test over Wi-Fi with Homebrew Menu NetLoader (press **Y** in hbmenu):

```bash
docker run --rm --platform linux/amd64 -v "$PWD:/work" \
  devkitpro/devkita64 /opt/devkitpro/tools/bin/nxlink -a <SWITCH_IP> /work/target/switch/d-trk.nro
```
