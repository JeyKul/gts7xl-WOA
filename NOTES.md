# NOTES

Short dated findings, newest first. Status lives in README.md.

## 2026-12-25 night: first UEFI boot

- Mu-Silicium (afbb34f, Mu_Basecore at its pinned e6a6ed8; stuart_update for onecrypto-bin/Mu-Basetools; venv for the build) builds gts7xlwifiPkg (r8qPkg derivative, KonaPkg) to a 1.9 MB header v1 boot image (load layout identical to the Linux boot images).
- Flashed to `boot` (Linux boot saved as gts7xl-mainline/backup/boot-history/boot-linux-before-uefi-20261225.img): the UEFI boots and draws on the panel, ends at "no bootable image/OS found". So ABL leaves the command-mode panel refreshing; Display Reserved 0x9C000000 size 0x2400000 (same as Lunarixus' gts7Pkg) is right.
- The October 1392-byte image was a stale build state, not a broken package.

## 2026-12-25: start

- Mu-Silicium checkout with an untracked gts7xlwifiPkg from 2026-10-31 exists in gts7xl-mainline/src/Mu-Silicium; its Mu-gts7xlwifi.img is 1392 bytes (build never produced a UEFI).
- Lunarixus/Mu-Qcom gts7Pkg targets the T970 (SMBIOS "Galaxy Tab S7+", 2800x1752, PcdSystemMemoryBase 0x80000000, PcdRamPartitionBase 0xB4500000, SM8250Pkg); last push 2024-05. Compare its memory map with ours before the first boot.
- ABL boots header v1 boot images here (kernel+dtb appended, base 0x10000000, pagesize 2048), see gts7xl-mainline CLAUDE.md; the Z Fold3's ABL wants header v3.
