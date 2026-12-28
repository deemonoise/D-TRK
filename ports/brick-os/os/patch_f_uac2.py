#!/usr/bin/env python3
"""Patch Linux 4.9.191 f_uac2.c for Allwinner A133P single-ISO UDC (ep3-iso) + macOS CoreAudio.

Fixes:
1. When c_chmask == 0 (playback-only: device -> host stereo audio), allocate ONLY in_ep (1 ISO EP
   instead of 2), emit a 2-interface IAD (AC + AS_IN), and omit the OUT streaming interface so it
   fits Allwinner sunxi_udc's single hardware isochronous endpoint (ep3-iso) alongside f_midi.
2. Include sizeof(ac_hdr_desc) in ac_hdr_desc.wTotalLength per UAC2 spec (required by macOS CoreAudio).
3. Return -ENODEV (not positive ret) if usb_ep_autoconfig fails, and guard out_ep in afunc_disable/unbind.
"""
import sys

path = sys.argv[1]
with open(path, "r") as f:
    src = f.read()

# 1. Add playback-only (IN-only to host, single ISO EP) descriptor tables right after hs_audio_desc.
marker1 = """\t(struct usb_descriptor_header *)&hs_epin_desc,
\t(struct usb_descriptor_header *)&as_iso_in_desc,
\tNULL,
};"""

replacement1 = marker1 + """

static struct usb_descriptor_header *fs_audio_in_only_desc[] = {
\t(struct usb_descriptor_header *)&iad_desc,
\t(struct usb_descriptor_header *)&std_ac_if_desc,
\t(struct usb_descriptor_header *)&ac_hdr_desc,
\t(struct usb_descriptor_header *)&in_clk_src_desc,
\t(struct usb_descriptor_header *)&io_in_it_desc,
\t(struct usb_descriptor_header *)&usb_in_ot_desc,
\t(struct usb_descriptor_header *)&std_as_in_if0_desc,
\t(struct usb_descriptor_header *)&std_as_in_if1_desc,
\t(struct usb_descriptor_header *)&as_in_hdr_desc,
\t(struct usb_descriptor_header *)&as_in_fmt1_desc,
\t(struct usb_descriptor_header *)&fs_epin_desc,
\t(struct usb_descriptor_header *)&as_iso_in_desc,
\tNULL,
};

static struct usb_descriptor_header *hs_audio_in_only_desc[] = {
\t(struct usb_descriptor_header *)&iad_desc,
\t(struct usb_descriptor_header *)&std_ac_if_desc,
\t(struct usb_descriptor_header *)&ac_hdr_desc,
\t(struct usb_descriptor_header *)&in_clk_src_desc,
\t(struct usb_descriptor_header *)&io_in_it_desc,
\t(struct usb_descriptor_header *)&usb_in_ot_desc,
\t(struct usb_descriptor_header *)&std_as_in_if0_desc,
\t(struct usb_descriptor_header *)&std_as_in_if1_desc,
\t(struct usb_descriptor_header *)&as_in_hdr_desc,
\t(struct usb_descriptor_header *)&as_in_fmt1_desc,
\t(struct usb_descriptor_header *)&hs_epin_desc,
\t(struct usb_descriptor_header *)&as_iso_in_desc,
\tNULL,
};"""

assert marker1 in src, "marker1 not found"
src = src.replace(marker1, replacement1, 1)

# 2. Patch afunc_bind to support c_chmask == 0 with a single ISO endpoint + spec-compliant wTotalLength.
old_bind = """\tret = usb_interface_id(cfg, fn);
\tif (ret < 0) {
\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\treturn ret;
\t}
\tstd_as_out_if0_desc.bInterfaceNumber = ret;
\tstd_as_out_if1_desc.bInterfaceNumber = ret;
\tagdev->as_out_intf = ret;
\tagdev->as_out_alt = 0;

\tret = usb_interface_id(cfg, fn);
\tif (ret < 0) {
\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\treturn ret;
\t}
\tstd_as_in_if0_desc.bInterfaceNumber = ret;
\tstd_as_in_if1_desc.bInterfaceNumber = ret;
\tagdev->as_in_intf = ret;
\tagdev->as_in_alt = 0;

\tagdev->out_ep = usb_ep_autoconfig(gadget, &fs_epout_desc);
\tif (!agdev->out_ep) {
\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\treturn ret;
\t}

\tagdev->in_ep = usb_ep_autoconfig(gadget, &fs_epin_desc);
\tif (!agdev->in_ep) {
\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\treturn ret;
\t}

\tuac2->p_prm.uac2 = uac2;
\tuac2->c_prm.uac2 = uac2;

\t/* Calculate wMaxPacketSize according to audio bandwidth */
\tset_ep_max_packet_size(uac2_opts, &fs_epin_desc, 1000, true);
\tset_ep_max_packet_size(uac2_opts, &fs_epout_desc, 1000, false);
\tset_ep_max_packet_size(uac2_opts, &hs_epin_desc, 8000, true);
\tset_ep_max_packet_size(uac2_opts, &hs_epout_desc, 8000, false);

\ths_epout_desc.bEndpointAddress = fs_epout_desc.bEndpointAddress;
\ths_epin_desc.bEndpointAddress = fs_epin_desc.bEndpointAddress;

\tret = usb_assign_descriptors(fn, fs_audio_desc, hs_audio_desc, NULL,
\t\t\t\t     NULL);
\tif (ret)
\t\treturn ret;

\tprm = &agdev->uac2.c_prm;
\tprm->max_psize = hs_epout_desc.wMaxPacketSize;
\tprm->rbuf = kzalloc(prm->max_psize * USB_XFERS, GFP_KERNEL);
\tif (!prm->rbuf) {
\t\tprm->max_psize = 0;
\t\tgoto err_free_descs;
\t}"""

new_bind = """\tif (uac2_opts->c_chmask) {
\t\tiad_desc.bInterfaceCount = 3;
\t\tac_hdr_desc.wTotalLength = cpu_to_le16(sizeof ac_hdr_desc
\t\t\t+ sizeof in_clk_src_desc + sizeof out_clk_src_desc
\t\t\t+ sizeof usb_out_it_desc + sizeof io_in_it_desc
\t\t\t+ sizeof usb_in_ot_desc + sizeof io_out_ot_desc);
\t\tret = usb_interface_id(cfg, fn);
\t\tif (ret < 0) {
\t\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\t\treturn ret;
\t\t}
\t\tstd_as_out_if0_desc.bInterfaceNumber = ret;
\t\tstd_as_out_if1_desc.bInterfaceNumber = ret;
\t\tagdev->as_out_intf = ret;
\t\tagdev->as_out_alt = 0;
\t} else {
\t\tiad_desc.bInterfaceCount = 2;
\t\tac_hdr_desc.wTotalLength = cpu_to_le16(sizeof ac_hdr_desc
\t\t\t+ sizeof in_clk_src_desc + sizeof io_in_it_desc
\t\t\t+ sizeof usb_in_ot_desc);
\t\tagdev->as_out_intf = 0xFF;
\t\tagdev->as_out_alt = 0;
\t}

\tret = usb_interface_id(cfg, fn);
\tif (ret < 0) {
\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\treturn ret;
\t}
\tstd_as_in_if0_desc.bInterfaceNumber = ret;
\tstd_as_in_if1_desc.bInterfaceNumber = ret;
\tagdev->as_in_intf = ret;
\tagdev->as_in_alt = 0;

\tif (uac2_opts->c_chmask) {
\t\tagdev->out_ep = usb_ep_autoconfig(gadget, &fs_epout_desc);
\t\tif (!agdev->out_ep) {
\t\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\t\treturn -ENODEV;
\t\t}
\t} else {
\t\tagdev->out_ep = NULL;
\t}

\tagdev->in_ep = usb_ep_autoconfig(gadget, &fs_epin_desc);
\tif (!agdev->in_ep) {
\t\tdev_err(dev, "%s:%d Error!\\n", __func__, __LINE__);
\t\treturn -ENODEV;
\t}

\tuac2->p_prm.uac2 = uac2;
\tuac2->c_prm.uac2 = uac2;

\t/* Calculate wMaxPacketSize according to audio bandwidth */
\tset_ep_max_packet_size(uac2_opts, &fs_epin_desc, 1000, true);
\tset_ep_max_packet_size(uac2_opts, &hs_epin_desc, 8000, true);
\ths_epin_desc.bEndpointAddress = fs_epin_desc.bEndpointAddress;
\tif (uac2_opts->c_chmask) {
\t\tset_ep_max_packet_size(uac2_opts, &fs_epout_desc, 1000, false);
\t\tset_ep_max_packet_size(uac2_opts, &hs_epout_desc, 8000, false);
\t\ths_epout_desc.bEndpointAddress = fs_epout_desc.bEndpointAddress;
\t}

\tret = usb_assign_descriptors(fn,
\t\t\t\t     uac2_opts->c_chmask ? fs_audio_desc : fs_audio_in_only_desc,
\t\t\t\t     uac2_opts->c_chmask ? hs_audio_desc : hs_audio_in_only_desc,
\t\t\t\t     NULL, NULL);
\tif (ret)
\t\treturn ret;

\tif (uac2_opts->c_chmask) {
\t\tprm = &agdev->uac2.c_prm;
\t\tprm->max_psize = le16_to_cpu(hs_epout_desc.wMaxPacketSize);
\t\tprm->rbuf = kzalloc(prm->max_psize * USB_XFERS, GFP_KERNEL);
\t\tif (!prm->rbuf) {
\t\t\tprm->max_psize = 0;
\t\t\tgoto err_free_descs;
\t\t}
\t}"""

assert old_bind in src, "old_bind not found"
src = src.replace(old_bind, new_bind, 1)

# 3. Guard out_ep in afunc_disable and platform_device in alsa_uac2_exit.
old_dis = """\tfree_ep(&uac2->p_prm, agdev->in_ep);
\tagdev->as_in_alt = 0;

\tfree_ep(&uac2->c_prm, agdev->out_ep);
\tagdev->as_out_alt = 0;"""

new_dis = """\tif (agdev->in_ep)
\t\tfree_ep(&uac2->p_prm, agdev->in_ep);
\tagdev->as_in_alt = 0;

\tif (agdev->out_ep)
\t\tfree_ep(&uac2->c_prm, agdev->out_ep);
\tagdev->as_out_alt = 0;"""

assert old_dis in src, "old_dis not found"
src = src.replace(old_dis, new_dis, 1)

# Also make sure p_prm->max_psize uses le16_to_cpu (already little endian on arm64, safe either way)
# and guard alsa_uac2_exit if alsa_uac2_init never ran.
old_exit = """\tplatform_driver_unregister(&uac2->pdrv);
\tplatform_device_unregister(&uac2->pdev);"""

new_exit = """\tif (uac2->pdrv.driver.p)
\t\tplatform_driver_unregister(&uac2->pdrv);
\tif (uac2->pdev.dev.kobj.state_initialized)
\t\tplatform_device_unregister(&uac2->pdev);"""

assert old_exit in src, "old_exit not found"
src = src.replace(old_exit, new_exit, 1)

# 4. Friendly macOS CoreAudio device name ("D-TRK Audio" instead of "Capture Inactive").
src = src.replace('[STR_ASSOC].s = "Source/Sink",', '[STR_ASSOC].s = "D-TRK Audio",', 1)
src = src.replace('[STR_AS_IN_ALT0].s = "Capture Inactive",', '[STR_AS_IN_ALT0].s = "D-TRK Audio",', 1)
src = src.replace('[STR_AS_IN_ALT1].s = "Capture Active",', '[STR_AS_IN_ALT1].s = "D-TRK Audio",', 1)

with open(path, "w") as f:
    f.write(src)
print(f"Patched {path} cleanly for single-ISO A133P UDC + macOS CoreAudio!")
