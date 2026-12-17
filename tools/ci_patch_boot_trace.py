#!/usr/bin/env python3
"""Make Courbet's boot progress visible in RELEASE images."""

import sys
from pathlib import Path


def patch(path, replacements):
    raw = path.read_bytes()
    text = raw.decode("utf-8").replace("\r\n", "\n")
    if all(replacement in text for _, replacement in replacements):
        return

    for anchor, replacement in replacements:
        if text.count(anchor) != 1:
            raise SystemExit(f"{path}: expected exactly one occurrence of {anchor!r}")
        text = text.replace(anchor, replacement, 1)

    if b"\r\n" in raw:
        text = text.replace("\n", "\r\n")
    path.write_bytes(text.encode("utf-8"))


def prepi_marker(line, label):
    return (
        line,
        f'  CharCount = AsciiSPrint (Buffer, sizeof (Buffer), "COURBET BOOT TRACE: {label}\\n");\n'
        '  SerialPortWrite ((UINT8 *)Buffer, CharCount);\n'
        + line,
    )


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: ci_patch_boot_trace.py <edk2 directory>")

    edk2 = Path(sys.argv[1])
    patch(edk2 / "ArmPlatformPkg/PrePi/PrePi.c", [
        prepi_marker("  Status = MemoryPeim (UefiMemoryBase, FixedPcdGet32 (PcdSystemMemoryUefiRegionSize));",
                     "memory init"),
        prepi_marker("  Status = DecompressFirstFv ();", "decompress FV"),
        prepi_marker("  Status = LoadDxeCoreFromFv (NULL, 0);", "load DXE core"),
    ])
    patch(edk2 / "MdeModulePkg/Core/Dxe/DxeMain/DxeMain.c", [
        ("  CoreDispatcher ();", '  DebugPrint (DEBUG_ERROR, "COURBET BOOT TRACE: dispatch DXE\\n");\n'
         "  CoreDispatcher ();"),
        ("  gBds->Entry (gBds);", '  DebugPrint (DEBUG_ERROR, "COURBET BOOT TRACE: enter BDS\\n");\n'
         "  gBds->Entry (gBds);"),
    ])
    patch(edk2 / "MdeModulePkg/Core/Dxe/Dispatcher/Dispatcher.c", [
        ('        DEBUG ((DEBUG_INFO, "Loading driver %g\\n", &DriverEntry->FileName));',
         '        DebugPrint (DEBUG_ERROR, "LOAD %08x\\n", DriverEntry->FileName.Data1);'),
        ("        Status = CoreStartImage (DriverEntry->ImageHandle, NULL, NULL);",
         '        DebugPrint (DEBUG_ERROR, "START %08x\\n", DriverEntry->FileName.Data1);\n'
         '        Status = CoreStartImage (DriverEntry->ImageHandle, NULL, NULL);\n'
         '        DebugPrint (DEBUG_ERROR, "RETURN %08x %r\\n", DriverEntry->FileName.Data1, Status);'),
    ])


if __name__ == "__main__":
    main()
