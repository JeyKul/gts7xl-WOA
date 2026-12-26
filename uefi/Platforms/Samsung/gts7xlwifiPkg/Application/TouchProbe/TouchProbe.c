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
    /* VregSetLevel hung on the first try: only enable, levels stay as the bootloader left them */
    Log ("enable L14A ...\n");
    Log ("enable L14A: %r\n", Vreg->VregControl (0, PM_LDO_14, TRUE));
    Ldo (Vreg, PM_LDO_14, "L14A");
    Log ("enable L13A ...\n");
    Log ("enable L13A: %r\n", Vreg->VregControl (0, PM_LDO_13, TRUE));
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
