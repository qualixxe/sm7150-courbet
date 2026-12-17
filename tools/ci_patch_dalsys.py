#!/usr/bin/env python3
"""Keep Courbet's Qualcomm DALSys DXE image below 4 GiB."""

import sys
from pathlib import Path


HELPER = """// COURBET_DALSYS_LOW_MEMORY
// DALSys stores an address into its relocated property table in 32 bits.
STATIC
BOOLEAN
CourbetIsDalSys (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *FilePath
  )
{
  STATIC CONST EFI_GUID  mDalSysFileGuid = {
    0x8e9bd160, 0xb184, 0x11df, { 0x94, 0xe2, 0x08, 0x00, 0x20, 0x0c, 0x9a, 0x66 }
  };
  EFI_GUID  FileGuid;
  EFI_GUID  *NameGuid;

  if ((FilePath == NULL) ||
      (DevicePathNodeLength (FilePath) != sizeof (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH)))
  {
    return FALSE;
  }

  NameGuid = EfiGetNameGuidFromFwVolDevicePathNode ((CONST MEDIA_FW_VOL_FILEPATH_DEVICE_PATH *)FilePath);
  if (NameGuid == NULL) {
    return FALSE;
  }

  CopyMem (&FileGuid, NameGuid, sizeof (FileGuid));
  return CompareGuid (&FileGuid, &mDalSysFileGuid);
}

"""

ALLOCATION = """    if (CourbetIsDalSys (Image->Info.FilePath) && !Image->ImageContext.RelocationsStripped) {
      Image->ImageContext.ImageAddress = MAX_UINT32;
      Status = CoreAllocatePages (
                 AllocateMaxAddress,
                 (EFI_MEMORY_TYPE)(Image->ImageContext.ImageCodeMemoryType),
                 Image->NumberOfPages,
                 &Image->ImageContext.ImageAddress
                 );
    } else if (PcdGet64 (PcdLoadModuleAtFixAddressEnable) != 0 ) {
"""


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: ci_patch_dalsys.py <Dxe/Image/Image.c>")

    path = Path(sys.argv[1])
    raw = path.read_bytes()
    if b"COURBET_DALSYS_LOW_MEMORY" in raw:
        return

    text = raw.decode("utf-8").replace("\r\n", "\n")
    globals_anchor = '#include "Image.h"\n\n'
    allocation_anchor = "    if (PcdGet64 (PcdLoadModuleAtFixAddressEnable) != 0 ) {\n"
    if text.count(globals_anchor) != 1 or text.count(allocation_anchor) != 1:
        raise SystemExit(f"{path}: unsupported DXE image loader source")

    text = text.replace(globals_anchor, globals_anchor + HELPER, 1)
    text = text.replace(allocation_anchor, ALLOCATION, 1)
    if b"\r\n" in raw:
        text = text.replace("\n", "\r\n")
    path.write_bytes(text.encode("utf-8"))


if __name__ == "__main__":
    main()
