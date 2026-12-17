/** @file
  Implementation for PlatformBootManagerLib library class interfaces.

  Copyright (C) 2015-2016, Red Hat, Inc.
  Copyright (c) 2014, ARM Ltd. All rights reserved.
  Copyright (c) 2004 - 2016, Intel Corporation. All rights reserved.
  Copyright (c) 2016, Linaro Ltd. All rights reserved.
  Copyright (c), 2017, Andrei Warkentin <andrey.warkentin@gmail.com>

  This program and the accompanying materials are licensed and made available
  under the terms and conditions of the BSD License which accompanies this
  distribution. The full text of the license may be found at
  http://opensource.org/licenses/bsd-license.php

  THE PROGRAM IS DISTRIBUTED UNDER THE BSD LICENSE ON AN "AS IS" BASIS, WITHOUT
  WARRANTIES OR REPRESENTATIONS OF ANY KIND, EITHER EXPRESS OR IMPLIED.

**/

#include <Library/BootLogoLib.h>
#include <Library/CapsuleLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/HobLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/UefiLib.h>
#include <Library/PrintLib.h>
#include <Library/IoLib.h>
#include <Library/BaseMemoryLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/EFIUsbMsd.h>
#include <Protocol/KeypadDevice.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/EsrtManagement.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/LoadedImage.h>
#include <Guid/EventGroup.h>
#include <Guid/TtyTerm.h>
#include <Configuration/BootDevices.h>

#include "PlatformBm.h"

#define DP_NODE_LEN(Type) { (UINT8)sizeof (Type), (UINT8)(sizeof (Type) >> 8) }
#define PLATFORM_USB_WAIT_SECONDS 60

#pragma pack (1)
typedef struct {
  VENDOR_DEVICE_PATH         SerialDxe;
  UART_DEVICE_PATH           Uart;
  VENDOR_DEFINED_DEVICE_PATH TermType;
  EFI_DEVICE_PATH_PROTOCOL   End;
} PLATFORM_SERIAL_CONSOLE;
#pragma pack ()

typedef struct {
  VENDOR_DEVICE_PATH            Custom;
  USB_DEVICE_PATH               Hub;
  USB_DEVICE_PATH               Dev;
  EFI_DEVICE_PATH_PROTOCOL      EndDevicePath;
} PLATFORM_USB_DEV;

#define DW_USB_DXE_FILE_GUID { \
          0x4bf1704c, 0x03f4, 0x46d5, \
          { 0xbc, 0xa6, 0x82, 0xfa, 0x58, 0x0b, 0xad, 0xfd } \
          }

STATIC PLATFORM_USB_DEV mUsbHubPort = {
  //
  // VENDOR_DEVICE_PATH DwUsbHostDxe
  //
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, DP_NODE_LEN (VENDOR_DEVICE_PATH) },
    DW_USB_DXE_FILE_GUID
  },

  //
  // USB_DEVICE_PATH Hub
  //
  {
    { MESSAGING_DEVICE_PATH, MSG_USB_DP, DP_NODE_LEN (USB_DEVICE_PATH) },
    0, 0
  },

  //
  // USB_DEVICE_PATH Dev
  //
  {
    { MESSAGING_DEVICE_PATH, MSG_USB_DP, DP_NODE_LEN (USB_DEVICE_PATH) },
    1, 0
  },

  //
  // EFI_DEVICE_PATH_PROTOCOL End
  //
  {
    END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE,
    DP_NODE_LEN (EFI_DEVICE_PATH_PROTOCOL)
  }
};

#define SERIAL_DXE_FILE_GUID { \
          0xD3987D4B, 0x971A, 0x435F, \
          { 0x8C, 0xAF, 0x49, 0x67, 0xEB, 0x62, 0x72, 0x41 } \
          }

STATIC PLATFORM_SERIAL_CONSOLE mSerialConsole = {
  //
  // VENDOR_DEVICE_PATH SerialDxe
  //
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, DP_NODE_LEN (VENDOR_DEVICE_PATH) },
    SERIAL_DXE_FILE_GUID
  },

  //
  // UART_DEVICE_PATH Uart
  //
  {
    { MESSAGING_DEVICE_PATH, MSG_UART_DP, DP_NODE_LEN (UART_DEVICE_PATH) },
    0,                                      // Reserved
    FixedPcdGet64 (PcdUartDefaultBaudRate), // BaudRate
    FixedPcdGet8 (PcdUartDefaultDataBits),  // DataBits
    FixedPcdGet8 (PcdUartDefaultParity),    // Parity
    FixedPcdGet8 (PcdUartDefaultStopBits)   // StopBits
  },

  //
  // VENDOR_DEFINED_DEVICE_PATH TermType
  //
  {
    {
      MESSAGING_DEVICE_PATH, MSG_VENDOR_DP,
      DP_NODE_LEN (VENDOR_DEFINED_DEVICE_PATH)
    }
    //
    // Guid to be filled in dynamically
    //
  },

  //
  // EFI_DEVICE_PATH_PROTOCOL End
  //
  {
    END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE,
    DP_NODE_LEN (EFI_DEVICE_PATH_PROTOCOL)
  }
};


#pragma pack (1)
typedef struct {
  USB_CLASS_DEVICE_PATH    Keyboard;
  EFI_DEVICE_PATH_PROTOCOL End;
} PLATFORM_USB_KEYBOARD;
#pragma pack ()

STATIC PLATFORM_USB_KEYBOARD mUsbKeyboard = {
  //
  // USB_CLASS_DEVICE_PATH Keyboard
  //
  {
    {
      MESSAGING_DEVICE_PATH, MSG_USB_CLASS_DP,
      DP_NODE_LEN (USB_CLASS_DEVICE_PATH)
    },
    0xFFFF, // VendorId: any
    0xFFFF, // ProductId: any
    3,      // DeviceClass: HID
    1,      // DeviceSubClass: boot
    1       // DeviceProtocol: keyboard
  },

  //
  // EFI_DEVICE_PATH_PROTOCOL End
  //
  {
    END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE,
    DP_NODE_LEN (EFI_DEVICE_PATH_PROTOCOL)
  }
};


/**
  Check if the handle satisfies a particular condition.

  @param[in] Handle      The handle to check.
  @param[in] ReportText  A caller-allocated string passed in for reporting
                         purposes. It must never be NULL.

  @retval TRUE   The condition is satisfied.
  @retval FALSE  Otherwise. This includes the case when the condition could not
                 be fully evaluated due to an error.
**/
typedef
BOOLEAN
(EFIAPI *FILTER_FUNCTION) (
  IN EFI_HANDLE   Handle,
  IN CONST CHAR16 *ReportText
  );


/**
  Process a handle.

  @param[in] Handle      The handle to process.
  @param[in] ReportText  A caller-allocated string passed in for reporting
                         purposes. It must never be NULL.
**/
typedef
VOID
(EFIAPI *CALLBACK_FUNCTION)  (
  IN EFI_HANDLE   Handle,
  IN CONST CHAR16 *ReportText
  );

/**
  Locate all handles that carry the specified protocol, filter them with a
  callback function, and pass each handle that passes the filter to another
  callback.

  @param[in] ProtocolGuid  The protocol to look for.

  @param[in] Filter        The filter function to pass each handle to. If this
                           parameter is NULL, then all handles are processed.

  @param[in] Process       The callback function to pass each handle to that
                           clears the filter.
**/
STATIC
VOID
FilterAndProcess (
  IN EFI_GUID          *ProtocolGuid,
  IN FILTER_FUNCTION   Filter         OPTIONAL,
  IN CALLBACK_FUNCTION Process
  )
{
  EFI_STATUS Status;
  EFI_HANDLE *Handles;
  UINTN      NoHandles;
  UINTN      Idx;

  Status = gBS->LocateHandleBuffer (ByProtocol, ProtocolGuid,
                  NULL /* SearchKey */, &NoHandles, &Handles);
  if (EFI_ERROR (Status)) {
    //
    // This is not an error, just an informative condition.
    //
    DEBUG ((EFI_D_VERBOSE, "%a: %g: %r\n", __FUNCTION__, ProtocolGuid,
      Status));
    return;
  }

  ASSERT (NoHandles > 0);
  for (Idx = 0; Idx < NoHandles; ++Idx) {
    CHAR16        *DevicePathText;
    STATIC CHAR16 Fallback[] = L"<device path unavailable>";

    //
    // The ConvertDevicePathToText() function handles NULL input transparently.
    //
    DevicePathText = ConvertDevicePathToText (
                       DevicePathFromHandle (Handles[Idx]),
                       FALSE, // DisplayOnly
                       FALSE  // AllowShortcuts
                       );
    if (DevicePathText == NULL) {
      DevicePathText = Fallback;
    }

    if (Filter == NULL || Filter (Handles[Idx], DevicePathText)) {
      Process (Handles[Idx], DevicePathText);
    }

    if (DevicePathText != Fallback) {
      FreePool (DevicePathText);
    }
  }
  gBS->FreePool (Handles);
}

/**
  This CALLBACK_FUNCTION retrieves the EFI_DEVICE_PATH_PROTOCOL from the
  handle, and adds it to ConOut and ErrOut.
**/
STATIC
VOID
EFIAPI
AddOutput (
  IN EFI_HANDLE   Handle,
  IN CONST CHAR16 *ReportText
  )
{
  EFI_STATUS               Status;
  EFI_DEVICE_PATH_PROTOCOL *DevicePath;

  DevicePath = DevicePathFromHandle (Handle);
  if (DevicePath == NULL) {
    DEBUG ((EFI_D_ERROR, "%a: %s: handle %p: device path not found\n",
      __FUNCTION__, ReportText, Handle));
    return;
  }

  Status = EfiBootManagerUpdateConsoleVariable (ConOut, DevicePath, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: %s: adding to ConOut: %r\n", __FUNCTION__,
      ReportText, Status));
    return;
  }

  Status = EfiBootManagerUpdateConsoleVariable (ErrOut, DevicePath, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: %s: adding to ErrOut: %r\n", __FUNCTION__,
      ReportText, Status));
    return;
  }

  DEBUG ((EFI_D_VERBOSE, "%a: %s: added to ConOut and ErrOut\n", __FUNCTION__,
    ReportText));
}

STATIC
VOID
EFIAPI
AddInput (
  IN EFI_HANDLE   Handle,
  IN CONST CHAR16 *ReportText
  )
{
  EFI_STATUS               Status;
  EFI_DEVICE_PATH_PROTOCOL *DevicePath;

  DevicePath = DevicePathFromHandle (Handle);
  if (DevicePath == NULL) {
    DEBUG ((EFI_D_ERROR, "%a: %s: handle %p: device path not found\n",
      __FUNCTION__, ReportText, Handle));
    return;
  }

  Status = EfiBootManagerUpdateConsoleVariable (ConIn, DevicePath, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: %s: adding to ConIn: %r\n", __FUNCTION__,
      ReportText, Status));
    return;
  }

  DEBUG ((EFI_D_VERBOSE, "%a: %s: added to ConOut and ErrOut\n", __FUNCTION__,
    ReportText));
}

STATIC
INTN
PlatformRegisterBootOption (
  EFI_DEVICE_PATH_PROTOCOL *DevicePath,
  CHAR16                   *Description,
  UINT32                   Attributes
  )
{
  EFI_STATUS                        Status;
  INTN                              OptionIndex;
  EFI_BOOT_MANAGER_LOAD_OPTION      NewOption;
  EFI_BOOT_MANAGER_LOAD_OPTION      *BootOptions;
  UINTN                             BootOptionCount;

  Status = EfiBootManagerInitializeLoadOption (
             &NewOption,
             LoadOptionNumberUnassigned,
             LoadOptionTypeBoot,
             Attributes,
             Description,
             DevicePath,
             NULL,
             0
             );
  ASSERT_EFI_ERROR (Status);

  BootOptions = EfiBootManagerGetLoadOptions (
                  &BootOptionCount, LoadOptionTypeBoot
                  );

  OptionIndex = EfiBootManagerFindLoadOption (
                  &NewOption, BootOptions, BootOptionCount
                  );

  if (OptionIndex == -1) {
    Status = EfiBootManagerAddLoadOptionVariable (&NewOption, MAX_UINTN);
    ASSERT_EFI_ERROR (Status);
    OptionIndex = BootOptionCount;
  }

  EfiBootManagerFreeLoadOption (&NewOption);
  EfiBootManagerFreeLoadOptions (BootOptions, BootOptionCount);

  return OptionIndex;
}

STATIC
INTN
PlatformRegisterFvBootOption (
  CONST EFI_GUID                   *FileGuid,
  CHAR16                           *Description,
  UINT32                           Attributes
  )
{
  EFI_STATUS                        Status;
  MEDIA_FW_VOL_FILEPATH_DEVICE_PATH FileNode;
  EFI_LOADED_IMAGE_PROTOCOL         *LoadedImage;
  EFI_DEVICE_PATH_PROTOCOL          *DevicePath;
  INTN OptionIndex;

  Status = gBS->HandleProtocol (
                  gImageHandle,
                  &gEfiLoadedImageProtocolGuid,
                  (VOID **) &LoadedImage
                  );
  ASSERT_EFI_ERROR (Status);

  EfiInitializeFwVolDevicepathNode (&FileNode, FileGuid);
  DevicePath = DevicePathFromHandle (LoadedImage->DeviceHandle);
  ASSERT (DevicePath != NULL);
  DevicePath = AppendDevicePathNode (
                 DevicePath,
                 (EFI_DEVICE_PATH_PROTOCOL *) &FileNode
                 );
  ASSERT (DevicePath != NULL);

  OptionIndex = PlatformRegisterBootOption (DevicePath,
                                            Description,
                                            Attributes);
  FreePool (DevicePath);

  return OptionIndex;
}


STATIC
BOOLEAN
PlatformBootOptionUsesUsb (
  IN EFI_BOOT_MANAGER_LOAD_OPTION  *Option
  )
{
  EFI_DEVICE_PATH_PROTOCOL  *Node;

  if ((Option == NULL) || (Option->FilePath == NULL)) {
    return FALSE;
  }

  for (Node = Option->FilePath; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
    if ((DevicePathType (Node) == MESSAGING_DEVICE_PATH) &&
        ((DevicePathSubType (Node) == MSG_USB_DP) ||
         (DevicePathSubType (Node) == MSG_USB_CLASS_DP)))
    {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC KEYPAD_DEVICE_PROTOCOL  *mPlatformKeypadDevice;
STATIC UINT16                   mPlatformKeyScanCode;

STATIC
VOID
EFIAPI
PlatformCaptureKey (
  IN KEYPAD_RETURN_API  *This,
  IN EFI_KEY_DATA       *KeyData
  )
{
  if (KeyData != NULL) {
    mPlatformKeyScanCode = KeyData->Key.ScanCode;
  }
}

STATIC
VOID
PlatformInitKeypad (
  VOID
  )
{
  EFI_HANDLE                  *Handles;
  UINTN                       HandleCount;
  UINTN                       Index;
  EFI_STATUS                  Status;

  if (mPlatformKeypadDevice != NULL) {
    return;
  }

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEFIDroidKeypadDeviceProtocolGuid,
                  NULL,
                  &HandleCount,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    return;
  }

  for (Index = 0; Index < HandleCount; Index++) {
    Status = gBS->HandleProtocol (
                    Handles[Index],
                    &gEFIDroidKeypadDeviceProtocolGuid,
                    (VOID **)&mPlatformKeypadDevice
                    );
    if (!EFI_ERROR (Status)) {
      break;
    }
    mPlatformKeypadDevice = NULL;
  }
  gBS->FreePool (Handles);
}

STATIC
UINT16
PlatformPollKeypad (
  VOID
  )
{
  KEYPAD_RETURN_API  ReturnApi;

  PlatformInitKeypad ();
  mPlatformKeyScanCode = SCAN_NULL;
  if (mPlatformKeypadDevice == NULL) {
    return SCAN_NULL;
  }

  ReturnApi.PushEfikeyBufTail = PlatformCaptureKey;
  mPlatformKeypadDevice->GetKeys (mPlatformKeypadDevice, &ReturnApi, 0);
  return mPlatformKeyScanCode;
}

//
// Diagnostico na tela (sem UART): mostra os canais SPMI encontrados e os
// valores crus de PON RT_STS (0x810), GPIO2 RT_STS (0xc110) e EN_CTL (0xc146).
//
#define PLAT_DBG_ARB_CORE     0x0C440000
#define PLAT_DBG_ARB_OBSRVR   0x0E600000
#define PLAT_DBG_ARB_CNFG     0x0C40A000
STATIC INT32 mDbgPonCh  = -2;
STATIC INT32 mDbgGpioCh = -2;

STATIC
INT32
PlatformDbgFindChannel (
  IN UINT8  Usid,
  IN UINT8  Pid
  )
{
  UINT32  MaxCh;
  UINT32  i;
  INT32   FirstMatch = -1;

  MaxCh = MmioRead32 (PLAT_DBG_ARB_CORE + 0x04) & 0x7FF;
  if (MaxCh > 512) {
    MaxCh = 512;
  }
  for (i = 0; i < MaxCh; i++) {
    UINT32  Periph = MmioRead32 (PLAT_DBG_ARB_CORE + 0x900 + (i * 4));
    if ((((Periph >> 16) & 0x0F) == Usid) && (((Periph >> 8) & 0xFF) == Pid)) {
      UINT32  Owner = MmioRead32 (PLAT_DBG_ARB_CNFG + 0x700 + (i * 4)) & 0x7;
      if (Owner == 0) {
        return (INT32)i;
      }
      if (FirstMatch < 0) {
        FirstMatch = (INT32)i;
      }
    }
  }
  return FirstMatch;
}

STATIC
UINT32
PlatformDbgRead8 (
  IN INT32  Channel,
  IN UINT8  Offset
  )
{
  UINTN   Base;
  UINT32  Cmd;
  UINT32  Status;
  UINTN   Timeout;

  if (Channel < 0) {
    return 0xFFFFFFFF;
  }
  Base = PLAT_DBG_ARB_OBSRVR + ((UINTN)Channel * 0x80);
  Cmd  = (0x01u << 27) | ((UINT32)Offset << 4) | 1;
  MmioWrite32 (Base + 0x04, 0);
  MmioWrite32 (Base + 0x00, Cmd);
  Status  = 0;
  Timeout = 1000000;
  while ((Status == 0) && (Timeout-- > 0)) {
    Status = MmioRead32 (Base + 0x08);
  }
  if (Status != 1) {
    return 0xFFFFFFFF;
  }
  return MmioRead32 (Base + 0x18) & 0xFF;
}

STATIC
VOID
PlatformBootMenuDraw (
  IN BOOLEAN  SelectUsb,
  IN BOOLEAN  HaveUsb,
  IN BOOLEAN  HaveUfs,
  IN UINTN    Remaining
  )
{
  if (gST->ConOut == NULL) {
    return;
  }

  gST->ConOut->ClearScreen (gST->ConOut);
  gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK);
  gST->ConOut->OutputString (gST->ConOut,
    L"+--------------------------------------------------+\r\n");
  gST->ConOut->SetAttribute (gST->ConOut, EFI_YELLOW | EFI_BACKGROUND_BLACK);
  gST->ConOut->OutputString (gST->ConOut,
    L"|                 COURBET UEFI                    |\r\n");
  gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK);
  gST->ConOut->OutputString (gST->ConOut,
    L"+--------------------------------------------------+\r\n\r\n");
  gST->ConOut->OutputString (gST->ConOut,
    L"  Select where to boot. No flashing or formatting.\r\n\r\n");

  if (SelectUsb) {
    gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLUE);
  }
  gST->ConOut->OutputString (gST->ConOut,
    HaveUsb ? L"  > [1]  USB / OTG       [detected]             \r\n"
            : L"    [1]  USB / OTG       [waiting for OTG]      \r\n");
  gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK);
  gST->ConOut->OutputString (gST->ConOut, L"\r\n");

  if (!SelectUsb) {
    gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLUE);
  }
  gST->ConOut->OutputString (gST->ConOut,
    HaveUfs ? L"  > [2]  Internal UFS     [super]               \r\n"
            : L"    [2]  Internal UFS     [not detected]        \r\n");
  gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK);
  gST->ConOut->OutputString (gST->ConOut,
    L"\r\n  Volume Up/Down: select     Power: boot\r\n"
    L"  Keyboard arrows/1/2 + Enter also work\r\n\r\n");
  Print (L"  Automatic choice in %u seconds...\r\n", Remaining);

  if (mDbgPonCh == -2) {
    mDbgPonCh  = PlatformDbgFindChannel (0, 0x08);
    mDbgGpioCh = PlatformDbgFindChannel (4, 0xC1);
  }
  Print (
    L"  [dbg] PON ch=%d rt=0x%02x | GPIO ch=%d rt=0x%02x en=0x%02x\r\n",
    (INT32)mDbgPonCh,
    PlatformDbgRead8 (mDbgPonCh, 0x10),
    (INT32)mDbgGpioCh,
    PlatformDbgRead8 (mDbgGpioCh, 0x10),
    PlatformDbgRead8 (mDbgGpioCh, 0x46)
    );
}

//
// Auto-start USB mass storage.  UsbMsdDxe exposes raw BlockIo devices as
// SCSI LUNs.  The phone's UFS LU0 carries the GPT with the ESP and the
// Windows partition, so that is the first (and usually only) LUN we expose.
//
STATIC EFI_GUID mUfsLu0Guid = {
  0x860845C1, 0xBE09, 0x4355, { 0x8B, 0xC1, 0x30, 0xD6, 0x4F, 0xF8, 0xE6, 0x3A }
};
STATIC EFI_GUID mUfsLu4Guid = {
  0xD33F1985, 0xF107, 0x4A85, { 0xBE, 0x38, 0x68, 0xDC, 0x7A, 0xD3, 0x2C, 0xEA }
};

typedef struct {
  VENDOR_DEVICE_PATH       VendorDevicePath;
  EFI_DEVICE_PATH_PROTOCOL EndDevicePath;
} PLATFORM_STORAGE_DEVICE_PATH;

STATIC
BOOLEAN
PlatformWindowsBootPresent (
  VOID
  )
{
  EFI_STATUS                       Status;
  EFI_HANDLE                      *Handles;
  UINTN                            HandleCount;
  UINTN                            Index;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL               *Root;
  EFI_FILE_PROTOCOL               *File;
  BOOLEAN                          Found;

  Found = FALSE;
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiSimpleFileSystemProtocolGuid,
                  NULL,
                  &HandleCount,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  for (Index = 0; Index < HandleCount && !Found; Index++) {
    Status = gBS->HandleProtocol (
                    Handles[Index],
                    &gEfiSimpleFileSystemProtocolGuid,
                    (VOID **)&Fs
                    );
    if (EFI_ERROR (Status) || (Fs == NULL)) {
      continue;
    }
    Status = Fs->OpenVolume (Fs, &Root);
    if (EFI_ERROR (Status) || (Root == NULL)) {
      continue;
    }
    Status = Root->Open (
                     Root,
                     &File,
                     L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi",
                     EFI_FILE_MODE_READ,
                     0
                     );
    if (!EFI_ERROR (Status) && (File != NULL)) {
      Found = TRUE;
      File->Close (File);
    }
    Root->Close (Root);
  }

  gBS->FreePool (Handles);
  return Found;
}

STATIC
BOOLEAN
PlatformMassStorageAssign (
  IN EFI_USB_MSD_PROTOCOL *Msd,
  IN EFI_GUID             *StorageGuid,
  IN UINT32                Lun
  )
{
  PLATFORM_STORAGE_DEVICE_PATH  StorageDp;
  EFI_DEVICE_PATH_PROTOCOL     *DevicePath;
  EFI_HANDLE                    Handle;
  EFI_BLOCK_IO_PROTOCOL        *BlkIo;
  EFI_STATUS                    Status;
  UINT64                        Size;
  UINT32                        SizeMb;

  ZeroMem (&StorageDp, sizeof (StorageDp));
  StorageDp.VendorDevicePath.Header.Type = HARDWARE_DEVICE_PATH;
  StorageDp.VendorDevicePath.Header.SubType = HW_VENDOR_DP;
  StorageDp.VendorDevicePath.Header.Length[0] = (UINT8)sizeof (VENDOR_DEVICE_PATH);
  StorageDp.VendorDevicePath.Header.Length[1] = (UINT8)(sizeof (VENDOR_DEVICE_PATH) >> 8);
  CopyGuid (&StorageDp.VendorDevicePath.Guid, StorageGuid);
  StorageDp.EndDevicePath.Type = END_DEVICE_PATH_TYPE;
  StorageDp.EndDevicePath.SubType = END_ENTIRE_DEVICE_PATH_SUBTYPE;
  StorageDp.EndDevicePath.Length[0] = END_DEVICE_PATH_LENGTH;
  StorageDp.EndDevicePath.Length[1] = 0;

  DevicePath = (EFI_DEVICE_PATH_PROTOCOL *)&StorageDp;
  Status = gBS->LocateDevicePath (&gEfiBlockIoProtocolGuid, &DevicePath, &Handle);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  Status = gBS->HandleProtocol (Handle, &gEfiBlockIoProtocolGuid, (VOID **)&BlkIo);
  if (EFI_ERROR (Status) || (BlkIo == NULL) || (BlkIo->Media == NULL)) {
    return FALSE;
  }

  Status = Msd->AssignBlkIoHandle (Msd, BlkIo, Lun);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  Size = (UINT64)(BlkIo->Media->LastBlock + 1) * BlkIo->Media->BlockSize;
  SizeMb = (UINT32)(Size / (1024 * 1024));
  Print (L"  MSD LUN %u: %u MB\r\n", Lun, SizeMb);
  return TRUE;
}

STATIC
BOOLEAN
PlatformMassStorageAssignLargest (
  IN EFI_USB_MSD_PROTOCOL *Msd,
  IN UINT32                Lun
  )
{
  EFI_STATUS             Status;
  EFI_HANDLE            *Handles;
  UINTN                  HandleCount;
  UINTN                  Index;
  EFI_BLOCK_IO_PROTOCOL *BlkIo;
  EFI_BLOCK_IO_PROTOCOL *Best;
  UINT64                 Size;
  UINT64                 BestSize;
  UINT32                 SizeMb;

  Best = NULL;
  BestSize = 0;
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiBlockIoProtocolGuid,
                  NULL,
                  &HandleCount,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  for (Index = 0; Index < HandleCount; Index++) {
    Status = gBS->HandleProtocol (Handles[Index], &gEfiBlockIoProtocolGuid, (VOID **)&BlkIo);
    if (EFI_ERROR (Status) || (BlkIo == NULL) || (BlkIo->Media == NULL)) {
      continue;
    }
    if (!BlkIo->Media->MediaPresent || BlkIo->Media->RemovableMedia ||
        (BlkIo->Media->BlockSize == 0) || (BlkIo->Media->LastBlock == 0)) {
      continue;
    }
    Size = (UINT64)(BlkIo->Media->LastBlock + 1) * BlkIo->Media->BlockSize;
    if (Size > BestSize) {
      Best = BlkIo;
      BestSize = Size;
    }
  }
  gBS->FreePool (Handles);

  if (Best == NULL) {
    return FALSE;
  }
  Status = Msd->AssignBlkIoHandle (Msd, Best, Lun);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }
  SizeMb = (UINT32)(BestSize / (1024 * 1024));
  Print (L"  MSD LUN %u (fallback): %u MB\r\n", Lun, SizeMb);
  return TRUE;
}

STATIC
VOID
PlatformStartUsbMassStorage (
  VOID
  )
{
  EFI_STATUS            Status;
  EFI_USB_MSD_PROTOCOL *Msd;
  UINT8                 MaxLun;
  UINT32                Assigned;
  UINTN                 Poll;
  EFI_INPUT_KEY         Key;
  BOOLEAN               ExitRequested;

  if (PlatformWindowsBootPresent ()) {
    Print (L"MSD: Windows bootloader found, skipping mass storage.\r\n");
    gBS->Stall (2 * 1000 * 1000);
    return;
  }

  Status = gBS->LocateProtocol (&gEfiUsbMsdProtocolGuid, NULL, (VOID **)&Msd);
  if (EFI_ERROR (Status) || (Msd == NULL)) {
    Print (L"MSD: protocol not found (%r)\r\n", Status);
    gBS->Stall (3 * 1000 * 1000);
    return;
  }

  MaxLun = 0;
  Status = Msd->QueryMaxLun (Msd, &MaxLun);
  if (EFI_ERROR (Status) || (MaxLun == 0)) {
    MaxLun = 2;
  }
  if (MaxLun > 8) {
    MaxLun = 8;
  }

  if (gST->ConOut != NULL) {
    gST->ConOut->ClearScreen (gST->ConOut);
    gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK);
    gST->ConOut->OutputString (
                   gST->ConOut,
                   L"+--------------------------------------------------+\r\n"
                   L"|              COURBET USB MASS STORAGE            |\r\n"
                   L"+--------------------------------------------------+\r\n\r\n"
                   L"  Starting UFS mass storage for the PC...\r\n\r\n"
                   );
  }

  Assigned = 0;
  if (Assigned < MaxLun) {
    if (PlatformMassStorageAssign (Msd, &mUfsLu0Guid, Assigned)) {
      Assigned++;
    } else if (PlatformMassStorageAssignLargest (Msd, Assigned)) {
      Assigned++;
    }
  }
  if (Assigned < MaxLun) {
    if (PlatformMassStorageAssign (Msd, &mUfsLu4Guid, Assigned)) {
      Assigned++;
    }
  }

  if (Assigned == 0) {
    Print (L"  No UFS block device found.\r\n");
    Print (L"  Returning to boot menu in 5 seconds...\r\n");
    gBS->Stall (5 * 1000 * 1000);
    return;
  }

  gBS->SetWatchdogTimer (0, 0, 0, NULL);

  Status = Msd->StartDevice (Msd);
  if (EFI_ERROR (Status)) {
    Print (L"  StartDevice failed: %r\r\n", Status);
    gBS->Stall (5 * 1000 * 1000);
    return;
  }

  if (gST->ConOut != NULL) {
    gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGREEN | EFI_BACKGROUND_BLACK);
    gST->ConOut->OutputString (
                   gST->ConOut,
                   L"  USB MASS STORAGE ACTIVE\r\n"
                   L"  The PC should now see the phone's UFS disk.\r\n\r\n"
                   );
    gST->ConOut->SetAttribute (gST->ConOut, EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK);
    gST->ConOut->OutputString (
                   gST->ConOut,
                   L"  Hold VOLUME UP (or press q on a keyboard) to stop.\r\n"
                   );
  }

  ExitRequested = FALSE;
  Poll = 0;
  while (!ExitRequested) {
    (VOID)Msd->EventHandler (Msd);

    if (PlatformPollKeypad () == SCAN_VOLUME_UP) {
      ExitRequested = TRUE;
    }

    if (gST->ConIn != NULL) {
      while (!EFI_ERROR (gST->ConIn->ReadKeyStroke (gST->ConIn, &Key))) {
        if ((Key.ScanCode == SCAN_VOLUME_UP) ||
            (Key.UnicodeChar == L'q') || (Key.UnicodeChar == L'Q')) {
          ExitRequested = TRUE;
          break;
        }
      }
    }

    // Safety valve: leave MSD mode after 30 minutes.
    Poll++;
    if (Poll >= (30 * 60 * 100)) {
      ExitRequested = TRUE;
    }
    gBS->Stall (10 * 1000);
  }

  Msd->StopDevice (Msd);
  Print (L"  Mass storage stopped.\r\n");
  gBS->Stall (1 * 1000 * 1000);
}

STATIC
VOID
PlatformBootSelect (
  VOID
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION  *BootOptions;
  UINTN                         BootOptionCount;
  UINTN                         Index;
  UINTN                         UsbIndex;
  UINTN                         UfsIndex;
  UINTN                         SelectedIndex;
  UINTN                         Second;
  UINTN                         Poll;
  UINT16                        ButtonScanCode;
  EFI_INPUT_KEY                Key;
  BOOLEAN                      SelectUsb;
  BOOLEAN                      HaveUsb;
  BOOLEAN                      HaveUfs;
  BOOLEAN                      BootNow;

  PlatformInitKeypad ();
  SelectUsb = TRUE;
  for (Second = 0; Second <= PLATFORM_USB_WAIT_SECONDS; Second++) {
    EfiBootManagerConnectAll ();
    EfiBootManagerRefreshAllBootOption ();
    BootOptions = EfiBootManagerGetLoadOptions (&BootOptionCount, LoadOptionTypeBoot);

    UsbIndex = MAX_UINTN;
    UfsIndex = MAX_UINTN;
    for (Index = 0; Index < BootOptionCount; Index++) {
      if (PlatformBootOptionUsesUsb (&BootOptions[Index])) {
        if (UsbIndex == MAX_UINTN) {
          UsbIndex = Index;
        }
      } else if (UfsIndex == MAX_UINTN) {
        UfsIndex = Index;
      }
    }

    HaveUsb = (UsbIndex != MAX_UINTN);
    HaveUfs = (UfsIndex != MAX_UINTN);
    if (!HaveUsb) {
      SelectUsb = FALSE;
    } else if (!HaveUfs) {
      SelectUsb = TRUE;
    }

    PlatformBootMenuDraw (SelectUsb, HaveUsb, HaveUfs,
                          PLATFORM_USB_WAIT_SECONDS - Second);
    BootNow = FALSE;

    // Poll both the physical PMIC buttons and the normal UEFI input queue.
    // Stall alone does not dispatch the KeypadDxe timer, so the PMIC protocol
    // is sampled directly here at 20 ms intervals.
    for (Poll = 0; Poll < 50 && !BootNow; Poll++) {
      ButtonScanCode = PlatformPollKeypad ();
      if ((ButtonScanCode == SCAN_VOLUME_UP) && HaveUsb) {
        SelectUsb = TRUE;
        PlatformBootMenuDraw (SelectUsb, HaveUsb, HaveUfs,
                              PLATFORM_USB_WAIT_SECONDS - Second);
      } else if ((ButtonScanCode == SCAN_VOLUME_DOWN) && HaveUfs) {
        SelectUsb = FALSE;
        PlatformBootMenuDraw (SelectUsb, HaveUsb, HaveUfs,
                              PLATFORM_USB_WAIT_SECONDS - Second);
      } else if (ButtonScanCode == SCAN_SUSPEND) {
        BootNow = TRUE;
      }

      if (gST->ConIn != NULL) {
        while (!EFI_ERROR (gST->ConIn->ReadKeyStroke (gST->ConIn, &Key))) {
          if (((Key.ScanCode == SCAN_UP) || (Key.ScanCode == SCAN_LEFT) ||
               (Key.UnicodeChar == L'1')) && HaveUsb) {
            SelectUsb = TRUE;
            PlatformBootMenuDraw (SelectUsb, HaveUsb, HaveUfs,
                                  PLATFORM_USB_WAIT_SECONDS - Second);
          } else if (((Key.ScanCode == SCAN_DOWN) ||
                      (Key.ScanCode == SCAN_RIGHT) ||
                      (Key.UnicodeChar == L'2')) && HaveUfs) {
            SelectUsb = FALSE;
            PlatformBootMenuDraw (SelectUsb, HaveUsb, HaveUfs,
                                  PLATFORM_USB_WAIT_SECONDS - Second);
          } else if ((Key.ScanCode == SCAN_VOLUME_UP) && HaveUsb) {
            SelectUsb = TRUE;
            PlatformBootMenuDraw (SelectUsb, HaveUsb, HaveUfs,
                                  PLATFORM_USB_WAIT_SECONDS - Second);
          } else if ((Key.ScanCode == SCAN_VOLUME_DOWN) && HaveUfs) {
            SelectUsb = FALSE;
            PlatformBootMenuDraw (SelectUsb, HaveUsb, HaveUfs,
                                  PLATFORM_USB_WAIT_SECONDS - Second);
          } else if (Key.ScanCode == SCAN_SUSPEND) {
            BootNow = TRUE;
            break;
          } else if ((Key.UnicodeChar == CHAR_CARRIAGE_RETURN) ||
                     (Key.UnicodeChar == L'\n')) {
            BootNow = TRUE;
            break;
          }
        }
      }
      if (!BootNow) {
        gBS->Stall (20 * 1000);
      }
    }

    if (BootNow || (Second == PLATFORM_USB_WAIT_SECONDS)) {
      SelectedIndex = SelectUsb ? UsbIndex : UfsIndex;
      if (SelectedIndex != MAX_UINTN) {
        DEBUG ((DEBUG_INFO, "PlatformBm: selected %a boot option %u\n",
                SelectUsb ? "USB" : "UFS",
                BootOptions[SelectedIndex].OptionNumber));
        EfiBootManagerBoot (&BootOptions[SelectedIndex]);
        EfiBootManagerFreeLoadOptions (BootOptions, BootOptionCount);
        return;
      }
    }

    EfiBootManagerFreeLoadOptions (BootOptions, BootOptionCount);
  }
}
STATIC
VOID
PlatformRegisterOptionsAndKeys (
  VOID
  )
{
  //
  // Headless: nenhuma opcao de menu e registrada aqui. Com o timeout 0 o BDS
  // segue direto pela BootOrder montada por EfiBootManagerRefreshAllBootOption
  // (USB com Windows, UFS) sem esperar tecla - os botoes desta placa nao
  // chegam ao firmware, entao qualquer menu nao seria navegavel de todo modo.
  //
  // A UEFI Shell continua fora: ela trava num ASSERT(Device Error) por causa do
  // console serial sem input (FrameBufferSerialPortLib e output-only).
  //
}

STATIC
VOID
PlatformRegisterSetupKey(
  VOID
)
{
  EFI_STATUS                   Status;
  EFI_INPUT_KEY                PowerBtn;
  EFI_BOOT_MANAGER_LOAD_OPTION BootOption;

  //
  // Map Power to Boot Manager Menu
  //
  PowerBtn.ScanCode    = SCAN_NULL;
  PowerBtn.UnicodeChar = CHAR_CARRIAGE_RETURN;
  Status = EfiBootManagerGetBootManagerMenu(&BootOption);
  ASSERT_EFI_ERROR(Status);
  Status = EfiBootManagerAddKeyOptionVariable(
      NULL, 
      (UINT16) BootOption.OptionNumber, 
      0, 
      &PowerBtn, 
      NULL
  );
  ASSERT (Status == EFI_SUCCESS || Status == EFI_ALREADY_STARTED);
}


//
// BDS Platform Functions
//
/**
  Do the platform init, can be customized by OEM/IBV
  Possible things that can be done in PlatformBootManagerBeforeConsole:
  > Update console variable: 1. include hot-plug devices;
  >                          2. Clear ConIn and add SOL for AMT
  > Register new Driver#### or Boot####
  > Register new Key####: e.g.: F12
  > Signal ReadyToLock event
  > Authentication action: 1. connect Auth devices;
  >                        2. Identify auto logon user.
**/
VOID
EFIAPI
PlatformBootManagerBeforeConsole (
  VOID
  )
{
  EFI_STATUS                    Status;
  ESRT_MANAGEMENT_PROTOCOL      *EsrtManagement;

  DebugPrint (DEBUG_ERROR, "COURBET BDS: before console\n");
  if (GetBootModeHob() == BOOT_ON_FLASH_UPDATE) {
    DEBUG ((DEBUG_INFO, "ProcessCapsules Before EndOfDxe ......\n"));
    Status = ProcessCapsules ();
    DEBUG ((DEBUG_INFO, "ProcessCapsules returned %r\n", Status));
  } else {
    Status = gBS->LocateProtocol (&gEsrtManagementProtocolGuid, NULL,
                    (VOID **)&EsrtManagement);
    if (!EFI_ERROR (Status)) {
      EsrtManagement->SyncEsrtFmp ();
    }
  }

  //
  // Now add the device path of all handles with GOP on them to ConOut and
  // ErrOut.
  //
  FilterAndProcess (&gEfiGraphicsOutputProtocolGuid, NULL, AddOutput);

  //
  // Add the hardcoded short-form USB keyboard device path to ConIn.
  //
  EfiBootManagerUpdateConsoleVariable (ConIn,
    (EFI_DEVICE_PATH_PROTOCOL *)&mUsbKeyboard, NULL);

  //
  // Now add the device path of all handles with QcomKeypadDeviceProtocolGuid
  // on them to ConIn.
  //
  FilterAndProcess (&gEFIDroidKeypadDeviceProtocolGuid, NULL, AddInput);
  // Register setup key then
  PlatformRegisterSetupKey();

  //
  // Add the hardcoded serial console device path to ConIn, ConOut, ErrOut.
  //
  ASSERT (FixedPcdGet8 (PcdDefaultTerminalType) == 4);
  CopyGuid (&mSerialConsole.TermType.Guid, &gEfiTtyTermGuid);

  EfiBootManagerUpdateConsoleVariable (ConIn,
    (EFI_DEVICE_PATH_PROTOCOL *)&mSerialConsole, NULL);
  EfiBootManagerUpdateConsoleVariable (ConOut,
    (EFI_DEVICE_PATH_PROTOCOL *)&mSerialConsole, NULL);
  EfiBootManagerUpdateConsoleVariable (ErrOut,
    (EFI_DEVICE_PATH_PROTOCOL *)&mSerialConsole, NULL);

  //
  // Signal EndOfDxe PI Event
  //
  EfiEventGroupSignal (&gEfiEndOfDxeEventGroupGuid);

  //
  // Dispatch deferred images after EndOfDxe event and ReadyToLock installation.
  //
  EfiBootManagerDispatchDeferredImages ();
}

/**
  Do the platform specific action after the console is ready
  Possible things that can be done in PlatformBootManagerAfterConsole:
  > Console post action:
    > Dynamically switch output mode from 100x31 to 80x25 for certain senarino
    > Signal console ready platform customized event
  > Run diagnostics like memory testing
  > Connect certain devices
  > Dispatch aditional option roms
  > Special boot: e.g.: USB boot, enter UI
**/
VOID
EFIAPI
PlatformBootManagerAfterConsole (
  VOID
  )
{
  ESRT_MANAGEMENT_PROTOCOL      *EsrtManagement;
  EFI_STATUS                    Status;

  DebugPrint (DEBUG_ERROR, "COURBET BDS: after console\n");
  //
  // Show the splash screen.
  //
  Status = BootLogoEnableLogo ();

  //
  // Connect the rest of the devices.
  //
  DebugPrint (DEBUG_ERROR, "COURBET BDS: connect devices\n");
  EfiBootManagerConnectAll ();

  //
  // XHCI/USB enumeration finishes after ConnectAll returns. Without a pause
  // the mass-storage driver can attach too late and the scan below would see
  // no USB boot option at all. Wait, then connect once more to pick up the
  // handles that appeared in the meantime.
  //
  gBS->Stall (2 * 1000 * 1000);
  EfiBootManagerConnectAll ();

  Status = gBS->LocateProtocol (&gEsrtManagementProtocolGuid, NULL,
                  (VOID **)&EsrtManagement);
  if (!EFI_ERROR (Status)) {
    EsrtManagement->SyncEsrtFmp ();
  }

  if (GetBootModeHob() == BOOT_ON_FLASH_UPDATE) {
    DEBUG((DEBUG_INFO, "ProcessCapsules After EndOfDxe ......\n"));
    Status = ProcessCapsules ();
    DEBUG((DEBUG_INFO, "ProcessCapsules returned %r\n", Status));
  }

  EfiBootManagerRefreshAllBootOption ();

  //
  // Bring up USB mass storage before the boot menu.  On an empty ESP this
  // lets the PC write Windows directly to the phone's UFS; once a Windows
  // bootloader exists the check inside skips MSD and boots normally.
  //
  DebugPrint (DEBUG_ERROR, "COURBET BDS: start USB mass storage\n");
  PlatformStartUsbMassStorage ();

  PlatformBootSelect ();

  PlatformRegisterOptionsAndKeys ();
}

/**
  This function is called each second during the boot manager waits the
  timeout.

  @param TimeoutRemain  The remaining timeout.
**/
VOID
EFIAPI
PlatformBootManagerWaitCallback (
  UINT16          TimeoutRemain
  )
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL_UNION Black;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL_UNION White;
  UINT16                              Timeout;
  EFI_STATUS                          Status;

  Timeout = PcdGet16 (PcdPlatformBootTimeOut);

  Black.Raw = 0x00000000;
  White.Raw = 0x00FFFFFF;

  Status = BootLogoUpdateProgress (
             White.Pixel,
             Black.Pixel,
             L"Press Power Button for Setup Utility\n",
             White.Pixel,
             (Timeout - TimeoutRemain) * 100 / Timeout,
             0
             );
  if (EFI_ERROR (Status)) {
    Print (L".");
  }
}

/**
  The function is called when no boot option could be launched,
  including platform recovery options and options pointing to applications
  built into firmware volumes.

  If this function returns, BDS attempts to enter an infinite loop.
**/
VOID
EFIAPI
PlatformBootManagerUnableToBoot (
  VOID
  )
{
  EFI_STATUS                   Status;
  EFI_INPUT_KEY                Key;
  EFI_BOOT_MANAGER_LOAD_OPTION BootManagerMenu;
  UINTN                        Index;

  //
  // BootManagerMenu doesn't contain the correct information when return status
  // is EFI_NOT_FOUND.
  //
  Status = EfiBootManagerGetBootManagerMenu (&BootManagerMenu);
  if (EFI_ERROR (Status)) {
    return;
  }
  //
  // Normally BdsDxe does not print anything to the system console, but this is
  // a last resort -- the end-user will likely not see any DEBUG messages
  // logged in this situation.
  //
  // AsciiPrint() will NULL-check gST->ConOut internally. We check gST->ConIn
  // here to see if it makes sense to request and wait for a keypress.
  //
  if (gST->ConIn != NULL) {
    AsciiPrint (
      "%a: No bootable option or device was found.\n"
      "%a: Press any key to enter the Boot Manager Menu.\n",
      gEfiCallerBaseName,
      gEfiCallerBaseName
      );
    Status = gBS->WaitForEvent (1, &gST->ConIn->WaitForKey, &Index);
    ASSERT_EFI_ERROR (Status);
    ASSERT (Index == 0);

    //
    // Drain any queued keys.
    //
    while (!EFI_ERROR (gST->ConIn->ReadKeyStroke (gST->ConIn, &Key))) {
      //
      // just throw away Key
      //
    }
  }

  for (;;) {
    EfiBootManagerBoot (&BootManagerMenu);
  }
}
