# Portable device imports and compatibility

The Windows Portable Devices (WPD) provider is read-only. A listed endpoint means Windows exposes a WPD driver. It does not establish whether the endpoint is a phone or whether all user data is available. USB disks may also appear. Prefer a mounted folder when a drive letter is available.

| Device or feature | Support and verification |
| --- | --- |
| Windows WPD discovery | Tested on this PC. The manager returned two portable storage endpoints. Only endpoint metadata was requested. |
| Android MTP | Implemented read path for shared files exposed by the authorized device. Untested on phone hardware. No access to app-private storage. |
| PTP camera and Apple mobile media | Implemented read path for WPD-exposed media. Untested on camera, iPhone or iPad. |
| Cloud-only originals, Apple app documents and whole-device backup | No cloud fetch, visibility into missing originals, file-sharing service or device image support. |
| Device uploads, rename, removal, synchronization | Unsupported by this read-only provider. No automatic deletion. |
| ADB and wireless pairing | No ADB, pairing or companion service is used by this provider. |

## Connecting

- Android. Use a data-capable USB cable, unlock the phone and select File transfer in USB preferences. Allow access if prompted. Camera mode may expose only photos. See [Google's USB transfer steps](https://support.google.com/android/answer/9064445?hl=en). [ADB](https://developer.android.com/tools/adb) requires separate developer authorization and is outside this import path.
- iPhone or iPad. Install Apple Devices for Windows, connect with a data cable, unlock and accept Trust This Computer or Allow when prompted. Download full-resolution originals to the device if iCloud Photos uses optimized storage. See [Apple's import instructions](https://support.apple.com/en-us/120267). If available select Keep Originals under the phone's transfer settings. FlashCopy does not transcode data. It cannot determine whether a driver already converted a resource or excluded an iCloud-only file. A successful byte verification covers the stream supplied through Windows. Select both photos and videos for Live Photos, since still and motion resources may be separate. Pair association is not reconstructed.
- Camera. Select the camera's PTP or MTP mode and enable file access. If it exposes a mounted memory card, use the mounted folder path.

The [Apple Devices backup workflow](https://support.apple.com/en-us/108967) and [file sharing for participating apps](https://support.apple.com/en-ie/120402) use separate platform services. FlashCopy does not call these services. [libimobiledevice](https://libimobiledevice.org/) is an independent option for future evaluation subject to version compatibility, dependency review, device pairing and dedicated restore testing. No third-party mobile libraries or pairing records are bundled.

## Implementation and limitations

Run WPD from a COM MTA worker. Discovery refreshes the Windows manager. Opening a selected endpoint requests GENERIC_READ. Folder traversal is iterative, with a visited object set, batches of 64 IDs, and six requested metadata keys per child. Object sizes and persistent IDs are required. Device power and storage metadata are optional. Missing properties, inaccessible folders and unsupported objects can make scans partial. Inspect diagnostics before relying on counts.

A single reader owns one session and reuses a buffer sized by the driver's [GetStream recommendation](https://learn.microsoft.com/en-us/windows/desktop/api/portabledeviceapi/nf-portabledeviceapi-iportabledeviceresources-getstream), capped at 4 MiB with a 256 KiB fallback. It opens WPD_RESOURCE_DEFAULT in STGM_READ mode, sends each block directly to the destination sink and rejects inconsistent sizes. This is a conservative starting point pending physical testing. The [persistent ID mapping](https://learn.microsoft.com/en-us/windows/win32/api/portabledeviceapi/nf-portabledeviceapi-iportabledevicecontent-getobjectidsfrompersistentuniqueids) is consulted if a session ID no longer matches. The reader checks persistent ID, filename, size and available modification time before and after transfer. These checks cannot detect every same-size concurrent edit. Device dates lacking a timezone are interpreted in local Windows time. No capture-date inference is attempted.

Pause and cancel are cooperative between calls. A blocked driver call may delay cancellation. Reconnect, authorize and rescan after a disconnect. Connection speed, firmware throttling, source conversion and actual wire throughput cannot be inferred from WPD object metadata. No physical phone performance claims are made.

## Verification

Build the discovery check from the project root with MinGW-w64. It prints an endpoint count without scanning user files.

    g++ -std=c++20 -DUNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DFLASHCOPY_WPD_TEST wpd.cpp -static -lole32 -loleaut32 -luuid -o build/wpd_test.exe
    .\build\wpd_test.exe

Hardware release gates include testing a locked handset, trust denial, unavailable originals, mixed HEIC/MOV/DNG, large files, content changes, cancellation, interruption, reconnection, unavailable capacity and a second import. Use a controlled collection with known hashes. Compare equivalent verification settings on multiple cables, record device and USB topology, separate enumeration and stream times, and check every imported byte before publishing results.
