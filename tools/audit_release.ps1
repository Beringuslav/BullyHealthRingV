[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()]
    [string] $BinaryPath,

    [string] $ReportPath
)

$ErrorActionPreference = 'Stop'

$resolvedPath = (Resolve-Path -LiteralPath $BinaryPath).Path
$item = Get-Item -LiteralPath $resolvedPath
if ($item.Length -lt 256) {
    throw "File is too small to be a valid PE image: $resolvedPath"
}

$stream = [System.IO.File]::OpenRead($resolvedPath)
try {
    $reader = [System.IO.BinaryReader]::new($stream)
    if ($reader.ReadUInt16() -ne 0x5A4D) {
        throw 'Missing DOS MZ signature.'
    }

    $stream.Position = 0x3C
    $peOffset = $reader.ReadInt32()
    if ($peOffset -lt 64 -or $peOffset -gt ($stream.Length - 6)) {
        throw 'Invalid PE header offset.'
    }

    $stream.Position = $peOffset
    if ($reader.ReadUInt32() -ne 0x00004550) {
        throw 'Missing PE signature.'
    }

    $machine = $reader.ReadUInt16()
}
finally {
    $stream.Dispose()
}

$machineName = switch ($machine) {
    0x8664 { 'AMD64 (x64)' }
    0x014c { 'I386 (x86)' }
    0xAA64 { 'ARM64' }
    default { 'Unknown (0x{0:X4})' -f $machine }
}

if ($machine -ne 0x8664) {
    throw "Expected a Windows x64 PE binary; found $machineName."
}

$signature = Get-AuthenticodeSignature -LiteralPath $resolvedPath
$version = $item.VersionInfo
$report = [ordered]@{
    File              = $item.Name
    FullPath          = $resolvedPath
    SizeBytes         = $item.Length
    Architecture      = $machineName
    SHA256            = (Get-FileHash -LiteralPath $resolvedPath -Algorithm SHA256).Hash
    Authenticode      = [string]$signature.Status
    SignerSubject     = if ($signature.SignerCertificate) { $signature.SignerCertificate.Subject } else { $null }
    SignatureMessage  = $signature.StatusMessage
    ProductName       = $version.ProductName
    FileDescription   = $version.FileDescription
    FileVersion       = $version.FileVersion
    AuditedAtUtc      = [DateTime]::UtcNow.ToString('o')
    Notice            = 'Identity/integrity audit only; this is not a malware scan or a clean-antivirus certification.'
}

$json = $report | ConvertTo-Json -Depth 4
Write-Output $json

if ($ReportPath) {
    $reportDirectory = Split-Path -Parent $ReportPath
    if ($reportDirectory -and !(Test-Path -LiteralPath $reportDirectory)) {
        New-Item -ItemType Directory -Path $reportDirectory -Force | Out-Null
    }
    Set-Content -LiteralPath $ReportPath -Value $json -Encoding UTF8
}
