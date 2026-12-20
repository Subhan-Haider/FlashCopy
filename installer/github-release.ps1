param([string]$Bin='build', [string]$Out='release-files')
$ErrorActionPreference='Stop'
$exe=Get-Item -LiteralPath "$Bin/FlashCopy.exe"
if ($env:GITHUB_REF_TYPE -eq 'tag') {
    $version=$exe.VersionInfo.ProductVersion
    if ($env:GITHUB_REF_NAME -cne "v$version") { throw "Expected tag v$version for this executable" }
}
New-Item -ItemType Directory -Force -Path $Out | Out-Null
Copy-Item -LiteralPath $exe.FullName -Destination "$Out/FlashCopy.exe" -Force
$files=@($exe.FullName,"$Bin/flashcopy-cli.exe",'INSTALL.md','LICENSE')
Compress-Archive -LiteralPath $files -DestinationPath "$Out/FlashCopy-portable.zip" -Force
Get-FileHash "$Out/FlashCopy.exe","$Out/FlashCopy-portable.zip" |
    ForEach-Object { "$($_.Hash)  $(Split-Path $_.Path -Leaf)" } |
    Set-Content "$Out/SHA256SUMS.txt" -Encoding ascii
