# NOTES

Short dated findings, newest first. Status lives in README.md.

## 2026-12-25: start

- Mu-Silicium checkout with an untracked gts7xlwifiPkg from 2026-10-31 exists in gts7xl-mainline/src/Mu-Silicium; its Mu-gts7xlwifi.img is 1392 bytes (build never produced a UEFI).
- Lunarixus/Mu-Qcom gts7Pkg targets the T970 (SMBIOS "Galaxy Tab S7+", 2800x1752, PcdSystemMemoryBase 0x80000000, PcdRamPartitionBase 0xB4500000, SM8250Pkg); last push 2024-05. Compare its memory map with ours before the first boot.
- ABL boots header v1 boot images here (kernel+dtb appended, base 0x10000000, pagesize 2048), see gts7xl-mainline CLAUDE.md; the Z Fold3's ABL wants header v3.
