# D-TRK handheld port guide

[Русская версия](README_ru.md)

## Pattern editing

| Buttons | Action |
|---|---|
| **↑ / ↓** | Move to the previous or next step, or select a row in a list. |
| **← / →** | Select a track in GRID Overview or a NOTE, VEL or FX field in Detail. |
| **A** | On an empty NOTE cell of a melodic track, enter the last note used on that track and advance by the Edit step setting. In a menu, confirm the selection. |
| **A + D-pad** | On a note, ←/→ change pitch by a scale degree and ↑/↓ by an octave. For numeric parameters, ←/→ change the value by 1 and ↑/↓ by 10. In option lists, each step selects the adjacent value. Releasing A leaves the cursor in place. |
| **B / X** | B goes back. X opens the context menu. In GRID, it includes Undo and **Edit step… → Note OFF / Clear all**. |
| **L1 / R1** | Switch to the previous or next screen. From GRID, press **L1** to open FILE. |
| **L2 / R2** | Switch to the previous or next tab within a screen. In GRID, cycle through Overview, Detail, Piano roll and Automation. In the MIX **TRACKS** mode, select a track. |
| **Y** | Click the encoder. **Select + Y** clicks with Shift held. In GRID, a plain click toggles edit mode where available. |
| **Select** | Shift. Hold **Select + L2 / R2** to select a track in GRID, TRACK or INST. |
| **Select + A / B** | **A** clears a step or selection in GRID, or the current parameter point in Automation. **B** undoes an edit in GRID or SONG. |
| **Start** | Start or stop playback. |
| **L2 + Start** | Trigger Fill during playback. KNULLI uses **Select + Start** for screenshots. |
| **Vol− / Vol+** | Turn the volume down or up. |

**Touch pointer.** Open **FILE → SYSTEM → Touch pointer**. Use the D-pad to move the pointer, **L2** for finer movement and **A** to tap. Hold **A** and move the pointer to drag. Press **R2** to return to the usual controls.

**MIX, Scenes and PERF.** MIX opens in **MAIN** mode. **↑/↓** adjust the project master volume and **←/→** move the crossfader. In **X → Track controls**, the same buttons adjust the selected track's volume and pan. Use **L2/R2** to select a track, **A** to toggle solo and **B** to toggle mute. Choose **X → Main controls** to return to the master controls. In either mode, holding a direction repeats the adjustment and holding **Select** increases the step to eight. In **X → Scenes…**, use **←/→** to focus tracks 1–16 or the **MASTER** column, **↑/↓** (**Select** ×8) to edit the scene lock, **L2/R2** to cycle the parameter, **Select + L2/R2** to switch the edited scene (1–8), **Y** (or **Select + A**) to clear a lock, **X** for Capture / Clear / Copy / Edit scene, and **B** to return to MIX. In **X → PERF pad…**, hold **A / B / X / Y** while playing to punch in effects 1–4 (**L2** switches between banks 1–4 and 5–8), press **Select + A/B/X/Y** to latch/unlatch an effect, use **↑/↓** for effect depth and **←/→** for the scene crossfader, **Select + R2** to clear all effects, **Select + L2** to exit, or **R2** to switch to the **PERF XY pad** (where **D-pad** moves the cursor, **L2** gives fine steps, **A** holds the pad, **Y** latches it, **R2** returns to pads, and **B** exits).

**Names.** In the Name row in TRACK and INST, **←/→** move the caret and **↑/↓** select the adjacent character. On the on-screen keyboard, press **↑** from the top row to move to the text field. Press **A** to return to the key grid. Typing inserts a character at the caret. **DEL** deletes the character to its left.

**BANK, Piano roll, Automation and the on-screen QWERTY keyboard.** Use the D-pad to move between cells horizontally or vertically. In **Piano roll**, **←/→** move by step, **↑/↓** move by semitone (or KIT lane), and **Select + ↑/↓** jump an octave on melodic tracks. In **Automation**, **←/→** move by step and **↑/↓** switch the parameter (**A + ↑/↓** adjust the value). In the **Wavetable Draw** editor, **←/→** move across the waveform or morph strip and **↑/↓** edit the point height in draw mode. In the **Sample Editor**, **←/→** on the **Marker** row switch between markers (**S** / **E** / **L** / **#1**…), **A** (or **A + ←/→**) slides the selected marker smoothly, and **A + ↑/↓** (or **Select + A + ←/→**) jump between transients. In **INST**, press **X** to preview or **Select + X** to open the preset menu. In the preset browser, press **←/→** (or **↑** from the top row) to focus the header buttons (**SAVE** / **+DIR** / **CANCEL** or **APPLY** / **DELETE** / **CANCEL**), **A** or **Y** to activate, and **↓** or **B** to return to the list. For note and movement recording settings, open **GRID → X → Recording setup**.

## Remapping buttons (`controls.cfg`)

If your handheld uses a different button layout (for example, an R36S clone or an unlisted controller), you can remap all 14 buttons either inside D-TRK or by editing a text file on the SD card.

### Option 1: In-app button wizard

1. Open **FILE → SYSTEM → Buttons… → Map buttons…**.
2. Press each requested control in order (**UP**, **DOWN**, **LEFT**, **RIGHT**, **A**, **B**, **X**, **Y**, **L1**, **R1**, **L2**, **R2**, **SELECT**, **START**). D-TRK detects raw SDL2 buttons, D-pad hats and analog axes/triggers automatically.
3. Wait 6 seconds (or press **Tab** / **Space** on a keyboard) to skip a button your device does not have. Press **Esc** to cancel without saving.
4. Once finished, D-TRK saves the layout to `settings/controls.cfg` inside the port's data directory and applies it immediately.

To go back to the built-in layout, open **FILE → SYSTEM → Buttons… → Reset to defaults** or delete `settings/controls.cfg`.

### Option 2: Manual `controls.cfg` (when buttons do not work yet)

If the D-pad or buttons do not work well enough to reach **FILE → SYSTEM → Buttons…**, create or edit `settings/controls.cfg` in the port's data folder on the SD card:

- **RG351V / R36S (ArkOS):** `saves/d-trk-rg351v/settings/controls.cfg`
- **TrimUI Brick (KNULLI):** `/userdata/saves/d-trk/settings/controls.cfg`
- **RG35XXSP (KNULLI):** `/userdata/saves/d-trk-rg35xxsp/settings/controls.cfg`

#### Finding your device's button codes

1. Create `settings/controls.cfg` containing a single line:
   ```ini
   log = 1
   ```
2. Launch D-TRK on the handheld and press each button once in a known order (for example: Up, Down, Left, Right, A, B, X, Y, L1, R1, L2, R2, Select, Start).
3. Exit D-TRK (or power off the device) and open `launcher.log` in the same data folder.
4. Look for the `Input:` and `Input raw:` lines — each line gives the exact code to copy into `controls.cfg`:
   ```text
   INFO: Input: opened "My Handheld" guid=... buttons=16 hats=1 axes=4 mode=raw
   INFO: Input raw: h0.1
   INFO: Input raw: h0.4
   INFO: Input raw: b0
   INFO: Input raw: a2+
   ```

#### File format

Each line has the form `action = code`. Comments start with `#` or `;`.

| Code | Meaning | Example |
|---|---|---|
| `b<n>` | Raw joystick button number `n` | `b0`, `b12` |
| `h<hat>.<mask>` | D-pad hat direction (`1`=up, `2`=right, `4`=down, `8`=left) | `h0.1`, `h0.4`, `h0.8`, `h0.2` |
| `a<n>+` / `a<n>-` | Analog axis or trigger positive / negative side | `a1-`, `a1+`, `a2+` |
| `none` | Unbound | `none` |

Example `settings/controls.cfg`:

```ini
# D-TRK handheld button mapping
# Remove or set log = 0 once everything works.
up = h0.1
down = h0.4
left = h0.8
right = h0.2
a = b0
b = b1
x = b2
y = b3
l1 = b4
r1 = b5
l2 = b10
r2 = b11
select = b7
start = b6
```

Save the file and launch D-TRK. As long as at least one valid binding is present in `settings/controls.cfg`, D-TRK uses your custom layout instead of the built-in mapping. Delete `settings/controls.cfg` to restore the defaults.

## Bluetooth MIDI

Enable Bluetooth in KNULLI. Put the controller in BLE MIDI discovery mode, then open **FILE → SYSTEM → MIDI devices… → Add device…** in D-TRK. Select the controller by name and choose **IN** for a controller or **OUT** for a sound module. The Avatar EMP-16 appears as **MIDI PAD-01** when its **WIRELESS** indicator blinks.

D-TRK connects after you select the device and retries a lost connection while the device is enabled in the list. KNULLI's standard Bluetooth, PipeWire and ALSA services carry the data. USB MIDI devices still appear in the same list.

## Saving and transferring files

On **FILE**, use **Save As…** to save the project under a new name, **Save** to update the current project and **Load…** to open a saved project.

**Return to KNULLI.** Open **FILE**, select **Quit tracker** with the D-pad and press **A**. The tracker exits immediately if the project is saved. If you have unsaved edits, choose **Keep editing** to return to the project or **Quit without saving** to discard the edits and exit. To save before exiting, choose **Keep editing**, then **Save**.

## Shared SDL build

You need a C++17 compiler, Make and SDL2 with `sdl2-config` on your PATH. Run these commands from the repository root.

```sh
make -C ports/common -j4 all check-navigation check-engine check-render check-battery check-peripherals check-buttons
target/ports/native/d-trk --self-test
target/ports/native/d-trk --windowed
python3 -m unittest discover -s ports/common/tests
```

Both ports use this binary. Each launcher selects the audio and display settings, and the app selects the layout by controller name. The `BUILD` parameter sets the build directory relative to the directory passed to Make. To package an existing shared ARM64 binary, pass its path to either port's `package.sh` script.
