[CmdletBinding()]
param(
    [string]$Bin='build-dist',[string]$Out='dist',
    [string]$Compiler=$env:ISCC,
    [string]$Thumbprint=$env:FLASHCOPY_SIGNING_THUMBPRINT,
    [switch]$RequireSigned,[switch]$SkipBuild
)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot\.."
function CheckExit([string]$Step) {
    if ($LASTEXITCODE -ne 0) {throw "$Step failed ($LASTEXITCODE)"}
}
function TestPublisher([string]$Path) {
    $result=Get-AuthenticodeSignature -LiteralPath $Path
    if ($result.Status -ne 'Valid' -or $result.SignerCertificate.Thumbprint -ne $Thumbprint) {
        throw "Invalid or unexpected signature on $Path"
    }
}
try {
    if (!$Compiler) {
        $Compiler=@("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe","${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") |
            Where-Object {Test-Path -LiteralPath $_} | Select-Object -First 1
    }
    if (!$Compiler -or !(Test-Path -LiteralPath $Compiler)) {throw 'Install Inno Setup 6.7 or set ISCC to the compiler path.'}
    if ($RequireSigned -and !$Thumbprint) {throw 'Production builds need a trusted code-signing certificate.'}
    if ($Thumbprint) {
        if ($Thumbprint -notmatch '^[A-Fa-f0-9]{40}$') {throw 'Specify a certificate thumbprint.'}
        $cert=Get-Item "Cert:\CurrentUser\My\$Thumbprint"
        if (!$cert.HasPrivateKey -or $cert.NotAfter -le (Get-Date)) {throw 'Certificate unavailable or expired.'}
        $tool=Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" |
            Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1
        if (!$tool) {throw 'Install Windows SDK SignTool.'}
        $sign=@('sign','/sha1',$Thumbprint,'/fd','SHA256','/tr','http://timestamp.digicert.com','/td','SHA256')
    } else { Write-Warning 'Unsigned review build. Do not publish before legal review and signing.' }
    if (!$SkipBuild) {
        cmake -S . -B $Bin -G Ninja -DCMAKE_BUILD_TYPE=Release
        CheckExit 'Configure'
        cmake --build $Bin --parallel 4
        CheckExit 'Build'
    }
    if (!(Select-String -Path "$Bin/CMakeCache.txt" -Pattern '^CMAKE_BUILD_TYPE:STRING=Release$')) {throw 'Expected Release build'}
    ctest --test-dir $Bin --output-on-failure --no-tests=error
    CheckExit 'Tests'
    $version=(Get-Item "$Bin/FlashCopy.exe").VersionInfo.ProductVersion
    if ($version -notmatch '^\d+\.\d+\.\d+$') {throw 'Missing version'}
    if ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -cne "v$version") {throw "Expected tag v$version"}
    $stage=(New-Item -Type Directory -Path (Join-Path $Bin "package-$([guid]::NewGuid())")).FullName
    $dest=(New-Item -ItemType Directory -Force -Path $Out).FullName
    $binaries=@('FlashCopy.exe','FlashCopyPortable.exe','flashcopy-cli.exe')
    foreach ($name in $binaries) {
        Copy-Item -LiteralPath "$Bin/$name" -Destination $stage
        if ($Thumbprint) {
            & $tool.FullName @sign "$stage\$name"
            CheckExit 'Signing'
            TestPublisher "$stage\$name"
        }
    }
    Copy-Item -LiteralPath installer/verify-update.ps1 -Destination $stage
    $docs=@('verify-update.ps1','EULA.txt','THIRD_PARTY_NOTICES.txt','README.txt','RELEASE_NOTES.txt')
    foreach($name in $docs){Copy-Item -LiteralPath "installer/$name" -Destination $stage}
    Copy-Item LICENSE "$stage/LICENSE.txt"
    $label=if($Thumbprint){'Authenticode signed. Verify the publisher before running.'}else{'UNSIGNED review build. Publisher identity has not been verified.'}
    Add-Content "$stage/RELEASE_NOTES.txt" $label
    Add-Content "$stage/README.txt" $label
    $terms=(Get-Content installer/EULA.txt -Raw)+"`r`n`r`n"+(Get-Content LICENSE -Raw)
    [IO.File]::WriteAllText("$stage\agreement.txt",$terms,[Text.Encoding]::Unicode)
    Add-Type -AssemblyName System.Drawing
    $logo=[Drawing.Image]::FromFile((Resolve-Path installer/flash.png).Path)
    foreach ($large in @($true,$false)) {
        if($large){$w=328;$h=628;$size=182;$name='wizard'}else{$w=110;$h=110;$size=96;$name='mark'}
        $img=[Drawing.Bitmap]::new($w,$h)
        $g=[Drawing.Graphics]::FromImage($img)
        $g.InterpolationMode='HighQualityBicubic'
        $g.SmoothingMode='AntiAlias'
        $g.Clear([Drawing.Color]::White)
        if($large){
            $area=[Drawing.Rectangle]::new(0,0,$w,$h)
            $gradient=[Drawing.Drawing2D.LinearGradientBrush]::new($area,[Drawing.Color]::FromArgb(10,25,57),[Drawing.Color]::FromArgb(13,82,103),65.0)
            $g.FillRectangle($gradient,$area)
            $pen=[Drawing.Pen]::new([Drawing.Color]::FromArgb(56,56,228,205),2)
            foreach($r in 125,155,198,250,320){$g.DrawEllipse($pen,($w/2-$r),($h/2-$r),(2*$r),(2*$r))}
            $pen.Dispose();$gradient.Dispose()
        }
        $g.DrawImage($logo,[int](($w-$size)/2),[int](($h-$size)/2),$size,$size)
        $img.Save("$stage\$name.bmp",[Drawing.Imaging.ImageFormat]::Bmp)
        $img.Dispose();$g.Dispose()
    }
    $logo.Dispose()
    $flags=@('/Qp',"/DPayload=$stage","/O$stage")
    if($Thumbprint){
        $flags+='/DSignRelease'
        $flags+=('/Sfc=$q'+$tool.FullName+'$q '+($sign -join ' ')+' $f')
    }
    & $Compiler @flags installer/FlashCopy.iss
    CheckExit 'Inno Setup'
    if ($Thumbprint){TestPublisher "$stage\FlashCopySetup.exe"}
    $extra=@('FlashCopySetup.exe','LICENSE.txt',"FlashCopySetup-$version-x64.exe","FlashCopyPortable-$version-x64.exe",'FlashCopy-portable.zip')
    foreach($base in 'FlashCopySetup','FlashCopyPortable'){
        Copy-Item "$stage/$base.exe" "$stage/$base-$version-x64.exe"
    }
    $portable=@('FlashCopyPortable.exe','flashcopy-cli.exe','LICENSE.txt')+$docs
    Compress-Archive -LiteralPath ($portable | ForEach-Object {"$stage/$_"}) -DestinationPath "$stage/FlashCopy-portable.zip"
    $payload=$binaries+$docs+$extra
    foreach($name in $payload){Copy-Item -LiteralPath "$stage/$name" -Destination $dest -Force}
    $lines=foreach($name in $payload){"$((Get-FileHash -LiteralPath "$dest/$name").Hash)  $name"}
    [IO.File]::WriteAllText("$dest/SHA256SUMS.txt",($lines -join [char]10)+[char]10,[Text.Encoding]::ASCII)
    Write-Host "Built FlashCopy $version in $dest"
} finally { Pop-Location }
