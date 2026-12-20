param([string]$Bin="build", [string]$Out="dist")
$ErrorActionPreference="Stop"
Push-Location "$PSScriptRoot\.."
try {
    $sdk=Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\makeappx.exe" |
        Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1
    if (!$sdk) {throw "Install the Windows SDK with MakeAppx.exe."}
    $stage=New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
    $assets=New-Item -ItemType Directory -Path "$stage\Assets"
    Copy-Item -LiteralPath "$Bin\FlashCopy.exe","installer\AppxManifest.xml","LICENSE" -Destination $stage.FullName
    Add-Type -AssemblyName System.Drawing
    $icon=[System.Drawing.Image]::FromFile((Resolve-Path installer/flash.png).Path)
    try {
        foreach($logo in @{StoreLogo=50;Small=44;Medium=150}.GetEnumerator()){
            $bitmap=[System.Drawing.Bitmap]::new($icon,$logo.Value,$logo.Value)
            try { $bitmap.Save("$assets\$($logo.Key).png",[System.Drawing.Imaging.ImageFormat]::Png) }
            finally { $bitmap.Dispose() }
        }
    } finally { $icon.Dispose() }
    New-Item -ItemType Directory -Force -Path $Out | Out-Null
    & $sdk.FullName pack /d $stage.FullName /p "$Out\FlashCopy.msix" /o
    if ($LASTEXITCODE) {throw "MSIX packaging failed."}
} finally {
    Pop-Location
    if ($stage -and $stage.Parent.FullName -eq (Get-Item $env:TEMP).FullName -and $stage.Name -match '^[a-f0-9-]{36}$') {
        Remove-Item -LiteralPath $stage.FullName -Recurse -Force
    }
}
