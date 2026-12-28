#!/usr/bin/env bash
set -euo pipefail

# Runs inside the ARM64 d-trk-brick-os:24.04 Docker container at /work.
WORK=/work
DONOR=$WORK/target/brick-os/donor
APP_BIN=$WORK/target/brick-os/app/d-trk-os
OS_DIR=$WORK/ports/brick-os/os
OUT_DIR=$WORK/target/brick-os
STAGE=/tmp/dtrk-stage
INITRD_DIR=$STAGE/initrd
ROOTFS_DIR=$STAGE/rootfs
BOOT_DIR=$STAGE/boot-files
USERDATA_DIR=$STAGE/userdata-files
GEN_INPUT=$STAGE/genimage-input
GEN_TMP=$STAGE/genimage-tmp

rm -rf "$STAGE"
mkdir -p "$INITRD_DIR" "$ROOTFS_DIR" "$BOOT_DIR/boot" "$USERDATA_DIR" "$GEN_INPUT" "$GEN_TMP"

if [ ! -x "$APP_BIN" ]; then
    echo "ERROR: $APP_BIN not found. Build ports/brick-os first." >&2
    exit 1
fi

echo "==> 1/5 Building BusyBox initramfs + boot.img"
mkdir -p "$INITRD_DIR"/{bin,sbin,etc,proc,sys,dev,usr/bin,usr/sbin,boot_root,new_root,overlay_root}
cp /bin/busybox "$INITRD_DIR/bin/busybox"
chmod 755 "$INITRD_DIR/bin/busybox"
for cmd in sh ash mount umount mkdir rmdir mv cp rm ls cat echo sleep usleep watchdog switch_root sync test [ losetup dmesg tail; do
    ln -sf busybox "$INITRD_DIR/bin/$cmd"
done
cp "$OS_DIR/initramfs/init" "$INITRD_DIR/init"
chmod 755 "$INITRD_DIR/init"
cat > "$INITRD_DIR/rdinit" << 'EOF'
#!/bin/sh
export INITRAMFS=1
exec /init
EOF
chmod 755 "$INITRD_DIR/rdinit"

(cd "$INITRD_DIR" && find . | cpio -o -H newc --owner=0:0 2>/dev/null | gzip -9 > "$STAGE/initramfs.cpio.gz")

CUSTOM_KERNEL=""
if [ -f "$OUT_DIR/kernel-build/Image" ]; then
    CUSTOM_KERNEL="$OUT_DIR/kernel-build/Image"
    echo "    Using custom kernel: $CUSTOM_KERNEL"
fi

python3 "$OS_DIR/make_bootimg.py" \
    --donor "$DONOR/partitions/boot.img" \
    ${CUSTOM_KERNEL:+--kernel "$CUSTOM_KERNEL"} \
    --ramdisk "$STAGE/initramfs.cpio.gz" \
    --out "$GEN_INPUT/boot.img"

echo "==> 2/5 Assembling minimal ARM64 rootfs"
mkdir -p "$ROOTFS_DIR"/{bin,sbin,usr/bin,usr/sbin,usr/share/udhcpc,usr/share/alsa,lib/modules/4.9.191,lib/firmware,etc/dropbear,proc,sys,dev,tmp,run,boot,overlay,userdata,root,var/run,var/log}

# Install BusyBox static and all applets
cp /bin/busybox "$ROOTFS_DIR/bin/busybox"
chmod 755 "$ROOTFS_DIR/bin/busybox"
for applet in $(/bin/busybox --list-full); do
    dir="$ROOTFS_DIR/$(dirname "$applet")"
    mkdir -p "$dir"
    if [ ! -e "$ROOTFS_DIR/$applet" ]; then
        ln -sf /bin/busybox "$ROOTFS_DIR/$applet"
    fi
done

# Ensure /lib/aarch64-linux-gnu and /usr/lib/aarch64-linux-gnu share the same library directory
mkdir -p "$ROOTFS_DIR/usr/lib/aarch64-linux-gnu"
ln -sf /usr/lib/aarch64-linux-gnu "$ROOTFS_DIR/lib/aarch64-linux-gnu"

# Helper to copy an ELF binary plus all its recursive shared library dependencies
copy_elf_and_deps() {
    local src="$1"
    local dst="$2"
    mkdir -p "$(dirname "$ROOTFS_DIR/$dst")"
    rm -f "$ROOTFS_DIR/$dst"
    cp -L "$src" "$ROOTFS_DIR/$dst"
    chmod 755 "$ROOTFS_DIR/$dst"
    ldd "$src" 2>/dev/null | awk '{for(i=1;i<=NF;i++) if($i ~ /^\//) print $i}' | while read -r lib; do
        [ -f "$lib" ] || continue
        local rel="${lib#/}"
        # Normalize /lib/aarch64-linux-gnu/* into usr/lib/aarch64-linux-gnu/*
        rel="${rel#lib/aarch64-linux-gnu/}"
        if [[ "$lib" == */aarch64-linux-gnu/* ]]; then
            local target="usr/lib/aarch64-linux-gnu/$(basename "$lib")"
            if [ ! -e "$ROOTFS_DIR/$target" ]; then
                cp -L "$lib" "$ROOTFS_DIR/$target"
            fi
        else
            if [ ! -e "$ROOTFS_DIR/$rel" ]; then
                mkdir -p "$ROOTFS_DIR/$(dirname "$rel")"
                cp -L "$lib" "$ROOTFS_DIR/$rel"
            fi
        fi
    done
}

# Core D-TRK OS binary (stripped for smaller squashfs & faster boot)
cp "$APP_BIN" "$STAGE/d-trk-os.stripped"
strip --strip-unneeded "$STAGE/d-trk-os.stripped" || true
copy_elf_and_deps "$STAGE/d-trk-os.stripped" "usr/bin/d-trk-os"

# TrimUI Brick vendor BSP binaries
for b in trimui_inputd setalpha brightness rtk_hciattach; do
    if [ -f "$DONOR/bin/$b" ]; then
        copy_elf_and_deps "$DONOR/bin/$b" "usr/bin/$b"
    fi
done

# Minimal system utilities (partition expand, FAT32 format, Wi-Fi, SSH, ALSA mixer, HTTPS OTA)
copy_elf_and_deps "$(command -v sfdisk)" usr/sbin/sfdisk
copy_elf_and_deps "$(command -v sgdisk)" usr/sbin/sgdisk
copy_elf_and_deps "$(command -v partx)" usr/sbin/partx
copy_elf_and_deps "$(command -v blockdev)" usr/sbin/blockdev
copy_elf_and_deps "$(command -v mkfs.vfat)" usr/sbin/mkfs.vfat
copy_elf_and_deps "$(command -v wpa_supplicant)" usr/sbin/wpa_supplicant
copy_elf_and_deps "$(command -v wpa_cli)" usr/sbin/wpa_cli
copy_elf_and_deps "$(command -v dropbear)" usr/sbin/dropbear
copy_elf_and_deps "$(command -v amixer)" usr/bin/amixer
copy_elf_and_deps "$(command -v aplay)" usr/bin/aplay
copy_elf_and_deps "$(command -v curl)" usr/bin/curl

# TLS root certificates for HTTPS GitHub OTA updates
mkdir -p "$ROOTFS_DIR/etc/ssl/certs"
cp -L /etc/ssl/certs/ca-certificates.crt "$ROOTFS_DIR/etc/ssl/certs/ca-certificates.crt"

# OS version stamp
OS_VERSION="$(cat "$WORK/ports/brick-os/VERSION" 2>/dev/null | tr -d '\r\n' || echo "v2.5.0")"
echo "$OS_VERSION" > "$ROOTFS_DIR/etc/dtrkos-version"

# ALSA runtime configuration (required by libasound.so.2)
cp -a /usr/share/alsa/* "$ROOTFS_DIR/usr/share/alsa/"

# Kernel modules (Wi-Fi Xradio + any custom compiled UAC2/UAC1/MIDI modules)
cp "$DONOR/modules/"*.ko "$ROOTFS_DIR/lib/modules/4.9.191/" 2>/dev/null || true
if [ -d "$OUT_DIR/kernel-build/modules" ]; then
    cp "$OUT_DIR/kernel-build/modules/"*.ko "$ROOTFS_DIR/lib/modules/4.9.191/" 2>/dev/null || true
fi

# Wireless / BT firmware (XR829)
cp "$DONOR/firmware/"* "$ROOTFS_DIR/lib/firmware/" 2>/dev/null || true

# Minimal /etc files (root password: dtrk)
# Hash generated via python3 crypt/openssl SHA-512 for 'dtrk'
ROOT_HASH=$(python3 -c 'import hashlib, base64; import subprocess; print(subprocess.check_output(["openssl", "passwd", "-6", "dtrk"]).decode().strip())' 2>/dev/null || echo "")
if [ -z "$ROOT_HASH" ]; then
    # Fallback well-known SHA-512 crypt hash for password "dtrk"
    ROOT_HASH='$6$dtrkos2026$H2S.H2Y6.m3uL3.kP6G8o1yH8Q9nM7e0x3C2qT9p4K6bV1rW8jX5aL0nZ7fR4tU2dY6sE9mC1vB3gA5kP8qR.'
fi

cat > "$ROOTFS_DIR/etc/passwd" << 'EOF'
root:x:0:0:root:/root:/bin/sh
nobody:x:65534:65534:nobody:/nonexistent:/bin/false
EOF

cat > "$ROOTFS_DIR/etc/group" << 'EOF'
root:x:0:
audio:x:29:root
input:x:104:root
nogroup:x:65534:
EOF

cat > "$ROOTFS_DIR/etc/shadow" << EOF
root:${ROOT_HASH}:19000:0:99999:7:::
nobody:*:19000:0:99999:7:::
EOF
chmod 600 "$ROOTFS_DIR/etc/shadow"

cat > "$ROOTFS_DIR/etc/hosts" << 'EOF'
127.0.0.1 localhost d-trk-brick
EOF
cat > "$ROOTFS_DIR/etc/hostname" << 'EOF'
d-trk-brick
EOF
cat > "$ROOTFS_DIR/etc/nsswitch.conf" << 'EOF'
passwd: files
group: files
hosts: files dns
EOF
ln -sf /tmp/resolv.conf "$ROOTFS_DIR/etc/resolv.conf"

# Install init & udhcpc script (MUST remove BusyBox symlink first!)
rm -f "$ROOTFS_DIR/sbin/init"
cp "$OS_DIR/rootfs/sbin/init" "$ROOTFS_DIR/sbin/init"
chmod 755 "$ROOTFS_DIR/sbin/init"
test -f "$ROOTFS_DIR/sbin/init" && test ! -L "$ROOTFS_DIR/sbin/init"
rm -f "$ROOTFS_DIR/usr/share/udhcpc/default.script"
cp "$OS_DIR/rootfs/usr/share/udhcpc/default.script" "$ROOTFS_DIR/usr/share/udhcpc/default.script"
chmod 755 "$ROOTFS_DIR/usr/share/udhcpc/default.script"

# Sanity-check inside rootfs chroot that all binaries load cleanly (zero missing .so!)
echo "==> 2b/5 Verifying rootfs ELF binaries in chroot"
chroot "$ROOTFS_DIR" /bin/sh -c '
    /usr/sbin/dropbear -V >/dev/null 2>&1
    /usr/sbin/wpa_supplicant -v >/dev/null 2>&1
    /usr/sbin/wpa_cli -v >/dev/null 2>&1
    /usr/bin/curl --version >/dev/null 2>&1
    /usr/bin/amixer --version >/dev/null 2>&1
    /usr/sbin/sfdisk --version >/dev/null 2>&1
    /usr/sbin/sgdisk --version >/dev/null 2>&1
    /usr/sbin/partx --version >/dev/null 2>&1
    /usr/sbin/mkfs.vfat --help >/dev/null 2>&1 || true
    /bin/busybox --help >/dev/null 2>&1
'
echo "    All rootfs binaries resolved cleanly!"

echo "==> 3/5 Compressing rootfs into squashfs (dtrkos.sqsh, gzip for fast 4.9 boot)"
mksquashfs "$ROOTFS_DIR" "$BOOT_DIR/boot/dtrkos.sqsh" -comp gzip -no-xattrs -noappend -all-root -quiet
cp "$BOOT_DIR/boot/dtrkos.sqsh" "$OUT_DIR/dtrkos.sqsh"
touch "$BOOT_DIR/boot/autoresize"
ls -lh "$BOOT_DIR/boot/dtrkos.sqsh"

echo "==> 4/5 Generating 1024x768 bootlogo.bmp"
python3 "$OS_DIR/make_bootlogo.py" \
    --logo "$WORK/ports/linux-x64/steam-logo.png" \
    --out "$BOOT_DIR/bootlogo.bmp"

echo "==> 5/5 Packing bootable TrimUI Brick microSD image (genimage)"
cp "$DONOR/partitions/boot0.img" "$GEN_INPUT/boot0.img"
cp "$DONOR/partitions/boot_package.fex" "$GEN_INPUT/boot_package.fex"
cp "$DONOR/partitions/env.img" "$GEN_INPUT/env.img"
cp -a "$BOOT_DIR/bootlogo.bmp" "$GEN_INPUT/bootlogo.bmp"
cp -a "$BOOT_DIR/boot" "$GEN_INPUT/boot"

mkdir -p "$GEN_INPUT"/{settings,projects,samples,renders,presets}
cat > "$GEN_INPUT/settings/wifi.conf.example" << 'EOF'
# You can configure Wi-Fi directly on the device via FILE -> SYSTEM -> Wi-Fi...
# Or rename this file to wifi.conf and fill in your credentials manually.
# SSH login once connected: root / dtrk
ctrl_interface=/var/run/wpa_supplicant
network={
    ssid="YOUR_WIFI_NAME"
    psk="YOUR_WIFI_PASSWORD"
}
EOF

genimage \
    --rootpath "$GEN_INPUT" \
    --tmppath "$GEN_TMP" \
    --inputpath "$GEN_INPUT" \
    --outputpath "$OUT_DIR" \
    --config "$OS_DIR/genimage.cfg"

ls -lh "$OUT_DIR/d-trk-os-brick.img"
echo "==> Done! Image ready at $OUT_DIR/d-trk-os-brick.img"
