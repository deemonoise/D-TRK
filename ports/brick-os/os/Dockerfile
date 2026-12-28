FROM --platform=linux/arm64 ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    busybox-static \
    squashfs-tools \
    dosfstools \
    mtools \
    genimage \
    fdisk \
    gdisk \
    dropbear-bin \
    wpasupplicant \
    libasound2t64 \
    libasound2-data \
    alsa-utils \
    python3 \
    python3-pil \
    cpio \
    gzip \
    xz-utils \
    binutils \
    file \
    openssl \
    curl \
    fonts-dejavu-core \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
