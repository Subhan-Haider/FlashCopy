param([string]$Bin='build',[string]$Out='dist')
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot\.."
try {
    $files=@("$Bin\FlashCopy.exe","$Bin\flashcopy-cli.exe",'INSTALL.md')
    foreach ($file in $files) { if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file" } }
    $tmp=New-Item -Type Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
    $wix="$tmp\tools"
    Invoke-WebRequest https://api.nuget.org/v3-flatcontainer/wix/3.14.1/wix.3.14.1.nupkg -OutFile "$tmp\wix.zip" -UseBasicParsing
    if ((Get-FileHash "$tmp\wix.zip").Hash -ne '15D50463C73DCE31FBEA5440AC33AF47E92D54D4188166D207E9E39577B8FE0F') { throw 'WiX checksum mismatch' }
    Expand-Archive "$tmp\wix.zip" $tmp.FullName
    & "$wix\candle.exe" "-dBin=$Bin" installer\FlashCopy.wxs -out "$tmp\app.wixobj"
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    & "$wix\light.exe" -ext "$wix\WixUIExtension.dll" -cultures:en-us "$tmp\app.wixobj" -out "$tmp\FlashCopy.msi"
    if ($LASTEXITCODE) { throw 'Link failed' }
    New-Item -ItemType Directory -Force $Out | Out-Null
    Copy-Item "$tmp\FlashCopy.msi" $Out -Force
    Compress-Archive -LiteralPath $files -DestinationPath "$Out\FlashCopy-portable.zip" -Force
    # Check both payloads without registering the product or touching Explorer.
    $extract=Start-Process msiexec.exe -ArgumentList "/a `"$tmp\FlashCopy.msi`" /qn TARGETDIR=`"$tmp\msi`"" -WindowStyle Hidden -Wait -PassThru
    if ($extract.ExitCode) { throw "MSI extraction failed with code $($extract.ExitCode)" }
    Expand-Archive "$Out\FlashCopy-portable.zip" "$tmp\portable"
    foreach ($file in $files) {
        $name=Split-Path $file -Leaf
        $expected=(Get-FileHash -LiteralPath $file).Hash
        foreach ($dir in 'msi','portable') {
            $payload=@(Get-ChildItem "$tmp\$dir" -Recurse -File -Filter $name)
            if ($payload.Count -ne 1 -or (Get-FileHash -LiteralPath $payload[0].FullName).Hash -ne $expected) {
                throw "Incorrect $dir payload for $name"
            }
        }
    }
    Get-FileHash "$Out\FlashCopy.msi","$Out\FlashCopy-portable.zip" | ForEach-Object { "$($_.Hash)  $(Split-Path $_.Path -Leaf)" } | Set-Content "$Out\SHA256SUMS.txt" -Encoding ascii
} finally {
    Pop-Location
    if ($tmp -and $tmp.Parent.FullName -eq (Get-Item $env:TEMP).FullName -and $tmp.Name -match '^[a-f0-9-]{36}$') { Remove-Item -LiteralPath $tmp.FullName -Recurse -Force }
}

