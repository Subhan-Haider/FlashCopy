# Verify a downloaded installer without launching it. Supply a signer pin from a trusted channel.
param(
    [Parameter(Mandatory)][string]$Path,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$SHA256,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{40}$')][string]$PublisherThumbprint,
    [Parameter(Mandatory)][version]$InstalledVersion
)
$ErrorActionPreference='Stop'
$file=Get-Item -LiteralPath $Path
if($file.Extension -ine '.exe'){throw 'Select a FlashCopy Setup executable.'}
$stream=[IO.File]::Open($file.FullName,'Open','Read','Read')
try {
    if((Get-FileHash -InputStream $stream -Algorithm SHA256).Hash -ne $SHA256){throw 'SHA-256 mismatch'}
    $signature=Get-AuthenticodeSignature -LiteralPath $file.FullName
    if($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Thumbprint -ne $PublisherThumbprint){
        throw 'Update rejected. Missing, invalid or unexpected publisher signature.'
    }
    $meta=$file.VersionInfo
    if($meta.FileDescription.Trim() -ne 'FlashCopy Setup' -or $meta.ProductName.Trim() -ne 'FlashCopy'){
        throw 'Unexpected product'
    }
    $version=[version]$meta.ProductVersion.Trim()
    if($version -le $InstalledVersion){throw 'A newer version is required'}
    Write-Output "Verified FlashCopy Setup $version. Nothing was executed."
} finally { $stream.Dispose() }
