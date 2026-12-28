#!/usr/bin/env bash
set -euo pipefail

# Compiles usb_f_uac2.ko, usb_f_uac1.ko, u_audio.ko, usb_f_midi.ko against
# linux-4.9.191-a133 matching the exact TrimUI Brick kernel config & vermagic.
WORK=/work
KBUILD=$WORK/target/brick-os/kernel-build
SRC=/tmp/ksrc
OUT=/tmp/kout
MODOUT=$KBUILD/modules

rm -rf "$SRC" "$OUT"
mkdir -p "$SRC" "$OUT" "$MODOUT"

echo "==> Extracting linux-4.9.191-a133..."
tar -C "$SRC" --strip-components=1 -xJf "$KBUILD/linux-4.9.191-a133.tar.xz"

# Apply GCC 10+ dtc yylloc compatibility patch if present
PATCH0001="$KBUILD/zero-tg5040-kernel-4.9.191-zero-ship10-src/plastron/buildroot/board/brick/linux/patches/0001-The-kernel-builds-with-GCC-10-dtc-s-lexer-declared-y.patch"
if [ -f "$PATCH0001" ]; then
    (cd "$SRC" && patch -p1 -s --batch < "$PATCH0001" || true)
fi

# Patch f_uac2.c for Allwinner A133P single-ISO endpoint (ep3-iso) + macOS CoreAudio UAC2 wTotalLength
python3 "$WORK/ports/brick-os/os/patch_f_uac2.py" "$SRC/drivers/usb/gadget/function/f_uac2.c"

cp "$KBUILD/donor.config" "$OUT/.config"

# Enable USB Audio (UAC1/UAC2) & USB MIDI configfs functions as loadable modules
# while preserving the exact donor kernel vermagic ("4.9.191 SMP preempt mod_unload aarch64").
cat >> "$OUT/.config" << 'EOF'
CONFIG_USB_U_AUDIO=m
CONFIG_USB_F_UAC1=m
CONFIG_USB_F_UAC2=m
CONFIG_USB_F_MIDI=m
EOF

# Remove any previous "# CONFIG_USB_F_... is not set" lines that might conflict
sed -i \
    -e '/^# CONFIG_USB_U_AUDIO is not set/d' \
    -e '/^# CONFIG_USB_F_UAC1 is not set/d' \
    -e '/^# CONFIG_USB_F_UAC2 is not set/d' \
    -e '/^# CONFIG_USB_F_MIDI is not set/d' \
    "$OUT/.config"

export ARCH=arm64
export LOCALVERSION=""
# Match CONFIG_ARM64_MODULE_CMODEL_LARGE=y + CONFIG_ARM64_ERRATUM_843419=y on Linux 4.9.191:
# -mpc-relative-literal-loads MUST come after -mcmodel=large so GCC emits 0 R_AARCH64_ADR_PREL_PG_HI21 (275)!
export KCFLAGS="-mcmodel=large -mpc-relative-literal-loads -mno-outline-atomics -fno-pic -fno-pie -fno-plt -Wno-error -Wno-attribute-alias -Wno-packed-not-aligned -Wno-array-bounds -Wno-stringop-overflow -Wno-address-of-packed-member -Wno-missing-attributes"

echo "==> Preparing kernel module build tree (4.9.191)..."
make -C "$SRC" O="$OUT" olddefconfig
make -C "$SRC" O="$OUT" -j"$(nproc)" modules_prepare

echo "==> Building USB Audio (UAC2/UAC1) and USB MIDI gadget modules..."
make -C "$SRC" O="$OUT" -j"$(nproc)" M=drivers/usb/gadget/function \
    CONFIG_USB_U_AUDIO=m \
    CONFIG_USB_F_UAC1=m \
    CONFIG_USB_F_UAC2=m \
    CONFIG_USB_F_MIDI=m \
    modules

rm -f "$MODOUT"/*.ko
for ko in u_audio.ko usb_f_uac1.ko usb_f_uac2.ko usb_f_midi.ko; do
    if [ -f "$OUT/drivers/usb/gadget/function/$ko" ]; then
        strip --strip-debug -o "$MODOUT/$ko" "$OUT/drivers/usb/gadget/function/$ko"
        echo "  Built $ko:"
        modinfo "$MODOUT/$ko" | grep -E '^(filename|vermagic|depends):'
    fi
done
ls -lh "$MODOUT"
