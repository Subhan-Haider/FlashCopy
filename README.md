<div align="center">
  <img src="installer/flash.png" width="76" alt="">
  <h1>FlashCopy</h1>
  <p>Preview file transfers, verify copies, and back up photos from your phone.</p>
  <p><strong>Windows 11 x64</strong> · 0.4.0 preview · Native Win32 · <a href="LICENSE">GPL-3.0-only</a></p>
  <p><a href="https://apps.microsoft.com/detail/9P7GXKZQTKQ7"><strong>View FlashCopy on Microsoft Store</strong></a> · S. Tech Studio</p>
  <p><a href="#first-transfer">First transfer</a> · <a href="#phone-backup">Phone backup</a> · <a href="#command-line">Command line</a> · <a href="#build-from-source">Build from source</a></p>
</div>

![FlashCopy set to copy a photo folder to another drive, skip existing files and compare every byte](docs/screenshots/transfer.png)

[Windows downloads](https://github.com/Subhan-Haider/FlashCopy/releases) · [Builds and tests](https://github.com/Subhan-Haider/FlashCopy/actions/workflows/windows.yml)

## First transfer

Run `FlashCopyPortable.exe`, use the [FlashCopySetup.exe wizard](INSTALL.md), or [build from source](#build-from-source).

1. In **File transfer**, drag in a folder or choose **Files**. Use **Browse** to select an existing destination folder.
2. For a first run, keep **Copy**, **Skip**, and **Compare every byte**. Your originals stay in place and existing files are skipped.
3. Select **Preview** to see planned writes without creating output. Review the paths in **Activity**, then return to **File transfer** and select **Start transfer**.
4. Check **History** for copied, skipped, and failed files. Search by date, operation, or result.

> [!IMPORTANT]
> This is an unsigned preview. Try it on disposable files first. Keep a separate backup before moving or replacing files. FlashCopy commits each file independently, so cancelling a job leaves completed copies in place.

## Inside FlashCopy

| Transfer history | Drives in dark mode |
| :--- | :--- |
| [![Searchable history showing four completed transfers](docs/screenshots/history.png)](docs/screenshots/history.png) | [![Drive capacity bars with a nearly full removable drive highlighted](docs/screenshots/drives.png)](docs/screenshots/drives.png) |
| Review counts and timestamps for each job. | Check free space before choosing a destination. |

*Screenshots show the Windows app with sample paths, transfer records, and drive capacities.*

| If you want to… | Open | What you can do |
| --- | --- | --- |
| Run several jobs in order | **Transfer queue** | Reorder waiting jobs, hold a job, or save the queue. |
| Reuse a transfer setup | **File transfer** | Save a profile and reopen it for the next run. |
| Limit disk activity | **Performance** | Set a bandwidth limit, choose a buffer size, or filter by extension and file size. |
| Check a drive’s speed | **Benchmark** | Measure sequential writes and reads using a temporary file. Caching can affect results, and repeated tests add SSD wear. |

## Phone backup

Connect and unlock your phone, allow file access, then open **Phone backup**. Choose a detected device or a mounted folder and run a scan.

- **Media gallery** lets you filter by file type, search paths, and select files to back up. Photo previews depend on device support and installed image codecs.
- **Storage review** lets you sort by size and run **Find duplicates**. Matching sizes alone do not establish that files are identical.
- **Back up selected** copies your selection to the configured destination. Use a dedicated folder for each device and check the completed files before deleting originals.

See [device access and troubleshooting](WPD.md) and [backup verification and recovery](BACKUP.md).

## Command line

The desktop app and CLI share the same transfer engine. From the directory containing `flashcopy-cli.exe`, substitute your own source and destination paths.

```powershell
# Copy a folder and verify with SHA-256
.\flashcopy-cli.exe copy "C:\Photos\Summer trip" "E:\Photo backups" --sha256

# Copy only JPEG and PNG files, capped at 40 MiB/s
.\flashcopy-cli.exe copy "C:\Photos" "E:\Image archive" --extensions jpg,jpeg,png --limit-mib 40
```

Run `flashcopy-cli.exe` without arguments to print the available options. Move and update require `--confirm`. Replacing existing files requires both `--replace` and `--confirm`.

## Build from source

Use PowerShell on Windows x64 with CMake 3.20 or newer, Ninja, and a C++20 MinGW-w64 UCRT toolchain with POSIX threads. Tested with GCC 16.2.0.

```powershell
cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
.\build\FlashCopy.exe
```

The six test suites cover transfers, the desktop UI, previews, imports, recovery, and the transfer pipeline. Use [the release guide](INSTALL.md#build-and-release) to install Inno Setup and generate Windows packages.

### GitHub releases

Pushes, pull requests and manual runs build Windows x64, run tests and exercise the per-user installer. Download the **FlashCopy-Windows-x64** artifact from a successful run. A matching version tag also publishes a GitHub prerelease with setup, desktop and portable executables, the portable ZIP, legal documents, release notes and SHA-256 checksums.

This development version has draft terms. Complete signing and legal review before publishing a new tag.

### Microsoft Store package

With the Windows SDK installed, run `pwsh -File installer/store.ps1` after building. This creates an unsigned x64 desktop package at `dist/FlashCopy.msix` using the [Store manifest](installer/AppxManifest.xml). The package includes the GUI and license. The CLI is available separately in the portable build.

| Store ID | Package family | Publisher |
| --- | --- | --- |
| [9P7GXKZQTKQ7](https://apps.microsoft.com/detail/9P7GXKZQTKQ7) | `SubhanStore.FlashCopy_pph7nke828xnm` | S. Tech Studio |

## Project notes

[Changelog](CHANGELOG.md) · [Benchmark results](benchmarks/README.md) · [Design research](RESEARCH.md) · [Roadmap](ROADMAP.md)

FlashCopy handles individual files and folders. It does not create bootable disk images, clone partitions, or provide two-way synchronization.

## License

FlashCopy is licensed under the [GNU General Public License, version 3 only](LICENSE) (`GPL-3.0-only`).
