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
