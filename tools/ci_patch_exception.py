#!/usr/bin/env python3
"""Patch edk2 DefaultExceptionHandler (AArch64) so the on-screen exception
message also names the faulting driver. Used by courbetbuild.sh so CI builds
get it without local edits to the edk2 submodule."""
import sys

HELPER = r"""/* COURBET_FAULT_DUMP */
/* Prints the faulting driver on screen in RELEASE builds: the default handler
   only prints ELR via AsciiPrint; the rest goes to DebugLib and is invisible. */
typedef struct {
  UINT32        Size;
  UINT32        Entry;
  UINT32        Hash;
  CONST CHAR8   *Name;
} COURBET_IMG_INFO;

STATIC CONST COURBET_IMG_INFO  mCourbetImgInfo[] = {
  { 0x3000, 0x1084, 0xA4FB0ABE, "AcpiPlatform" },
  { 0x8000, 0x36D4, 0x4CB66E5F, "AcpiTableDxe" },
  { 0xA000, 0x38CC, 0xEDF10F1E, "ArmCpuDxe" },
  { 0x5000, 0x1D98, 0x2B598FAE, "ArmGicDxe" },
  { 0x4000, 0x12B4, 0x1D6B1BA0, "ArmTimerDxe" },
  { 0x15000, 0x1870, 0x95FCE648, "BdsDxe" },
  { 0x4000, 0x17D0, 0x4A751A98, "BootGraphicsResourceTableDxe" },
  { 0x30000, 0x11B04, 0x86EE38C7, "CapsuleRuntimeDxe" },
  { 0xB000, 0x1000, 0xA4BDF565, "ChipInfo" },
  { 0x44000, 0x1000, 0xACFE48DD, "ClockDxe" },
  { 0x8000, 0x1000, 0x0BA1F155, "CmdDbDxe" },
  { 0x5000, 0x24CC, 0x122C7349, "ConPlatformDxe" },
  { 0x8000, 0x4DC8, 0xB548BE30, "ConSplitterDxe" },
  { 0x42000, 0x1000, 0xB2F6A84C, "DALSys" },
  { 0x9000, 0x1000, 0x77A7707F, "DALTLMM" },
  { 0xA000, 0x1000, 0x1ED4EBC0, "DDRInfoDxe" },
  { 0xE000, 0x9460, 0xF15EB745, "DevicePathDxe" },
  { 0x5000, 0x2448, 0x1F7EA3A5, "DiskIoDxe" },
  { 0x12000, 0x2B14, 0x377AAF79, "DisplayEngine" },
  { 0xA000, 0x5C10, 0x18874258, "DriverHealthManagerDxe" },
  { 0x30000, 0x101D0, 0xD1BFA7D2, "EmbeddedMonotonicCounter" },
  { 0x4000, 0x1378, 0xE05F12E6, "EnglishDxe" },
  { 0x3000, 0x10E0, 0xF88857CA, "F11Dxe" },
  { 0x9000, 0x666C, 0x3730F1BB, "Fat" },
  { 0x7000, 0x2D64, 0x0B5FF589, "GraphicsConsoleDxe" },
  { 0x8000, 0x1000, 0x3D55A159, "HWIODxeDriver" },
  { 0x17000, 0x4964, 0x5F3E1430, "HiiDatabase" },
  { 0x3000, 0x15E4, 0x167E3861, "I2cClockDxe" },
  { 0x4000, 0x135C, 0x7762BDDF, "KeypadDeviceDxe" },
  { 0x5000, 0x2670, 0xB38D1CA8, "KeypadDxe" },
  { 0x4000, 0x10D4, 0xD20A778E, "MetronomeDxe" },
  { 0x14000, 0x1000, 0x6C9AF667, "NpaDxe" },
  { 0x7000, 0x3C98, 0x3F4E9A7D, "PartitionDxe" },
  { 0x6000, 0x330C, 0x8858EDD2, "PcdDxe" },
  { 0x9000, 0x1000, 0x826366C7, "PdcDxe" },
  { 0x8000, 0x1000, 0xD49CF8B9, "PlatformInfoDxeDriver" },
  { 0x23000, 0x1000, 0x0859FF3D, "PmicDxe" },
  { 0x30000, 0x104C8, 0xF38FBB81, "RealTimeClock" },
  { 0x40000, 0x1065C, 0x62161829, "ResetSystemRuntimeDxe" },
  { 0x10000, 0x1000, 0x2705E5B0, "RpmhDxe" },
  { 0x40000, 0x10720, 0xA913364A, "RuntimeDxe" },
  { 0xA000, 0x1000, 0x8C31181B, "SPMI" },
  { 0xC000, 0x1000, 0xD6FEE863, "ScmDxe" },
  { 0x9000, 0x43E8, 0x7FFD0CCC, "SecurityStubDxe" },
  { 0x4000, 0x17A8, 0xA755E5E7, "SerialDxe" },
  { 0x15000, 0x29E4, 0x85581A65, "SetupBrowser" },
  { 0xA000, 0x1000, 0x2CF2EC85, "ShmBridgeDxe" },
  { 0x5000, 0x19F4, 0x39432C1D, "SimpleFbDxe" },
  { 0x5000, 0x23E4, 0xF94378B8, "SmbiosDxe" },
  { 0x4000, 0x10F8, 0xBB8CA229, "SmbiosPlatformDxe" },
  { 0x9000, 0x1000, 0x9948EBB3, "SmemDxe" },
  { 0x8000, 0x4E94, 0xEE563B80, "TerminalDxe" },
  { 0x12000, 0x1000, 0xF4AD9BA7, "TzDxe" },
  { 0xBA000, 0x1000, 0xFFD63FA7, "UFSDxe" },
  { 0x13000, 0x1000, 0xC29C3E36, "ULogDxe" },
  { 0x12000, 0x1000, 0xA8C4E334, "UsbBusDxe" },
  { 0xF000, 0x1000, 0xC3B774BD, "UsbConfigDxe" },
  { 0x7000, 0x1000, 0x3745B1AA, "UsbInitDxe" },
  { 0xA000, 0x5EE8, 0x123F8B94, "UsbKbDxe" },
  { 0x6000, 0x3880, 0x228CC479, "UsbMassStorageDxe" },
  { 0xD000, 0x1000, 0x3E30CE3D, "UsbMsdDxe" },
  { 0x9000, 0x1000, 0x64187AD8, "UsbPwrCtrlDxe" },
  { 0x1A000, 0x1000, 0x7016D4BF, "UsbfnDwc3Dxe" },
  { 0x40000, 0x1594C, 0x63B546DB, "VariableRuntimeDxe" },
  { 0x5000, 0x1D14, 0x8B84DE01, "VirtualKeyboardDxe" },
  { 0x4000, 0x1130, 0x445F69F9, "WatchdogTimer" },
  { 0x3000, 0x11A0, 0x949BBAB1, "WdtKillerDxe" },
  { 0x16000, 0x1000, 0x59A0669E, "XhciDxe" },
  { 0x9000, 0x1000, 0x765F3723, "XhciPciEmulation" },
};

STATIC UINT32 CourbetFnv32 (IN CONST UINT8 *Data, IN UINTN Len)
{
  UINT32 Hash = 0x811C9DC5;
  while (Len-- > 0) {
    Hash ^= *Data++;
    Hash *= 0x01000193;
  }
  return Hash;
}

STATIC CONST CHAR8 *CourbetImageName (IN UINTN Address, OUT UINTN *Base, OUT UINTN *Offset)
{
  UINTN ImageBase = 0, ImageSize = 0, End;
  CONST UINT8 *Img;
  UINT32 Lfanew, Sections, OptSize, Entry, SizeOfImage, Hash;
  UINTN I;
  CONST CHAR8 *Name = NULL;
  UINTN Fallback = 0;

  *Base = 0; *Offset = 0;
  GetImageName (Address, &ImageBase, &ImageSize);
  if ((ImageBase == 0) || (Address < ImageBase)) return NULL;
  Img = (CONST UINT8 *)ImageBase;
  Lfanew = *(CONST UINT32 *)(Img + 0x3C);
  if ((Lfanew == 0) || (Lfanew > 0x400)) return NULL;
  Sections = *(CONST UINT16 *)(Img + Lfanew + 6);
  OptSize  = *(CONST UINT16 *)(Img + Lfanew + 20);
  Entry = *(CONST UINT32 *)(Img + Lfanew + 24 + 0x10);
  SizeOfImage = *(CONST UINT32 *)(Img + Lfanew + 24 + 0x38);
  End = (UINTN)Lfanew + 24 + OptSize + 40 * (UINTN)Sections;
  if (End > 0x10000) End = 0x10000;
  Hash = CourbetFnv32 (Img, End);
  for (I = 0; I < sizeof (mCourbetImgInfo) / sizeof (mCourbetImgInfo[0]); I++) {
    if ((mCourbetImgInfo[I].Size == SizeOfImage) && (mCourbetImgInfo[I].Entry == Entry)) {
      if (mCourbetImgInfo[I].Hash == Hash) { Name = mCourbetImgInfo[I].Name; break; }
      if (Fallback == 0) Fallback = I + 1;
    }
  }
  if ((Name == NULL) && (Fallback != 0)) Name = mCourbetImgInfo[Fallback - 1].Name;
  *Base = ImageBase;
  *Offset = Address - ImageBase;
  return Name;
}

STATIC VOID CourbetDumpFault (IN EFI_SYSTEM_CONTEXT SystemContext)
{
  EFI_SYSTEM_CONTEXT_AARCH64 *Ctx;
  UINTN Base, Offset, Fp, Next, Ret, I;
  CONST CHAR8 *Name;

  if (gST->ConOut == NULL) return;
  Ctx = SystemContext.SystemContextAArch64;
  AsciiPrint ("\r\n-- COURBET FAULT DUMP v1 --\r\n");
  AsciiPrint ("ELR 0x%016lx ESR 0x%08lx FAR 0x%016lx\r\n", (UINT64)Ctx->ELR, (UINT64)Ctx->ESR, (UINT64)Ctx->FAR);
  Name = CourbetImageName ((UINTN)Ctx->ELR, &Base, &Offset);
  AsciiPrint ("PC  %a + 0x%04lx  (0x%016lx)\r\n", Name != NULL ? Name : "unknown", (UINT64)Offset, (UINT64)Ctx->ELR);
  Name = CourbetImageName ((UINTN)Ctx->LR, &Base, &Offset);
  AsciiPrint ("LR  %a + 0x%04lx  (0x%016lx)\r\n", Name != NULL ? Name : "unknown", (UINT64)Offset, (UINT64)Ctx->LR);
  Fp = (UINTN)Ctx->FP;
  for (I = 0; I < 8; I++) {
    if ((Fp == 0) || ((Fp & 7) != 0) || (Fp < 0x80000000) || (Fp > 0x300000000)) break;
    Next = ((CONST UINTN *)Fp)[0];
    Ret  = ((CONST UINTN *)Fp)[1];
    if ((Ret < 0x80000000) || (Ret > 0x300000000)) break;
    Name = CourbetImageName (Ret, &Base, &Offset);
    AsciiPrint ("S%d  %a + 0x%04lx  (0x%016lx)\r\n", (INT32)I, Name != NULL ? Name : "unknown", (UINT64)Offset, (UINT64)Ret);
    if ((Next <= Fp) || ((Next - Fp) > 0x40000)) break;
    Fp = Next;
  }
  AsciiPrint ("X0 0x%016lx  X1 0x%016lx  SP 0x%016lx\r\n", (UINT64)Ctx->X0, (UINT64)Ctx->X1, (UINT64)Ctx->SP);
}

"""

ANCHOR_HELPERS = "/**\n  This is the default action to take on an unexpected exception"
ANCHOR_CALL = "  if (gST->ConOut != NULL) {\n    AsciiPrint (Buffer);\n  }\n"

def main():
    if len(sys.argv) != 2:
        print("usage: ci_patch_exception.py <DefaultExceptionHandler.c>")
        return 2
    path = sys.argv[1]
    raw = open(path, "rb").read()
    crlf = b"\r\n" in raw
    text = raw.decode("utf-8").replace("\r\n", "\n")
    if "COURBET_FAULT_DUMP" in text:
        print("already patched:", path)
        return 0
    helper = HELPER.replace("\r\n", "\n")
    if text.count(ANCHOR_HELPERS) != 1:
        print("helper anchor count:", text.count(ANCHOR_HELPERS))
        return 1
    if text.count(ANCHOR_CALL) != 1:
        print("call anchor count:", text.count(ANCHOR_CALL))
        return 1
    text = text.replace(ANCHOR_HELPERS, helper + ANCHOR_HELPERS, 1)
    text = text.replace(ANCHOR_CALL, ANCHOR_CALL + "\n  CourbetDumpFault (SystemContext);\n", 1)
    out = text.replace("\n", "\r\n") if crlf else text
    open(path, "wb").write(out.encode("utf-8"))
    print("patched:", path)
    return 0

if __name__ == "__main__":
    sys.exit(main())
