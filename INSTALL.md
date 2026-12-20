# FlashCopy 0.1.0 for Windows 11 x64

This unsigned preview includes a Windows desktop application, command-line transfers and optional Explorer integration. Test on disposable copies first. Keep separate backups before moving or replacing files. File transfer does not create a bootable disk or a system image.

## Choose one installation method

- **Current user**. Open FlashCopy.msi and follow the wizard. Leave the core feature enabled. To add the optional Explorer command, select Explorer menu and choose installation on the local drive. Start FlashCopy from Start or run it in `%LOCALAPPDATA%\FlashCopy`. Windows policies may restrict MSI installation.
- **Portable**. Extract FlashCopy-portable.zip to a writable folder and open FlashCopy.exe. No setup or Explorer registration is required. Portable packaging does not isolate application settings or history from the current account.

For the Explorer option, right-click one file or folder and select **Copy with FlashCopy**, under **Show more options** if needed. Check the source, choose your destination and start the transfer in the application.

For a command-line copy from the application directory in PowerShell, substitute your own paths.

```powershell
.\flashcopy-cli.exe copy "C:\Photos" "E:\Backups"
```

Close FlashCopy before maintenance. Use Windows Settings > Apps > Installed apps > FlashCopy to uninstall. For a portable copy, remove the extracted program files. Keep personal files outside the program folder.

## Packaging and release checks

From the repository root, after building build\FlashCopy.exe and build\flashcopy-cli.exe with static MinGW runtime linkage, run `pwsh -File installer/package.ps1`. The script downloads the build-only WiX 3.14.1 NuGet archive, checks a pinned SHA-256 hash and uses the compiler and linker in a temporary directory. Review WiX support and refresh the pin before public distribution. ICE91 warnings reflect the deliberately per-user installation path. See [Windows Installer installation context](https://learn.microsoft.com/en-us/windows/win32/msi/installation-context).

The dist directory contains the MSI, ZIP and SHA256SUMS.txt. Compare `Get-FileHash .\FlashCopy.msi` to a separately trusted release digest. A digest beside an unsigned download alone cannot establish publisher identity.

Before publishing, increment the first three version fields in app.rc and FlashCopy.wxs, retain the UpgradeCode, sign both executables before packaging, sign the MSI after packaging, timestamp and verify signatures with SignTool, then regenerate both release hashes. Use an isolated signing service. For upgrades, obtain a newer trusted MSI and install manually. This build has no automatic updater. An eventual updater should verify a signed version manifest, reject rollback and validate publisher and package digest before launching setup.

Test install, feature changes, upgrade, uninstall, Start and Explorer behavior on a clean standard-user Windows VM before distribution. Package validation and administrative extraction alone do not exercise those operations.
## Using this preview

Choose files or folders and one or more existing target folders. Each source keeps its own name. For example, copying C:\Photos to E:\Archive creates E:\Archive\Photos. Select folders within a drive instead of its root. Drop items into the lower box to add destinations. Save profile stores your paths and choices in a local .fcp file in plain form. Open profile fills the form for review. Only open profiles from trusted sources.

Preview shows planned writes or moves, subject to a display limit of 100 entries and 25,000 characters. Skipped items are counted. It does not reserve files, check streams or validate available space. Run it again if paths change.

- Copy defaults to skipping existing files. Keep both adds a number. Replace can permanently discard an existing target.
- Update copies missing files and replaces targets with older modification times. Equal timestamps are skipped even when contents differ. It never removes destination-only files.
- Move requires one destination. Each successfully verified and published file is removed individually from the source. Empty source directories remain. Cancel stops further work at the next checkpoint. Completed changes remain in place.
- Compare every byte flushes the staged file and rereads both streams. The SHA-256 option also compares Windows CNG hashes. Size only is restricted to Copy and offers weaker assurance. Reads can be served from cache.
- Activity shows sampled write throughput. Scanning and verification can produce flat intervals. Processed bytes include skipped files and can reach 100% before verification completes. Wait for the result and review errors. Pause and cancel cannot interrupt a blocking device request. Cancel active leaves waiting jobs in the queue. Use Clear waiting first to stop the queue.
- History stores local date, operation, outcome and counts in %LOCALAPPDATA%\FlashCopy\history.txt. Detailed errors with paths are held in memory. No files are uploaded. Uninstall does not erase history or saved profiles.
- Benchmark creates a temporary file using exclusive creation and delete-on-close. Its write-through and buffered read results are workload measurements. Cached reads can exceed device speed.

## Data protection limits

Use trusted, stable folders. Avoid running other programs that modify the same paths. Path and timestamp checks cannot rule out every race or alias. Each staged file needs free space alongside any existing target. Concurrent tasks may compete for that space. A crash may leave .flashcopy-*.part files. Review incomplete transfers and verify backups manually before retrying. The queue exists only while the application runs.

Regular file content, creation time and modification time are supported where the target allows them. New files inherit destination permissions. Source ACLs, attributes, directory timestamps, sparse layout and hard link relationships are not preserved. Reparse points, named file streams (including some downloaded files), encrypted files and offline placeholders can cause errors. Do not use this build for system migration, forensic copies or the only copy of important data.

CLI operations are copy, move and update. Use --source PATH and --to FOLDER repeatedly, --workers 1 through 16, --rename, --replace, --sha256 or --size-only as appropriate. Move, update and replace require explicit --confirm. Ctrl+C requests cancellation. Exit codes are 0 for normal completion including skips, 1 for errors, 2 for usage and 130 for cancellation.
