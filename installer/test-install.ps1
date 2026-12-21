param([string]$Out="dist",[string]$OldSetup)
$ErrorActionPreference='Stop'
$setup=(Resolve-Path "$Out/FlashCopySetup.exe").Path
$reg='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{32BA4751-E2D7-4EEB-B66E-445C9E37C093}_is1'
$links=@([Environment]::GetFolderPath('Desktop'),[Environment]::GetFolderPath('Programs')) | ForEach-Object {Join-Path $_ 'FlashCopy.lnk'}
$keys=@('HKCU:\Software\Classes\FlashCopy.BackupProfile','HKCU:\Software\Classes\Directory\shell\FlashCopy.OpenTransfer','HKCU:\Software\Classes\*\shell\FlashCopy.OpenTransfer')
foreach ($item in @($reg)+$links+$keys){if(Test-Path -LiteralPath $item){throw "Existing integration found: $item"}}
$root=New-Item -ItemType Directory -Path (Join-Path $env:TEMP "FlashCopy-QA-$([guid]::NewGuid())")
Write-Host "Test files: $root"
$dir="$root\Install test"
$flags='/CURRENTUSER /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="'+$dir+'"'
function RunSetup([string]$Name,[string]$Options,[bool]$ExpectSuccess){
    $proc=Start-Process -WindowStyle Hidden -FilePath $setup -ArgumentList ($flags+' /LOG="'+$root+'\'+$Name+'.log" '+$Options) -PassThru -Wait
    if (($proc.ExitCode -eq 0) -ne $ExpectSuccess){throw "$Name failed with $($proc.ExitCode)"}
    Write-Host "$Name check passed"
}
function TestLaunch([string]$Exe){
    $proc=Start-Process -FilePath $Exe -WindowStyle Hidden -PassThru
    try {
        if (!$proc.WaitForInputIdle(10000) -or $proc.HasExited){throw "Failed to start $Exe"}
        Write-Host "GUI initialized: $Exe"
    } finally {
        if (!$proc.HasExited -and !$proc.CloseMainWindow()){ $proc.Kill() }
        if (!$proc.WaitForExit(10000)){ throw 'Test instance still open' }
    }
}
function RemoveTestInstall {
    $uninstaller="$dir\unins000.exe"
    if (!(Test-Path -LiteralPath $uninstaller)){throw "Missing uninstaller in $dir"}
    $proc=Start-Process -WindowStyle Hidden -FilePath $uninstaller -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -PassThru -Wait
    if ($proc.ExitCode){throw "Uninstall failed: $($proc.ExitCode)"}
    foreach($item in @($reg,"$dir\FlashCopy.exe","$dir\flashcopy-cli.exe")+$links+$keys){
        if(Test-Path -LiteralPath $item){throw "Left behind: $item"}
    }
    Write-Host 'Uninstall and integration cleanup passed'
}
$hash=(Get-FileHash $setup).Hash
function AssertRejected([string]$Digest,[string]$Reason) {
    try {
        & "$PSScriptRoot/verify-update.ps1" -Path $setup -SHA256 $Digest -PublisherThumbprint ('0'*40) -InstalledVersion 0.1.0
    } catch {
        if($_.Exception.Message -notmatch $Reason){throw}
        Write-Host "Update correctly rejected: $Reason"
        return
    }
    throw 'Update verification unexpectedly passed'
}
AssertRejected ('0'*64) 'SHA-256 mismatch'
AssertRejected $hash 'publisher signature'
RunSetup 'no-consent' '' $false
if(Test-Path -LiteralPath "$dir\FlashCopy.exe"){throw 'Installed without consent'}
$opts='/ACCEPTLICENSE=YES /TASKS="desktop,startmenu,explorer,profiles"'
$currentSetup=$setup
if($OldSetup){$setup=(Resolve-Path -LiteralPath $OldSetup).Path}
RunSetup 'install' $opts $true
$originalVersion=(Get-Item "$dir/FlashCopy.exe").VersionInfo.ProductVersion
$setup=$currentSetup
try {
    foreach($item in @($reg,"$dir\LICENSE.txt")+$links+$keys){
        if(!(Test-Path -LiteralPath $item)){throw "Missing $item"}
    }
    foreach($link in $links){
        if((New-Object -ComObject WScript.Shell).CreateShortcut($link).TargetPath -ne "$dir\FlashCopy.exe"){throw 'Shortcut mismatch'}
    }
    TestLaunch "$dir\FlashCopy.exe"
    TestLaunch "$Out\FlashCopyPortable.exe"
    $backup=New-Item -Type Directory "$root\backup"
    'Transfer sample'|Set-Content "$root\example.txt"
    & "$dir\flashcopy-cli.exe" copy "$root\example.txt" $backup.FullName --sha256
    if ($LASTEXITCODE -or (Get-FileHash "$root\example.txt").Hash -ne (Get-FileHash "$backup\example.txt").Hash){throw 'Transfer mismatch'}
    'Personal sample'|Set-Content "$dir\personal.txt"
    RunSetup 'in-place-upgrade' $opts $true
    $installed=(Get-Item "$dir/FlashCopy.exe").VersionInfo.ProductVersion
    if($installed -ne (Get-Item "$Out/FlashCopy.exe").VersionInfo.ProductVersion){throw 'Wrong upgraded binary'}
    Write-Host "Version $originalVersion -> $installed"
    if((Get-Content "$dir\personal.txt") -ne 'Personal sample'){throw 'Upgrade touched personal data'}
} finally {RemoveTestInstall}
if((Get-Content "$dir\personal.txt") -ne 'Personal sample' -or (Get-Content "$backup\example.txt") -ne 'Transfer sample'){throw 'Personal data changed'}
$dir="$root\Reinstall"
$flags='/CURRENTUSER /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="'+$dir+'"'
RunSetup 'reinstall' '/ACCEPTLICENSE=YES /TASKS=""' $true
try {
    foreach($item in $links+$keys){if(Test-Path -LiteralPath $item){throw "Unexpected option: $item"}}
} finally {RemoveTestInstall}
Write-Host 'Installation checks passed'
