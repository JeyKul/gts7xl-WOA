# NOTES

Short dated findings, newest first. Status lives in README.md.

## 2026-12-26: ACPI, Samsung GPT safety, SanPolicy

- First Windows attempts hung right after bootmgfw.efi started (DEBUG "ConvertPages: failed to find range 10000000-102CDFFF / 102000-102FFF" are harmless: LoadImage tries the PE's preferred address below DDR, then AllocateAnyPages). Cause: no ACPI at all (AcpiTableDxe/AcpiPlatformDxe/tables commented out in the r8q-derived .fdf), and DtPlatformDxe present, which with PcdDefaultDtPref=TRUE publishes the DT instead of ACPI. Now: Silicium-ACPI Kona/DSDT_Minimal + Common/SSDT + Kona APIC/DBG2/FACP/GTDT/PPTT (uefi/Silicium-ACPI/...), DtPlatformDxe off, SOC_TYPE 1 (865+).
- Lunarixus' gts7Pkg commit: "UFSDxe needs patching", "Will brick your UFS if you don't fix the GPT first". Project-Silicium Guides (Vendors/Samsung/Modding-UFS, SoCs/Snapdragon/Fixing-UFS-LUNs): Windows sees Samsung's LUNs offline (all four LUNs share one disk GUID); onlining them makes Windows rewrite their GPT ("one large unformatted partition") and a reboot then bricks; gdisk r/c/w + j/k gap fixes. gptfdisk shows those j/k gaps on all four LUNs here.
- Checked after three UEFI boots: primary GPTs of sdb/sdc/sdd identical to the October backup, backups valid at the last sector; 55 partitions incl. all bootloader/firmware ones hash-identical to October (changed only expected ones + btd).
- Chosen: no writes to the bootloader LUNs. sda got its own disk GUID (entries unchanged), BCD updated; offline SYSTEM hive SanPolicy 1 (OnlineAll, image default!) -> 4 (OfflineAll), so Windows keeps every non-boot disk offline/read-only. Hive edited with ntfscat / hivexregedit --merge / ntfscp (no mount, no root).
- The 4.19 TWRP's mass storage returns Medium Error on the 4K UFS partitions; the mainline USB 3 TWRP works.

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

## 2026-12-26: ACPI fixed, boot manager hang traced to the memory map
- AcpiTables.inf needs FILE_GUID 7E374E25-8E01-4FEE-87F2-390C23C606CD (what AcpiPlatformDxe looks for). With a random GUID the XSDT held only BGRT and a NULL entry. Now FACP, SSDT, APIC, DBG2, GTDT, PPTT, BGRT are installed.
- GtsDiag (no block device access) chainloads bootmgfw.efi and traces boot/runtime service calls. bootmgfw: GetVariable SetupMode, LoadedImage/DevicePath, AllocatePages @0x102000 (Not Found, harmless), GetMemoryMap, FreePages, then silence: no more firmware calls, device stays cool.
- The UEFI memory map listed as free RAM regions the stock DT reserves: hyp 0x80000000-0x805CFFFF, 0x80700000-0x8085FFFF, 0x80B00000-0x823FFFFF, 0x86E00000-0x891FFFFF, qsee 0xE0000000-0xE27FFFFF. bootmgfw prefers low memory, so it lands in hyp memory: a silent bus stall. Reserved them in MemoryMapLib; testing.
- Memory map fix works: bootmgfw reads the BCD from the ESP, then loads winload.efi from NTFS. KEP patches winload, then ExitBootServices (firmware prints "LockCapsuleInterface" and "XBL App Log Flush"). The hand-over to the Windows kernel happens; waiting on the kernel.
- GtsDiag traces must not print at TPL > TPL_CALLBACK: printing from a hook while bootmgfw sits at TPL_HIGH_LEVEL tripped the DxeCore RaiseTPL assert.
- Kernel hang after ExitBootServices, no spinner or BSOD. Ruled out: Kona/DSDT_Minimal (pipa's full DSDT behaves the same; kept it) and the DEBUG build (RELEASE also stops at the logo). Windows hive: mountmgr NoAutoMount=1 added (SanPolicy still 4); the pre-edit hive is in research/bcd/.
- Next: kernel debugger, KDNET over USB-EEM (DBG2 entry 1 = USB30_PRIM, kd_8003_5143.dll). BCD: debugtype NET, hostip 169.254.255.255, port 50005, busparams 1, key. Host: WinDbg in the win11-2-clone VM with USB passthrough; the device shows up there as "KDNET USB-EEM Network Adapter".
- SPINNER: the Windows kernel runs. Fix: our Mu-Silicium UEFI with Lunarixus' gts7Pkg pieces. ACPI is exactly his four tables (APIC, DSDT_minimal, FACP, GTDT from Mu-Qcom SM8250Pkg; no PPTT, DBG2, SSDT). His memory reservations added: PStore 0xB0000000 (5 MiB), XBL Log Buffer 0x80880000. IPC SHM and BOOT INFO (inside the hyp carve-out 0x80000000-0x805FFFFF) are Reserved instead of BsData, because Windows reuses BsData after ExitBootServices. Image: backup/boot-history/Mu-gts7xlwifi-nathanacpi-mm-20261226.img (RELEASE).
- His Mu-Qcom tree builds in a Debian bookworm container (binaries from our package, RAW.inc from the alioth template), but Samsung's ABL sends that image to download mode, even with the header offsets fixed. Not needed now.
- USB KD: winload bootdebug brings up "KdNet EEM" (045e:064d), but only at high speed, and it keeps dropping (-71, then -110). The Samsung USB stack probably powers the PHY down at ExitBootServices.
- sda GPT: Samsung uses 40 entries (sdb/sdc 4, sdd 40); the spec minimum is 128 and the space for 128 is already reserved (the gdisk j/k "gaps"). sda was expanded to 128 entries with `sgdisk --resize-table=128` from TWRP: partitions identical, all 40 old entries byte-identical, MBR and NTFS backup boot sector untouched, `v` clean. The bootloader still boots from it. sdb/sdc/sdd untouched. Backups are in research/tablet-backup/gpt-128/.
- DSDT: Nathan's DSDT_minimal plus UFS0 (QCOM24A5, 0x01D84000/0x14000, IRQ 0x129, no _DEP). The inbox storufs.inf matches ACPI\QCOM24A5. The Poco F3 UFSDxe "newpatch" (cbz -> b, skips the "UFS IOMMU domain attach ARID 0x10") crashes our UEFI before the logo. pipa HALIOMMUDxe: no change.
- WinPE (ESD index 2, stripped to 494 MB, ramdisk from the ESP, own hive with SanPolicy=4 and NoAutoMount=1, startnet.cmd diagnostics): the UFS controller has started, and all 4 LUNs are visible (SAMSUNG KLUEG8UHDB-C2D1: 238 GB, 8 MB, 8 MB, 60 MB), all GPT, all Offline. No problem devices. So UFS works in Windows with the stock alioth UFSDxe and the UFS0 node.
- Full Windows still hits 0x7B with 0xC0000034. Suspect: disk 0 stays offline under SanPolicy=4 (not recognised as the boot disk), so no volumes.
- WinPE has no findstr or sc, and a missing command inside a pipe aborts the whole batch. Available: pnputil, reg, diskpart, find, wmic (no diskdrive), drvload, bcdedit.
- ROOT CAUSE of the 0x7B, and of the Samsung "brick": WinPE `detail disk` showed disk 0 as "Offline (signature conflict)". Samsung uses the type GUID 0FC63DAF-8483-4772-8E79-3D69D8477DE4 as the *unique* GUID of 11 sda partitions (efs, sec_efs, bota, dqmdbg, keyrefuge, keydata, prism, optics, hidden, omr, spu) and 2 on sdd. sdb/sdc/sdd also share one disk GUID, and sdb/sdc are identical copies. Windows offlines conflicting disks, even its own boot disk. "Online" in Disk Management makes Windows rewrite the IDs itself, which is the brick in the guides.
- Fix, sda only: `sgdisk -u N:R` for partitions 9 12 15 18 24 25 29 30 32 33 34 from TWRP. Only the unique-GUID fields changed (byte-verified), no duplicates left, partition contents untouched. Backups are in research/tablet-backup/gpt-uniq/. sdb/sdc/sdd untouched; they stay offline (conflict + SanPolicy 4).
- Result: full Windows 26100 gets past 0x7B, and the spinner keeps going (first boot).

## 2026-12-26 early morning: command channel, NTFS lesson, touch power
- Command channel: SOFTWARE hive Run key `gts7cmd` -> C:\gts7diag\run.cmd, which runs job.cmd once (output in job.out) and then `shutdown /s`. EnableLUA=0, so jobs run with high integrity (verified). HiberbootEnabled/HibernateEnabled=0. BCD {default}: testsigning on, recoveryenabled No, bootstatuspolicy IgnoreAllFailures (auto-repair had trapped us with no input).
- Lesson: never write NTFS after a hard reset. `ntfsfix -d` emptied a dirty journal, then NTFS_FILE_SYSTEM. Fixed with chkdsk /f from WinPE (online disk 0 only, assign W:). Now Windows always shuts down cleanly after a job, so TWRP's ntfs-3g mounts read-write.
- WinPE on the ESP: wimupdate grows boot.wim, so run wimoptimize before copying (ESP free is ~9 MB).
- Touch (fts1ba90a, QUP0 SE5 0x994000, addr 0x49, TLMM 15) is unpowered in the UEFI: PM8150 L13A off (2.704 V set), L14A off (1.8 V). Samsung's PmicDxe VREG protocol (rev 0x10005) reads fine, but VregSetLevel and VregControl hang (the LDOs are RPMh-owned on SM8250). Our UEFI has RpmhDxe, CmdDbDxe and NpaDxe, but no public headers.
- Plan: a small RPMh client in the UEFI, after Linux rpmh-rsc + cmd-db (cmd-db in the "AOP CMD DB" region 0x80860000), to vote ldoa13/ldoa14 on before ExitBootServices. Then the I2C node in the DSDT (QCOM2511 @0x994000), the Kona I2C/GPI/GPIO drivers, and a port of Fold3's fts5cu56a KMDF driver from SPI to I2C.
- TOUCH POWER WORKS via a direct RPMh vote from UEFI (TouchProbe): apps RSC DRV2 at 0x18220000 (v2.0, TCS block +0xD00, stride 672/cmd 20), ACTIVE TCS 1. cmd-db at 0x80860000 gives ldoa14=0x42100 and ldoa13=0x40A00. VRM +0 = mV, +4 = enable, msgid 0x10108. All commands completed (status 0x10101), and afterwards L13A is on at 3.304 V and L14A on at 1.8 V (VregOk 1).
- The UEFI I2CDxe Open on instance 6 then hangs. Most likely QUP0 SE5 has its FIFO disabled by firmware (GSI/DMA only, see the Linux DT note) and I2CDxe only does FIFO. Not needed: the Windows Qualcomm I2C driver uses GPI DMA.
- Next: move the RPMh LDO vote into a DXE driver (ExitBootServices or ReadyToBoot) so the touch stays powered for Windows; add the DSDT nodes GIO0, QGP0 (GPI0 @0x904000, IRQ 0x115) and I2C @0x994000 (QCOM2511, no _DEP), plus the touch device (I2CSerialBus 0x49, GpioInt TLMM 15 level low); install the Kona GPIO/GPI/I2C drivers via the command channel; port Fold3 fts5cu56a to I2C.
- Touch driver base: Fold3 `drivers/src/q2q_stm_spi` (fts5cu56a KMDF HID minidriver, GPLv3, about 4.9k lines: q2q_stm_spi.c transport, q2q_stm_protocol.c, q2q_stm_gpio.c). The port to I2C stays GPLv3 in its own subfolder. Build tools for it are NOT installed yet: the winget call for VS 2022 Build Tools + WDK in win11-2-clone failed (bad --override quoting); retry with the options in a file.
