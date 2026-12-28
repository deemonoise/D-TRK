# D-TRK OS for TrimUI Brick

Standalone microSD Linux firmware that turns a **TrimUI Brick** (Allwinner A133P / `tg3040`) into a dedicated, instant-boot **D-TRK** hardware groovebox — without touching internal eMMC.

## Features

- **~5 second direct boot** straight into D-TRK (~17 MB read-only `squashfs` OS, zero EmulationStation / Wayland / PipeWire / SDL2 overhead).
- **100% microSD-only**: remove the SD card at any time to boot back into stock TrimUI OS / KNULLI.
- **Native `/dev/fb0` 1024×768 HD renderer**: 1:1 960×640 crisp anti-aliased tracker canvas with tall MIX faders, 30 FPS bottom musical strip (live oscilloscope, stereo L/R VU meter with peak hold & clip indicator, and 16-step sequencer bar with pass indicator — `FULL` / `SCOPE+VU` / `STEPS+VU`), and native Brick OS hardware settings right inside `FILE → SYSTEM`.
- **Direct ALSA `hw:0,0` audio**: 44.1 kHz / 16-bit / 256-frame period (5.8 ms) on `SCHED_FIFO` prio 80, clickless software Mute, automatic Speaker ↔ Headphones switching, `Vol+`/`Vol-` hardware control.
- **23 addressable RGB LEDs**: Beat Sync, Static Glow, or Off with 10 selectable colors (including live `THEME` matching), plus pulsing cyan in USB Drive mode.
- **Physical `Fn` side toggle switch** (`SW_TABLET_MODE`): configurable in `FILE → SYSTEM` (`Mute Audio`, `Perf Mode`, `LEDs Off`, `Dim Screen`, `Shift Lock`).
- **USB Drive Mode (`DTRKDATA`)**: safely unmounts the FAT32 user partition (auto-expanded to full microSD size on first boot) and exposes it over the bottom USB-C port to macOS / Windows / Linux.
- **USB Audio + USB MIDI Gadget (`D-TRK Audio`)**: custom single-ISO-endpoint `usb_f_uac2.ko` + `usb_f_midi.ko` built for Allwinner A133P `4.9.191`, exposing a class-compliant 2-channel 44.1 kHz USB Audio output + bidirectional USB MIDI port over the bottom USB-C port (while the top USB-C remains USB Host for external MIDI controllers).
- **Native BLE MIDI Central (zero BlueZ/D-Bus/PipeWire)**: direct Linux `AF_BLUETOOTH` (HCI + L2CAP ATT CID 4) over XR829 Bluetooth with lazy on-demand init — scan and connect wireless BLE-MIDI keyboards, pads, and synths right from `FILE → SYSTEM → MIDI devices...`, alongside USB MIDI (top Host + bottom Gadget).
- **Wi-Fi + SSH + GitHub OTA Updates**: Xradio XR829 Wi-Fi with built-in network scanner and password keyboard right inside `FILE → SYSTEM → Wi-Fi...` (or `/userdata/settings/wifi.conf`), Dropbear SSH (`root` / `dtrk`), and one-click HTTPS **GitHub OTA Updates** (`FILE → SYSTEM → OS update...`) with SHA-256 verification and atomic `/boot/boot/dtrkos.update` activation in initramfs.

## Hardware Controls

| Control | Action |
|---|---|
| `Menu` | Toggle **Live Pattern REC** (notes + motion) |
| `F1` | Open / close **Audio Recorder** (`MIC` / `LINE (USB)` / `RESAMPLE`) |
| `F2` | Open / close **PERF Pad** from any screen |
| `Vol+` / `Vol-` | Adjust hardware DAC volume (remembered separately for Speaker & Headphones) |
| Side `Fn` switch | Configurable action (`Mute`, `Perf` lock, `LEDs Off`, `Dim Screen`, `Shift Lock`) |
| `Power` (short) | Sleep / wake (`mem` standby) |
| `Power` (hold 1.5s) | Autosave project & clean shutdown |
| Bottom USB-C | Charging + **USB Drive** / **USB Audio + MIDI** (to PC/Mac) |
| Top USB-C | USB Host (external USB MIDI controllers) |

## Flashing

1. Download `d-trk-os-brick.img.xz` from [GitHub Releases](https://github.com/deemonoise/D-TRK/releases/latest) (or build `target/brick-os/d-trk-os-brick.img`) and flash it onto a microSD card using BalenaEtcher, Raspberry Pi Imager (both accept `.img.xz` directly), or `xz -dc d-trk-os-brick.img.xz | sudo dd of=/dev/sdX bs=4M status=progress`.
2. Insert into TrimUI Brick and power on. On first boot, the `DTRKDATA` FAT32 partition automatically expands to fill the entire card (progress shown on screen).

## Wi-Fi & OTA Updates

Open `FILE → SYSTEM → Wi-Fi...` on the Brick, choose **Scan networks...**, pick your Wi-Fi network and enter the password using the on-screen keyboard (or choose **Enter SSID...** for hidden networks). Credentials are saved to `/userdata/settings/wifi.conf` automatically.

Once connected, the IP address is displayed right in the `Wi-Fi...` row, SSH is available at `root@<ip>` (password `dtrk`), and you can check for and install new releases directly via `FILE → SYSTEM → OS update...`.

You can also pre-configure Wi-Fi offline via **USB Drive Mode** (`FILE → SYSTEM` → `USB Drive (PC)` → press `A`) by creating `settings/wifi.conf` on `DTRKDATA` (or renaming `settings/wifi.conf.example`):

```ini
ctrl_interface=/var/run/wpa_supplicant
network={
    ssid="YOUR_WIFI_NAME"
    psk="YOUR_WIFI_PASSWORD"
}
```

Eject `DTRKDATA`, press `B` on Brick to resume, then enable `Wi-Fi` in `FILE → SYSTEM`. Once connected, the IP address is displayed right in the `Wi-Fi` row and SSH is available at `root@<ip>` (password `dtrk`).

## Building from Source

Proprietary TrimUI Brick BSP blobs (`boot0.img`, `boot_package.fex`, `env.img`, donor `boot.img`, `trimui_inputd`, `setalpha`, `brightness`, `xradio_*.ko`, XR829 firmware) are **not** stored in git — place them in `target/brick-os/donor/` (extracted from a TrimUI Brick SD card or KNULLI image) and Linux `4.9.191` kernel sources in `target/brick-os/kernel-build/`.

```bash
# 1. Build native zero-SDL ARM64 binary
docker run --rm --platform linux/arm64 -v "$PWD:/work" -w /work/ports/brick-os d-trk-knulli:24.04 make -j8

# 2. Build USB Audio (single-ISO UAC2) & USB MIDI 4.9.191 kernel modules
docker run --rm --platform linux/arm64 -v "$PWD:/work" d-trk-knulli:24.04 bash /work/ports/brick-os/os/build-kernel-modules.sh

# 3. Build squashfs + boot.img + bootlogo.bmp + bootable SD image
docker build --platform linux/arm64 -t d-trk-brick-os:24.04 ports/brick-os/os
docker run --rm --platform linux/arm64 -v "$PWD:/work" d-trk-brick-os:24.04 bash /work/ports/brick-os/os/build-image.sh
```

Output: `target/brick-os/d-trk-os-brick.img` (full SD image) and `target/brick-os/dtrkos.sqsh` (OTA / single-file update).
