# NOTES

Short dated findings, newest first. Status lives in README.md.

## 2026-12-25 night: Windows installed offline (from Linux, no root)

- With the user in the `disk` group, the USB 3 TWRP's mass-storage LUNs (/dev/disk/by-id/usb-Linux_File-Stor_Gadget_<serial>-0:0 = win, -0:1 = esp) are writable without root.
- `mkfs.ntfs -F -s 4096 -p <win start sector> -L Windows` on LUN 0, then `wimapply <esd> 5 <LUN 0>` (Win11 Pro ARM64 26100.4349, NTFS mode via libntfs-3g): 174556 files, 12 GiB.
- BCD without bcdboot: take a bcdboot-made BCD from any x64 Windows VM disk (`guestfish --ro`), replace its three GUIDs in little-endian byte order with the tablet's (VM Windows partition -> `win` unique GUID, VM ESP -> `esp` unique GUID, VM disk -> LUN 0 disk GUID; read them with `sgdisk -i` / `-p` in TWRP). Check with hivexregedit. Boot files: `wimextract <esd> 5 /Windows/Boot/EFI /Windows/Boot/Fonts`, written with mtools to \EFI\Microsoft\Boot\{*,BCD,Fonts} and \EFI\Boot\bootaa64.efi.
- Then Mu-gts7xlwifi.img back into `boot` for the first Windows boot.

## 2026-12-25 late: partitions, USB 3 TWRP, install media

- Repartitioned LUN 0 (sda, 4K sectors) from TWRP with a full sgdisk (gptfdisk + glibc libs, run via ld-linux): 36 userdata 3136000-5233151 (8 GiB, type and unique GUID kept, ext4), 37 esp 5233152-5364223 (512 MiB, EF00, FAT32 4K sectors, 1 sector/cluster), 38 win 5364224-62458874 (217.8 GiB, 0700, still unformatted). Entries 1-35 checksum unchanged, sgdisk -v clean. Old GPT: research/tablet-backup/sda-gpt-before-windows.bin. Kept data: research/tablet-backup/tablet-userdata-keep-20261225.tar (fp chroot with stock vendor libs, extracted firmware, sensor/S Pen state).
- Mainline TWRP with today's kernel (USB 3): out of gts7xl-mainline: build-twrp kernel (kernel-config.sh) + old twrp-mainline ramdisk; research/twrp-usb3/twrp-mainline-usb3.img. Currently flashed in `boot` (recovery still has the 4.19 TWRP). adb at super-speed. `setprop sys.usb.config mass_storage,adb` with lun.0=/dev/block/sda38 (win), lun.1=/dev/block/sda37 (esp): PC sees two 4K-sector USB drives.
- Media: official Win11 ARM64 24H2 26100.4349 de-de consumer ESD from MCT products.cab (sha1 cd79755f...), downloading to research/media/.
- Next: format win NTFS, dism /apply-image, bcdboot X:\Windows /s S: /f UEFI (win11 VM with USB passthrough, or Linux wimlib + a hand-made BCD), then flash Mu-gts7xlwifi.img to boot. testsigning/nointegritychecks later for drivers.

## 2026-12-25 night: first UEFI boot

- Mu-Silicium (afbb34f, Mu_Basecore at its pinned e6a6ed8; stuart_update for onecrypto-bin/Mu-Basetools; venv for the build) builds gts7xlwifiPkg (r8qPkg derivative, KonaPkg) to a 1.9 MB header v1 boot image (load layout identical to the Linux boot images).
- Flashed to `boot` (Linux boot saved as gts7xl-mainline/backup/boot-history/boot-linux-before-uefi-20261225.img): the UEFI boots and draws on the panel, ends at "no bootable image/OS found". So ABL leaves the command-mode panel refreshing; Display Reserved 0x9C000000 size 0x2400000 (same as Lunarixus' gts7Pkg) is right.
- The October 1392-byte image was a stale build state, not a broken package.

## 2026-12-25: start

- Mu-Silicium checkout with an untracked gts7xlwifiPkg from 2026-10-31 exists in gts7xl-mainline/src/Mu-Silicium; its Mu-gts7xlwifi.img is 1392 bytes (build never produced a UEFI).
- Lunarixus/Mu-Qcom gts7Pkg targets the T970 (SMBIOS "Galaxy Tab S7+", 2800x1752, PcdSystemMemoryBase 0x80000000, PcdRamPartitionBase 0xB4500000, SM8250Pkg); last push 2024-05. Compare its memory map with ours before the first boot.
- ABL boots header v1 boot images here (kernel+dtb appended, base 0x10000000, pagesize 2048), see gts7xl-mainline CLAUDE.md; the Z Fold3's ABL wants header v3.
