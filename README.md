# gts7xl-WOA

Windows 11 on ARM for the **Samsung Galaxy Tab S7+ Wi-Fi** (SM-T970, `gts7xlwifi`, Snapdragon 865 / SM8250 "Kona").

Sister project of [gts7xl-mainline](https://github.com/JeyKul/gts7xl-mainline) (mainline Linux on the same tablet); everything learned about the hardware there is reused here.

> **UEFI boots** (Mu-Silicium, 2026-12-25): its menu shows on the panel. Next: Windows install media.

## Plan

1. **Boot a UEFI.** [Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium) with a `gts7xlwifi` platform on the existing `KonaPkg` (SM8250). The tablet's bootloader (ABL) boots what is in `boot`: a header v1 Android boot image, the same way the Linux kernel is booted in gts7xl-mainline. Goal: Mu-Silicium's boot screen on the panel, then the UEFI shell/menu.
2. **Windows PE / installer** from USB or mass storage, on a Windows partition carved out of `userdata` (plan to be written before anything is repartitioned).
3. **Drivers**: Kona BSP from [WOA-Project](https://github.com/WOA-Project), then the device: STM FTS touch (`fts5cu56a`, as on the Z Fold3), MAX77705 USB-C/charger, Wacom pen, CS35L41 speakers, panel brightness. GPU (Adreno 650) last.

## Building the UEFI

Copy `uefi/` over a [Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium) checkout, add your tablet's own binaries (`Binaries/gts7xlwifi`, extracted from the stock firmware) and device tree (`Resources/DTBs/gts7xlwifi.dtb`), then `python3 build_uefi.py -d gts7xlwifi`. Flash `Mu-gts7xlwifi.img` to `boot` (from Linux or TWRP, after backing `boot` up).

## Safety

Same rules as gts7xl-mainline: only `boot`, `dtbo` and `userdata` are ever written, each backed up first. `efs`, `sec_efs`, `persist`, `modem*`, bootloader partitions, `vbmeta*` are never touched. TWRP stays in `recovery` as the way back. Firmware blobs come from the tablet's own partitions and are not published.

## Prior work and references

- [Lunarixus/Mu-Qcom](https://github.com/Lunarixus/Mu-Qcom) `Platforms/Samsung/gts7Pkg`: an earlier EDK2 platform for this exact tablet (T970, 2800x1752, SM8250Pkg) by Nathan (Lunarixus), on Robotix22's Mu-Qcom, the predecessor of Mu-Silicium.
- [agcarbajo/Port-Windows-11-Galaxy-Z-Fold3](https://github.com/agcarbajo/Port-Windows-11-Galaxy-Z-Fold3): Windows 11 on a Samsung SM8350; the Samsung-side method (UEFI in `boot` via `dd` from TWRP, TWRP in `recovery`, `misc` BCB to get back), plus MAX77705 and STM touch drivers.
- [Blitzhagen/woa-t736b](https://github.com/Blitzhagen/woa-t736b): UEFI on the Galaxy Tab S7 FE 5G.
- SM8250 Windows ports: [WOA-AT-ELISH](https://github.com/alghiffaryfa19/WOA-AT-ELISH) (Xiaomi Pad 5 Pro), [woa-pipa](https://github.com/DevEslam1/woa-pipa) (Xiaomi Pad 6), [matepad11-dby-w09-woa-drivers](https://github.com/hhdy/matepad11-dby-w09-woa-drivers) (Huawei MatePad 11): Kona BSP use and Adreno 650 driver work.
- gts7xl-mainline's own early Mu-Silicium attempt (`uefi/`, 2026-10-31, never booted).

## License

MIT, see [LICENSE](LICENSE). Third-party code and binaries keep their own licenses.
