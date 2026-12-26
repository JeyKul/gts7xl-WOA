/** @file
  TouchProbe: powers the STM fts1ba90a touch controller (PM8150 L13A 3.3 V,
  L14A 1.8 V) and reads its chip ID over the QUP0 SE5 I2C bus (address 0x49),
  through Samsung's own PmicDxe and I2CDxe. Log: \touchprobe.txt on the ESP.
  No block device access.
**/
#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

/* Qualcomm PMIC VREG protocol (edk2-msm EFIPmicVreg.h) */
STATIC EFI_GUID mPmicVregGuid = { 0x22d38d3d, 0xe8b6, 0x4f8f, { 0x9c, 0x26, 0xbc, 0xeb, 0x07, 0xd6, 0xcb, 0x68 } };
#define PM_LDO_13  12
#define PM_LDO_14  13
typedef struct { UINT32 PullDown; UINT32 SwMode; UINT32 PinCtrled; UINT32 SwEnable; BOOLEAN VregOk; } PM_VREG_STATUS;
typedef struct {
  UINT64     Revision;
  EFI_STATUS (EFIAPI *VregControl)(UINT32 Pmic, UINT32 Id, BOOLEAN Enable);
  EFI_STATUS (EFIAPI *VregSetLevel)(UINT32 Pmic, UINT32 Id, UINT32 Mv);
  EFI_STATUS (EFIAPI *VregGetLevel)(UINT32 Pmic, UINT32 Id, UINT32 *Mv);
  VOID       *VregSetPwrMode;
  VOID       *VregMultiphaseCtrl;
  EFI_STATUS (EFIAPI *VregGetStatus)(UINT32 Pmic, UINT32 Id, PM_VREG_STATUS *St);
} PM_VREG_PROTOCOL;

/* Qualcomm I2C protocol (edk2-msm EFII2C.h) */
STATIC EFI_GUID mI2cGuid = { 0xb27ae8b1, 0x3e10, 0x4d07, { 0xab, 0x5c, 0xeb, 0x9a, 0x6d, 0xc6, 0xfa, 0x8f } };
typedef struct { UINT32 BusFrequency; UINT32 SlaveAddress; UINT32 Mode; UINT32 SlaveMaxClockStretch; UINT32 Cfg1; UINT32 Cfg2; } I2C_CFG;
typedef struct {
  UINT64 Revision;
  UINT32 (EFIAPI *Open)(UINT32 Instance, VOID **Handle);
  UINT32 (EFIAPI *Read)(VOID *H, I2C_CFG *Cfg, UINT16 Off, UINT16 OffLen, UINT8 *Buf, UINT16 Len, UINT32 *Done, UINT32 TimeoutMs);
  VOID   *Write;
  VOID   *Transfer;
  UINT32 (EFIAPI *Close)(VOID *H);
} I2C_PROTOCOL;

STATIC EFI_FILE_PROTOCOL *mLog;

STATIC VOID
Log (CONST CHAR8 *Fmt, ...)
{
  CHAR8   Buf[256];
  VA_LIST Va;
  UINTN   Len;

  VA_START (Va, Fmt);
  Len = AsciiVSPrint (Buf, sizeof (Buf), Fmt, Va);
  VA_END (Va);
  AsciiPrint ("%a", Buf);
  if (mLog != NULL) {
    mLog->Write (mLog, &Len, Buf);
    mLog->Flush (mLog);
  }
}


/* ---- minimal RPMh client (after Linux drivers/soc/qcom/cmd-db.c + rpmh-rsc.c) ---- */
#define CMD_DB_BASE   0x80860000UL
#define RSC_DRV2_BASE 0x18220000UL
#define TCS_BASE      (RSC_DRV2_BASE + 0xD00)
#define TCS_ID        1               /* second ACTIVE TCS: leave TCS 0 to RpmhDxe */

STATIC UINT32 mTcsStride, mCmdStride, mRegCtl, mRegSts, mRegCmdEn, mRegWait, mRegMsg, mRegAddr, mRegData, mRegCmdSts;

STATIC UINT32 Rd32 (UINTN A) { return *(volatile UINT32 *)A; }
STATIC VOID   Wr32 (UINTN A, UINT32 V) { *(volatile UINT32 *)A = V; __asm__ volatile ("dsb sy" ::: "memory"); }

STATIC UINT32
CmdDbAddr (CONST CHAR8 *Name)
{
  UINT8  *Db = (UINT8 *)CMD_DB_BASE;
  UINTN  i, j;

  if (!(Db[4] == 0xdb && Db[5] == 0x30 && Db[6] == 0x03 && Db[7] == 0x0c)) {
    Log ("cmd-db: bad magic %02x %02x %02x %02x\n", Db[4], Db[5], Db[6], Db[7]);
    return 0;
  }
  for (i = 0; i < 8; i++) {
    UINT8  *Rsc   = Db + 8 + i * 16;
    UINT16 Slv    = *(UINT16 *)(Rsc + 0);
    UINT16 HdrOff = *(UINT16 *)(Rsc + 2);
    UINT16 Cnt    = *(UINT16 *)(Rsc + 6);
    UINT8  *Ent   = Db + 144 + HdrOff;

    if (Slv == 0)
      continue;
    for (j = 0; j < Cnt; j++, Ent += 24) {
      CHAR8 Id[9];

      CopyMem (Id, Ent, 8);
      Id[8] = 0;
      if (AsciiStrCmp (Id, Name) == 0)
        return *(UINT32 *)(Ent + 16);
    }
  }
  return 0;
}

STATIC EFI_STATUS
RpmhWrite (UINT32 *Addr, UINT32 *Data, UINTN N)
{
  UINTN  T = TCS_BASE + mTcsStride * TCS_ID, j, Wait;
  UINT32 Mask = 0, Ctl;

  if (Rd32 (T + mRegSts) == 0) {
    Log ("  TCS %u busy (status 0)\n", TCS_ID);
    return EFI_NOT_READY;
  }
  Wr32 (T + mRegCmdEn, 0);
  for (j = 0; j < N; j++) {
    Wr32 (T + mRegMsg  + mCmdStride * j, 0x10108);   /* LEN 8 | WRITE | RESP_REQ */
    Wr32 (T + mRegAddr + mCmdStride * j, Addr[j]);
    Wr32 (T + mRegData + mCmdStride * j, Data[j]);
    Mask |= 1u << j;
  }
  Wr32 (T + mRegWait, Mask);
  Wr32 (T + mRegCmdEn, Mask);
  Ctl = Rd32 (T + mRegCtl) & ~(1u << 24);
  Wr32 (T + mRegCtl, Ctl);
  Ctl &= ~(1u << 16);
  Wr32 (T + mRegCtl, Ctl);
  Wr32 (T + mRegCtl, 1u << 16);
  Wr32 (T + mRegCtl, (1u << 16) | (1u << 24));

  for (Wait = 0; Wait < 1000; Wait++) {          /* up to 100 ms */
    BOOLEAN Done = TRUE;

    for (j = 0; j < N; j++)
      if (!(Rd32 (T + mRegCmdSts + mCmdStride * j) & (1u << 16)))
        Done = FALSE;
    if (Done)
      break;
    gBS->Stall (100);
  }
  for (j = 0; j < N; j++)
    Log ("  cmd %u addr %05x data %u status %x\n", j, Addr[j], Data[j], Rd32 (T + mRegCmdSts + mCmdStride * j));
  Wr32 (TCS_BASE + 0x08, 1u << TCS_ID);           /* IRQ clear */
  Wr32 (T + mRegCmdEn, 0);
  Wr32 (T + mRegCtl, 0);
  return Wait < 1000 ? EFI_SUCCESS : EFI_TIMEOUT;
}

STATIC VOID
RpmhLdoOn (CONST CHAR8 *Res, UINT32 Mv)
{
  UINT32 A = CmdDbAddr (Res);
  UINT32 Addr[2], Data[2];

  Log ("%a: cmd-db addr %05x\n", Res, A);
  if (A == 0)
    return;
  Addr[0] = A + 0x0; Data[0] = Mv;   /* VRM voltage (mV) */
  Addr[1] = A + 0x4; Data[1] = 1;    /* VRM enable */
  Log ("%a: vote %u mV + enable: %r\n", Res, Mv, RpmhWrite (Addr, Data, 2));
}

STATIC VOID
Ldo (PM_VREG_PROTOCOL *P, UINT32 Id, CONST CHAR8 *Name)
{
  PM_VREG_STATUS St;
  UINT32         Mv = 0;

  ZeroMem (&St, sizeof (St));
  P->VregGetStatus (0, Id, &St);
  P->VregGetLevel (0, Id, &Mv);
  Log ("  %a: enabled %u ok %u level %u mV\n", Name, St.SwEnable, St.VregOk, Mv);
}

EFI_STATUS
EFIAPI
TouchProbeMain (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_LOADED_IMAGE_PROTOCOL       *Li;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL               *Root;
  PM_VREG_PROTOCOL                *Vreg = NULL;
  I2C_PROTOCOL                    *I2c  = NULL;
  EFI_STATUS                      St;
  UINT32                          Inst[] = { 6, 5 };
  UINTN                           i;

  if (!EFI_ERROR (gBS->HandleProtocol (ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Li)) &&
      !EFI_ERROR (gBS->HandleProtocol (Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
      !EFI_ERROR (Fs->OpenVolume (Fs, &Root)))
    Root->Open (Root, &mLog, L"\\touchprobe.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);

  Log ("TouchProbe: fts1ba90a on QUP0 SE5 @0x49\n");

  St = gBS->LocateProtocol (&mPmicVregGuid, NULL, (VOID **)&Vreg);
  Log ("PMIC VREG protocol: %r rev %lx\n", St, Vreg ? Vreg->Revision : 0);
  if (!EFI_ERROR (St)) {
    Log ("before:\n");
    Ldo (Vreg, PM_LDO_13, "L13A");
    Ldo (Vreg, PM_LDO_14, "L14A");
    /* Samsung's VREG writes hang (RPMh-owned LDOs): vote through RPMh directly */
    {
      UINT32 Id = Rd32 (RSC_DRV2_BASE), Cfg = Rd32 (RSC_DRV2_BASE + 0x0C);

      Log ("RSC id %08x (v%u.%u) config %08x\n", Id, (Id >> 16) & 0xff, (Id >> 8) & 0xff, Cfg);
      mTcsStride = 672;
      if (((Id >> 16) & 0xff) >= 3) {
        mCmdStride = 24; mRegWait = 0x20; mRegCtl = 0x24; mRegSts = 0x28; mRegCmdEn = 0x2C;
        mRegMsg = 0x34; mRegAddr = 0x38; mRegData = 0x3C; mRegCmdSts = 0x40;
      } else {
        mCmdStride = 20; mRegWait = 0x10; mRegCtl = 0x14; mRegSts = 0x18; mRegCmdEn = 0x1C;
        mRegMsg = 0x30; mRegAddr = 0x34; mRegData = 0x38; mRegCmdSts = 0x3C;
      }
      RpmhLdoOn ("ldoa14", 1800);
      RpmhLdoOn ("ldoa13", 3304);
    }
    gBS->Stall (300 * 1000);
    Log ("after:\n");
    Ldo (Vreg, PM_LDO_13, "L13A");
    Ldo (Vreg, PM_LDO_14, "L14A");
  }

  St = gBS->LocateProtocol (&mI2cGuid, NULL, (VOID **)&I2c);
  Log ("I2C protocol: %r rev %lx\n", St, I2c ? I2c->Revision : 0);
  if (!EFI_ERROR (St)) {
    for (i = 0; i < ARRAY_SIZE (Inst); i++) {
      VOID    *H = NULL;
      I2C_CFG Cfg;
      UINT8   Id[5];
      UINT32  Done = 0, R;

      R = I2c->Open (Inst[i], &H);
      Log ("instance %u: open %u\n", Inst[i], R);
      if (R != 0)
        continue;
      ZeroMem (&Cfg, sizeof (Cfg));
      ZeroMem (Id, sizeof (Id));
      Cfg.BusFrequency = 400;
      Cfg.SlaveAddress = 0x49;
      R = I2c->Read (H, &Cfg, 0x22, 1, Id, sizeof (Id), &Done, 100);
      Log ("instance %u: read id status %u got %u: %02x %02x %02x %02x %02x\n",
           Inst[i], R, Done, Id[0], Id[1], Id[2], Id[3], Id[4]);
      I2c->Close (H);
      if (R == 0 && (Id[2] == 0x39 || Id[2] == 0x48) && Id[3] == 0x36) {
        Log ("FOUND fts1ba90a on instance %u\n", Inst[i]);
        break;
      }
    }
  }

  Log ("TouchProbe: done\n");
  if (mLog != NULL)
    mLog->Close (mLog);
  gBS->Stall (8 * 1000 * 1000);
  {
    EFI_HANDLE Img = NULL;

    St = gBS->LoadImage (FALSE, ImageHandle, FileDevicePath (Li->DeviceHandle, L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi"), NULL, 0, &Img);
    if (!EFI_ERROR (St))
      gBS->StartImage (Img, NULL, NULL);
  }
  return EFI_SUCCESS;
}
