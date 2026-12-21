# FlashCopy 0.4.0 for Windows 11 x64

This unsigned preview includes a Windows desktop application, command-line transfers and optional Explorer integration. Test on disposable copies first. Keep separate backups before moving or replacing files. File transfer does not create a bootable disk or a system image.

## Choose one installation method

- **Guided setup**. Start `FlashCopySetup.exe`. Choose the current user for `%LOCALAPPDATA%\Programs\FlashCopy` or all users for `C:\Program Files\FlashCopy`. Only the latter needs elevation. Review the draft EULA and GPLv3, then choose a dedicated folder. Shortcuts, Explorer commands and .fcb Open with registration are optional. Do not overwrite an existing MSI or Store install. Close the app before maintenance.
- **Portable**. Start `FlashCopyPortable.exe` directly or extract the portable ZIP for the CLI and documents. History is limited to the last 1,000 jobs in this session. Automatic update preferences are disabled. Explicitly saved profiles, queues, transfer outputs and recovery files remain where written.
- **Microsoft Store**. Store installations have their own update and uninstall path. The standalone installer does not replace a Store package.

For the Explorer option, right-click one file or folder and select **Copy with FlashCopy**, under **Show more options** if needed. Check the source, choose your destination and start the transfer in the application.

For a command-line copy from the application directory in PowerShell, substitute your own paths.

```powershell
.\flashcopy-cli.exe copy "C:\Photos" "E:\Backups"
```

Close FlashCopy before maintenance. Use Windows Settings > Apps > Installed apps > FlashCopy to uninstall. For a portable copy, remove the extracted program files. Keep personal files outside the program folder.

## Installation, updates and recovery

Setup installs its own `unins000.exe` and matching data file. Keep them together. The default uninstall preserves personal data and settings. Interactive per-user removal optionally clears only local history and the startup update preference. Machine-wide removal leaves all users' data intact. No service, startup task or updater daemon is installed.

Open **About FlashCopy** to view the license, notices and release notes. **Check for updates** compares the stable GitHub version over HTTPS. Optional startup checks are off by default. Missing stable releases, private repositories and connectivity errors can leave the check inconclusive. Use the GitHub button to view prereleases. No update is automatically downloaded or executed.

Before a production update, verify the SHA-256 digest from a trusted channel and use the publisher certificate thumbprint obtained independently. Use a previously trusted copy of the verifier. The unsigned review installer intentionally fails this production check.

```powershell
pwsh -File installer/verify-update.ps1 -Path .\FlashCopySetup.exe -SHA256 $trustedDigest -PublisherThumbprint $trustedSigner -InstalledVersion 0.4.0
```

Close FlashCopy, keep a copy of the previous installer and back up profiles. Run verified setup in the original scope and directory. To recover, uninstall while keeping settings, then reinstall an independently verified previous version. This does not undo transfers.

## Build and release

Install the C++20 toolchain in the [README](README.md) and Inno Setup 6.7.3. Inno Setup provides an EXE wizard, two installation scopes, an explicit license page, optional integrations and its own uninstaller. The Store uses the separate MSIX script. The older WiX script remains available for legacy MSI builds.

```powershell
winget install --id JRSoftware.InnoSetup -e --scope user
pwsh -File installer/release.ps1
# Only on a disposable test account with no existing FlashCopy installation
pwsh -File installer/test-install.ps1
```

The release script configures a Release build, runs CTest, stages executables and documentation, generates wizard artwork, compiles setup, archives the portable build and hashes the output. Use an empty output folder for each distribution. The test script temporarily creates current-user integrations, launches the app and portable build, copies a test file and uninstalls. Use `-OldSetup` with a trusted previous Inno build to test upgrades.

For signing, set `FLASHCOPY_SIGNING_THUMBPRINT` to an authorized CurrentUser certificate thumbprint on a trusted Windows worker with the Windows SDK. Run `pwsh -File installer/release.ps1 -RequireSigned`. The signing key stays in the Windows certificate provider. Setup, its embedded uninstaller and the payload use SignTool with SHA-256 and an RFC 3161 timestamp. Signature verification is required for the staged executables and installer when signing is configured. Never put signing credentials on a pull-request runner.

Before a public release, replace legal placeholders, complete legal and third-party review, confirm source availability under GPLv3, sign, and validate on clean Windows machines. Keep the executable, Store and installer versions aligned. Do not push a version tag until ready to publish the prerelease.

## Editions

`edition.h` defines the edition policy. Free includes all current features. Pro is reserved for future work. No account, activation, key entry, subscription, payment, expiry or feature lock is enabled. A future licensing provider should return entitlement state separately from transfer logic, with a public verification key only in the client and signing handled outside the app.

## Using this preview

Choose files or folders and one or more existing target folders. Each source keeps its own name. For example, copying C:\Photos to E:\Archive creates E:\Archive\Photos. Select folders within a drive instead of its root. Drop items into the lower box to add destinations. Save profile stores your paths and choices in a local .fcp file in plain form. Open profile fills the form for review. Only open profiles from trusted sources.

Preview shows planned writes or moves, subject to a display limit of 100 entries and 25,000 characters. Skipped items are counted. It does not reserve files, check streams or validate available space. Run it again if paths change.

- Copy defaults to skipping existing files. Keep both adds a number. Replace can permanently discard an existing target.
- Update copies missing files and replaces targets with older modification times. Equal timestamps are skipped even when contents differ. It never removes destination-only files.
- Move requires one destination. Each successfully verified and published file is removed individually from the source. Empty source directories remain. Cancel stops further work at the next checkpoint. Completed changes remain in place.
- Compare every byte flushes the staged file and rereads both streams. The SHA-256 option also compares Windows CNG hashes. Size only is restricted to Copy and offers weaker assurance. Reads can be served from cache.
- Activity shows sampled write throughput. Scanning and verification can produce flat intervals. Processed bytes include skipped files and can reach 100% before verification completes. Wait for the result and review errors. Pause and cancel cannot interrupt a blocking device request. Cancel active leaves waiting jobs in the queue. Use Clear waiting first to stop the queue.
- History stores local date, operation, outcome and counts in %LOCALAPPDATA%\FlashCopy\history.txt. Detailed errors with paths are held in memory. Uninstall keeps history by default and leaves saved profiles intact.
- Benchmark creates a temporary file using exclusive creation and delete-on-close. Its write-through and buffered read results are workload measurements. Cached reads can exceed device speed.

## Data protection limits

Use trusted, stable folders. Avoid running other programs that modify the same paths. Path and timestamp checks cannot rule out every race or alias. Each staged file needs free space alongside any existing target. Concurrent tasks may compete for that space. A crash may leave .flashcopy-*.part files. Review incomplete transfers and verify backups manually before retrying. The queue exists only while the application runs.

Regular file content, creation time and modification time are supported where the target allows them. New files inherit destination permissions. Source ACLs, attributes, directory timestamps, sparse layout and hard link relationships are not preserved. Reparse points, named file streams (including some downloaded files), encrypted files and offline placeholders can cause errors. Do not use this build for system migration, forensic copies or the only copy of important data.

CLI operations are copy, move and update. Use --source PATH and --to FOLDER repeatedly, --workers 1 through 16, --rename, --replace, --sha256 or --size-only as appropriate. Move, update and replace require explicit --confirm. Ctrl+C requests cancellation. Exit codes are 0 for normal completion including skips, 1 for errors, 2 for usage and 130 for cancellation.
