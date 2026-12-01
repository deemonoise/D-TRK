# D-TRK for Anbernic RG351V on ArkOS

[Русская версия](README_ru.md)

## Install and start

1. Extract `d-trk-rg351v.zip` into the active `ports/` folder on your games card. On ArkOS this is `/roms/ports/` or, if you use the second card for games, `/roms2/ports/`.
2. Keep `D-TRK.sh` beside the `d-trk-rg351v/` directory. Restart EmulationStation from its menu to rescan the Ports list, then open **Ports → D-TRK**.
3. The first launch opens a demo. Press **Start** to play it. To return to ArkOS, open **FILE → Quit tracker**.

The port uses SDL2, KMSDRM video and ALSA playback. On the 640×480 display, the tracker retains its 3∶2 layout and renders its text at the screen resolution.

## Controls

| Buttons | Action |
| --- | --- |
| L1 / R1 | Switch screens |
| L2 / R2 | Switch tabs or GRID views. In MIX track controls, select a track |
| D-pad | Move the cursor. When editing a number, left/right changes it by 1 and up/down by 10 where the parameter supports it |
| A / B | Confirm / back |
| X / Y | Context menu / encoder click |
| Select | Shift. In GRID, Select + A clears and Select + B undoes |
| Start | Start or stop playback |

### Custom button mapping (R36S and clones)

If some buttons do not match your device, open **FILE → SYSTEM → Buttons… → Map buttons…** to bind each control directly inside D-TRK.

If the D-pad or navigation buttons do not work at all, configure them manually in `saves/d-trk-rg351v/settings/controls.cfg` on the games card:

1. Create `saves/d-trk-rg351v/settings/controls.cfg` with a single line `log = 1`.
2. Launch D-TRK, press each button once in order, then exit or power off.
3. Open `saves/d-trk-rg351v/launcher.log` and copy the reported `Input raw:` codes (`b<n>`, `h<hat>.<mask>`, `a<n>+`/`a<n>-`) into `settings/controls.cfg`.

See the [handheld port guide](../common/README.md#remapping-buttons-controlscfg) for the full `controls.cfg` format and example. Delete `settings/controls.cfg` (or choose **Buttons… → Reset to defaults**) to restore the default RG351V mapping.

Projects, samples, presets and the launch log live in `saves/d-trk-rg351v/` on the same card, outside the app folder. Use **FILE → SYSTEM → Network file transfer…** to see the address and data path. For SSH, turn on **Options → Enable Remote Services** in ArkOS.

Use the USB OTG port for USB MIDI. The stock RG351V ArkOS image lacks the Bluetooth and PipeWire services that D-TRK uses for BLE MIDI on KNULLI.

## Build

Build the common SDL target with a Linux ARM64 toolchain whose libc is compatible with your ArkOS install. Package that executable with `ports/rg351v/package.sh /path/to/d-trk`. The archive is written to `target/rg351v/d-trk-rg351v.zip`.
