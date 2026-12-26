/* GtsDiag: what Windows Boot Manager would see, written to \gtsdiag.txt on the ESP.
 * Every line is flushed, so a hang leaves its last step in the file. */
#include <Uefi.h>
#include <Guid/Acpi.h>
#include <IndustryStandard/Acpi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

STATIC EFI_FILE_PROTOCOL *mLog;

STATIC VOID
Log (CONST CHAR8 *Fmt, ...)
{
  CHAR8   Buf[512];
  VA_LIST Va;
  UINTN   Len;

  VA_START (Va, Fmt);
  Len = AsciiVSPrint (Buf, sizeof (Buf), Fmt, Va);
  VA_END (Va);
  if (mLog != NULL) {
    mLog->Write (mLog, &Len, Buf);
    mLog->Flush (mLog);
  }
  AsciiPrint ("%a", Buf);
}

/* Is [Addr, Addr+Len) inside a memory map region that is not reserved/MMIO? */
STATIC BOOLEAN
Mapped (UINT64 Addr, UINT64 Len, UINT32 *Type)
{
  UINTN                 Size = 0, Key, DescSize, i;
  UINT32                Ver;
  EFI_MEMORY_DESCRIPTOR *Map, *D;
  BOOLEAN               Ok = FALSE;

  gBS->GetMemoryMap (&Size, NULL, &Key, &DescSize, &Ver);
  Size += 4096;
  Map = AllocatePool (Size);
  if (Map == NULL || EFI_ERROR (gBS->GetMemoryMap (&Size, Map, &Key, &DescSize, &Ver)))
    return FALSE;
  for (i = 0; i < Size / DescSize; i++) {
    D = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)Map + i * DescSize);
    if (Addr >= D->PhysicalStart && Addr + Len <= D->PhysicalStart + EFI_PAGES_TO_SIZE (D->NumberOfPages)) {
      *Type = D->Type;
      Ok    = TRUE;
    }
  }
  FreePool (Map);
  return Ok;
}

STATIC VOID
Hex (CONST CHAR8 *What, VOID *P, UINTN N)
{
  UINT8 *B = P;
  UINTN i;
  CHAR8 Line[200];
  UINTN o = 0;

  for (i = 0; i < N; i++) {
    o += AsciiSPrint (Line + o, sizeof (Line) - o, "%02x", B[i]);
    if ((i & 31) == 31 || i == N - 1) {
      Log ("  %a+%02x: %a\n", What, i & ~31u, Line);
      o = 0;
    }
  }
}

STATIC VOID
LogAcpi (VOID)
{
  EFI_ACPI_2_0_ROOT_SYSTEM_DESCRIPTION_POINTER *Rsdp = NULL;
  EFI_ACPI_DESCRIPTION_HEADER                  *Xsdt;
  UINTN                                        i, n;
  UINT64                                       Ent;
  UINT32                                       Type = 0;

  for (i = 0; i < gST->NumberOfTableEntries; i++) {
    Log ("  config %g at %p\n", &gST->ConfigurationTable[i].VendorGuid, gST->ConfigurationTable[i].VendorTable);
    if (CompareGuid (&gST->ConfigurationTable[i].VendorGuid, &gEfiAcpi20TableGuid)) {
      Rsdp = gST->ConfigurationTable[i].VendorTable;
    }
  }
  if (Rsdp == NULL)
    return;
  Hex ("RSDP", Rsdp, sizeof (*Rsdp));
  Log ("RSDP rev %u rsdt %x xsdt %lx\n", Rsdp->Revision, Rsdp->RsdtAddress, Rsdp->XsdtAddress);
  Xsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
  if (Xsdt == NULL)
    return;
  Hex ("XSDT", Xsdt, Xsdt->Length > 96 ? 96 : Xsdt->Length);
  n = (Xsdt->Length - sizeof (*Xsdt)) / 8;
  for (i = 0; i < n; i++) {
    Ent = ReadUnaligned64 ((UINT64 *)((UINT8 *)(Xsdt + 1) + i * 8));
    if (!Mapped (Ent, sizeof (EFI_ACPI_DESCRIPTION_HEADER), &Type)) {
      Log ("  entry %u -> %lx: NOT IN MEMORY MAP\n", i, Ent);
      continue;
    }
    {
      EFI_ACPI_DESCRIPTION_HEADER *T = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Ent;
      CHAR8                       S[5];

      CopyMem (S, &T->Signature, 4);
      S[4] = 0;
      Log ("  entry %u -> %lx (type %u): %a len %u\n", i, Ent, Type, S, T->Length);
    }
  }
}

STATIC VOID
LogMemoryMap (VOID)
{
  UINTN                 Size = 0, Key, DescSize, i;
  UINT32                Ver;
  EFI_MEMORY_DESCRIPTOR *Map = NULL, *D;
  UINT64                Conv = 0, Largest = 0;

  gBS->GetMemoryMap (&Size, NULL, &Key, &DescSize, &Ver);
  Size += 4096;
  Map = AllocatePool (Size);
  if (Map == NULL || EFI_ERROR (gBS->GetMemoryMap (&Size, Map, &Key, &DescSize, &Ver)))
    return;
  for (i = 0; i < Size / DescSize; i++) {
    D = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)Map + i * DescSize);
    if (D->Type == EfiConventionalMemory) {
      Conv += D->NumberOfPages;
      if (D->NumberOfPages > Largest)
        Largest = D->NumberOfPages;
    }
  }
  Log ("memory map: %u entries, conventional %lu MiB, largest free block %lu MiB\n",
       Size / DescSize, Conv / 256, Largest / 256);
  for (i = 0; i < Size / DescSize; i++) {
    D = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)Map + i * DescSize);
    Log ("  mm %3u type %2u %016lx-%016lx pages %8lx attr %016lx\n", i, D->Type, D->PhysicalStart,
         D->PhysicalStart + EFI_PAGES_TO_SIZE (D->NumberOfPages) - 1, D->NumberOfPages, D->Attribute);
  }
  FreePool (Map);
}


/* --- trace what Windows Boot Manager asks the firmware for (screen only) --- */
STATIC EFI_BOOT_SERVICES mOrig;
STATIC UINTN             mCalls;

STATIC UINT64 mSkipped;

/* Console output raises the TPL itself: printing above TPL_CALLBACK asserts */
STATIC BOOLEAN
CanPrint (VOID)
{
  EFI_TPL Cur = mOrig.RaiseTPL (TPL_HIGH_LEVEL);

  mOrig.RestoreTPL (Cur);
  return Cur <= TPL_CALLBACK;
}

#define T(Fmt, ...)  do { mCalls++; if (CanPrint ()) AsciiPrint ("%u " Fmt " [skipped %lu]\n", mCalls, ##__VA_ARGS__, mSkipped); else mSkipped++; } while (0)

STATIC EFI_STATUS EFIAPI H_HandleProtocol (EFI_HANDLE H, EFI_GUID *G, VOID **I)
{ EFI_STATUS S; T ("HandleProtocol %g", G); S = mOrig.HandleProtocol (H, G, I); return S; }
STATIC UINT64 mDpOpens;
STATIC EFI_STATUS EFIAPI H_OpenProtocol (EFI_HANDLE H, EFI_GUID *G, VOID **I, EFI_HANDLE A, EFI_HANDLE C, UINT32 At)
{
  if (CompareGuid (G, &gEfiDevicePathProtocolGuid)) {
    if ((mDpOpens++ % 1000) == 0)
      T ("OpenProtocol DevicePath (x%lu)", mDpOpens);
  } else {
    T ("OpenProtocol %g", G);
  }
  return mOrig.OpenProtocol (H, G, I, A, C, At);
}
STATIC EFI_STATUS EFIAPI H_LocateProtocol (EFI_GUID *G, VOID *R, VOID **I)
{ EFI_STATUS S = mOrig.LocateProtocol (G, R, I); T ("LocateProtocol %g -> %r", G, S); return S; }
STATIC EFI_STATUS EFIAPI H_LocateHandleBuffer (EFI_LOCATE_SEARCH_TYPE St, EFI_GUID *G, VOID *K, UINTN *N, EFI_HANDLE **B)
{ EFI_STATUS S = mOrig.LocateHandleBuffer (St, G, K, N, B); T ("LocateHandleBuffer %g -> %r n=%u", G, S, N ? *N : 0); return S; }
STATIC EFI_STATUS EFIAPI H_LocateHandle (EFI_LOCATE_SEARCH_TYPE St, EFI_GUID *G, VOID *K, UINTN *Sz, EFI_HANDLE *B)
{ EFI_STATUS S = mOrig.LocateHandle (St, G, K, Sz, B); T ("LocateHandle %g -> %r", G, S); return S; }
STATIC EFI_STATUS EFIAPI H_AllocatePages (EFI_ALLOCATE_TYPE Ty, EFI_MEMORY_TYPE M, UINTN P, EFI_PHYSICAL_ADDRESS *A)
{ EFI_PHYSICAL_ADDRESS Req = A ? *A : 0; EFI_STATUS S = mOrig.AllocatePages (Ty, M, P, A); T ("AllocatePages t%u m%u %u pages @%lx -> %r %lx", Ty, M, P, Req, S, A ? *A : 0); return S; }
STATIC EFI_STATUS EFIAPI H_GetMemoryMap (UINTN *Sz, EFI_MEMORY_DESCRIPTOR *M, UINTN *K, UINTN *Ds, UINT32 *V)
{ EFI_STATUS S = mOrig.GetMemoryMap (Sz, M, K, Ds, V); T ("GetMemoryMap -> %r", S); return S; }
STATIC EFI_STATUS EFIAPI H_CreateEvent (UINT32 Ty, EFI_TPL Tpl, EFI_EVENT_NOTIFY F, VOID *C, EFI_EVENT *E)
{ T ("CreateEvent %x", Ty); return mOrig.CreateEvent (Ty, Tpl, F, C, E); }
STATIC EFI_STATUS EFIAPI H_SetTimer (EFI_EVENT E, EFI_TIMER_DELAY Ty, UINT64 Tr)
{ T ("SetTimer %u %lu", Ty, Tr); return mOrig.SetTimer (E, Ty, Tr); }
STATIC EFI_STATUS EFIAPI H_WaitForEvent (UINTN N, EFI_EVENT *E, UINTN *I)
{ T ("WaitForEvent %u", N); return mOrig.WaitForEvent (N, E, I); }
STATIC UINT64 mStalls;
STATIC EFI_STATUS EFIAPI H_Stall (UINTN Us)
{
  UINT64 Cnt, Frq;

  if ((mStalls++ % 2000) == 0) {
    __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (Cnt));
    __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (Frq));
    T ("Stall %u (x%lu) cntvct %lx cntfrq %lu", Us, mStalls, Cnt, Frq);
  }
  return mOrig.Stall (Us);
}
STATIC EFI_STATUS EFIAPI H_SetWatchdogTimer (UINTN To, UINT64 C, UINTN Sz, CHAR16 *D)
{ T ("SetWatchdogTimer %u", To); return mOrig.SetWatchdogTimer (To, C, Sz, D); }
STATIC EFI_STATUS EFIAPI H_ExitBootServices (EFI_HANDLE H, UINTN K)
{ T ("ExitBootServices"); return mOrig.ExitBootServices (H, K); }
STATIC EFI_STATUS EFIAPI H_LoadImage (BOOLEAN B, EFI_HANDLE P, EFI_DEVICE_PATH_PROTOCOL *D, VOID *Src, UINTN Sz, EFI_HANDLE *I)
{ EFI_STATUS S = mOrig.LoadImage (B, P, D, Src, Sz, I); T ("LoadImage -> %r", S); return S; }
STATIC EFI_STATUS EFIAPI H_StartImage (EFI_HANDLE I, UINTN *Sz, CHAR16 **D)
{ T ("StartImage"); return mOrig.StartImage (I, Sz, D); }
STATIC EFI_STATUS EFIAPI H_ConnectController (EFI_HANDLE C, EFI_HANDLE *D, EFI_DEVICE_PATH_PROTOCOL *R, BOOLEAN Rec)
{ EFI_STATUS S; T ("ConnectController"); S = mOrig.ConnectController (C, D, R, Rec); T ("ConnectController done %r", S); return S; }


STATIC EFI_RUNTIME_SERVICES mOrigRt;
STATIC UINT64               mChecks, mTpls;
STATIC EFI_STATUS EFIAPI H_GetTime (EFI_TIME *Tm, EFI_TIME_CAPABILITIES *C)
{ return mOrigRt.GetTime (Tm, C); }
STATIC EFI_STATUS EFIAPI H_GetVariable (CHAR16 *N, EFI_GUID *G, UINT32 *A, UINTN *Sz, VOID *D)
{ EFI_STATUS S = mOrigRt.GetVariable (N, G, A, Sz, D); T ("GetVariable %s -> %r", N, S); return S; }
STATIC EFI_STATUS EFIAPI H_SetVariable (CHAR16 *N, EFI_GUID *G, UINT32 A, UINTN Sz, VOID *D)
{ EFI_STATUS S = mOrigRt.SetVariable (N, G, A, Sz, D); T ("SetVariable %s -> %r", N, S); return S; }
STATIC EFI_STATUS EFIAPI H_GetNextVariableName (UINTN *Sz, CHAR16 *N, EFI_GUID *G)
{ EFI_STATUS S = mOrigRt.GetNextVariableName (Sz, N, G); T ("GetNextVariableName -> %r", S); return S; }
STATIC EFI_STATUS EFIAPI H_CheckEvent (EFI_EVENT E)
{ if ((mChecks++ % 1000) == 0) T ("CheckEvent (x%lu)", mChecks); return mOrig.CheckEvent (E); }
STATIC EFI_TPL EFIAPI H_RaiseTPL (EFI_TPL N)
{ if ((mTpls++ % 20000) == 0) T ("RaiseTPL %u (x%lu)", N, mTpls); return mOrig.RaiseTPL (N); }
STATIC EFI_STATUS EFIAPI H_FreePages (EFI_PHYSICAL_ADDRESS A, UINTN P)
{ T ("FreePages %lx %u", A, P); return mOrig.FreePages (A, P); }

/* Reads go through each BlockIo's ReadBlocks: wrap them per protocol instance */
#define MAX_BIO 128
STATIC EFI_BLOCK_IO_PROTOCOL *mBio[MAX_BIO];
STATIC EFI_BLOCK_READ         mBioRead[MAX_BIO];
STATIC UINTN                  mBioN;

STATIC UINT64 mReads;
STATIC EFI_STATUS EFIAPI H_ReadBlocks (EFI_BLOCK_IO_PROTOCOL *This, UINT32 Id, EFI_LBA Lba, UINTN Sz, VOID *Buf)
{
  UINTN      i;
  EFI_STATUS S = EFI_DEVICE_ERROR;

  for (i = 0; i < mBioN; i++) {
    if (mBio[i] == This) {
      S = mBioRead[i] (This, Id, Lba, Sz, Buf);
      mReads++;
      if (EFI_ERROR (S))
        T ("ReadBlocks bio%u lba %lu size %u -> %r", i, Lba, Sz, S);
      else if ((mReads % 500) == 1)
        T ("ReadBlocks (x%lu) last bio%u lba %lu", mReads, i, Lba);
      break;
    }
  }
  return S;
}

STATIC VOID
HookAll (VOID)
{
  EFI_HANDLE *H;
  UINTN      N, i;

  CopyMem (&mOrig, gBS, sizeof (mOrig));
  if (!EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiBlockIoProtocolGuid, NULL, &N, &H))) {
    for (i = 0; i < N && mBioN < MAX_BIO; i++) {
      EFI_BLOCK_IO_PROTOCOL *B;

      if (!EFI_ERROR (gBS->HandleProtocol (H[i], &gEfiBlockIoProtocolGuid, (VOID **)&B))) {
        mBio[mBioN]     = B;
        mBioRead[mBioN] = B->ReadBlocks;
        B->ReadBlocks   = H_ReadBlocks;
        mBioN++;
      }
    }
  }
  gBS->HandleProtocol      = H_HandleProtocol;
  gBS->OpenProtocol        = H_OpenProtocol;
  gBS->LocateProtocol      = H_LocateProtocol;
  gBS->LocateHandleBuffer  = H_LocateHandleBuffer;
  gBS->LocateHandle        = H_LocateHandle;
  gBS->AllocatePages       = H_AllocatePages;
  gBS->GetMemoryMap        = H_GetMemoryMap;
  gBS->CreateEvent         = H_CreateEvent;
  gBS->SetTimer            = H_SetTimer;
  gBS->WaitForEvent        = H_WaitForEvent;
  gBS->Stall               = H_Stall;
  gBS->SetWatchdogTimer    = H_SetWatchdogTimer;
  gBS->ExitBootServices    = H_ExitBootServices;
  gBS->LoadImage           = H_LoadImage;
  gBS->StartImage          = H_StartImage;
  gBS->ConnectController   = H_ConnectController;
  gBS->CheckEvent          = H_CheckEvent;
  gBS->RaiseTPL            = H_RaiseTPL;
  gBS->FreePages           = H_FreePages;
  CopyMem (&mOrigRt, gRT, sizeof (mOrigRt));
  gRT->GetTime             = H_GetTime;
  gRT->GetVariable         = H_GetVariable;
  gRT->SetVariable         = H_SetVariable;
  gRT->GetNextVariableName = H_GetNextVariableName;
  gRT->Hdr.CRC32 = 0;
  mOrig.CalculateCrc32 (gRT, gRT->Hdr.HeaderSize, &gRT->Hdr.CRC32);
  gBS->Hdr.CRC32 = 0;
  mOrig.CalculateCrc32 (gBS, gBS->Hdr.HeaderSize, &gBS->Hdr.CRC32);
  AsciiPrint ("hooks in: %u block devices\n", mBioN);
}

EFI_STATUS
EFIAPI
GtsDiagMain (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_LOADED_IMAGE_PROTOCOL       *Li = NULL;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL               *Root;

  gST->ConOut->ClearScreen (gST->ConOut);
  if (!EFI_ERROR (gBS->HandleProtocol (ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Li)) &&
      !EFI_ERROR (gBS->HandleProtocol (Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
      !EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
    Root->Open (Root, &mLog, L"\\gtsdiag.txt",
                EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
    if (mLog != NULL)
      mLog->SetPosition (mLog, 0);
  }
  Log ("GtsDiag: firmware %s rev %x, UEFI %x\n", gST->FirmwareVendor, gST->FirmwareRevision,
       gST->Hdr.Revision);
  LogAcpi ();
  LogMemoryMap ();
  /* No block device access: the bootloader LUNs stay untouched */
  Log ("GtsDiag: done, starting Windows Boot Manager\n");
  if (mLog != NULL)
    mLog->Close (mLog);
  gBS->Stall (2 * 1000 * 1000);
  {
    EFI_DEVICE_PATH_PROTOCOL *Dp = FileDevicePath (Li->DeviceHandle, L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi");
    EFI_HANDLE               Img = NULL;
    EFI_STATUS               St  = gBS->LoadImage (FALSE, ImageHandle, Dp, NULL, 0, &Img);

    AsciiPrint ("LoadImage bootmgfw: %r\n", St);
    if (!EFI_ERROR (St)) {
      HookAll ();
      St = gBS->StartImage (Img, NULL, NULL);
    }
    AsciiPrint ("bootmgfw returned: %r\n", St);
    gBS->Stall (30 * 1000 * 1000);
  }
  return EFI_SUCCESS;
}
