#!/usr/bin/env python3
"""Add a compact fault dump to edk2's AArch64 exception message."""

import sys

MARKER = "COURBET_FAULT_DUMP_V2"


def main():
    if len(sys.argv) != 2:
        print("usage: ci_patch_exception.py <DefaultExceptionHandler.c>")
        return 2

    path = sys.argv[1]
    raw = open(path, "rb").read()
    crlf = b"\r\n" in raw
    text = raw.decode("utf-8").replace("\r\n", "\n")

    if MARKER in text:
        print("already patched:", path)
        return 0

    old_buffer = "  CHAR8  Buffer[100];"
    if text.count(old_buffer) != 1:
        print("buffer declaration not found")
        return 1
    text = text.replace(old_buffer, "  CHAR8  Buffer[512];", 1)

    old_print = (
        '  CharCount = AsciiSPrint (Buffer, sizeof (Buffer), '
        '"\\n\\n%a Exception at 0x%016lx\\n", '
        'gExceptionTypeString[ExceptionType], '
        'SystemContext.SystemContextAArch64->ELR);'
    )
    new_print = '''  /* COURBET_FAULT_DUMP_V2: keep the whole diagnostic in one output call. */
  CharCount = AsciiSPrint (
                 Buffer,
                 sizeof (Buffer),
                 "\\n\\n%a Exception at 0x%016lx\\n"
                 "ELR=0x%016lx ESR=0x%016lx FAR=0x%016lx\\n"
                 "LR=0x%016lx FP=0x%016lx SP=0x%016lx\\n"
                 "X0=0x%016lx X1=0x%016lx SPSR=0x%016lx\\n",
                 gExceptionTypeString[ExceptionType],
                 SystemContext.SystemContextAArch64->ELR,
                 SystemContext.SystemContextAArch64->ELR,
                 SystemContext.SystemContextAArch64->ESR,
                 SystemContext.SystemContextAArch64->FAR,
                 SystemContext.SystemContextAArch64->LR,
                 SystemContext.SystemContextAArch64->FP,
                 SystemContext.SystemContextAArch64->SP,
                 SystemContext.SystemContextAArch64->X0,
                 SystemContext.SystemContextAArch64->X1,
                 SystemContext.SystemContextAArch64->SPSR);'''
    if text.count(old_print) != 1:
        print("exception print statement not found")
        return 1
    text = text.replace(old_print, new_print, 1)

    # Keep the operation harmless if a previously patched local source is used.
    text = text.replace("\n  CourbetDumpFault (SystemContext);\n", "\n")

    out = text.replace("\n", "\r\n") if crlf else text
    open(path, "wb").write(out.encode("utf-8"))
    print("patched:", path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
