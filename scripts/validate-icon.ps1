param(
    [string]$WorkerRoot
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

if ($WorkerRoot) {
    $source = Join-Path $WorkerRoot 'candidate\source'
    $iconDir = Join-Path $WorkerRoot 'artifacts\icon'
} else {
    $source = Join-Path $PSScriptRoot '..\source'
    $iconDir = Join-Path $PSScriptRoot '..\artifacts\icon'
}
$sizes = @(16,20,24,32,48,64,128,256)
$errors = [Collections.Generic.List[string]]::new()
$frames = [Collections.Generic.List[object]]::new()

function Check([bool]$condition, [string]$message) {
    if (-not $condition) { $errors.Add($message) }
}

function Load-Bitmap([byte[]]$bytes) {
    $stream = [IO.MemoryStream]::new($bytes, $false)
    try { return [Drawing.Bitmap]::new($stream) } finally { $stream.Dispose() }
}

foreach ($variant in @(
    @{ name = 'UniVNI.ico'; r = 0; g = 0; b = 0 },
    @{ name = 'UniVNI-dark.ico'; r = 255; g = 255; b = 255 }
)) {
    $sourceIcon = Join-Path $source $variant.name
    $artifactIcon = Join-Path $iconDir $variant.name
    Check (Test-Path -LiteralPath $sourceIcon) "missing source icon: $sourceIcon"
    Check (Test-Path -LiteralPath $artifactIcon) "missing artifact icon: $artifactIcon"
    if (-not (Test-Path -LiteralPath $sourceIcon) -or -not (Test-Path -LiteralPath $artifactIcon)) { continue }
    $sourceHash = (Get-FileHash -LiteralPath $sourceIcon -Algorithm SHA256).Hash
    $artifactHash = (Get-FileHash -LiteralPath $artifactIcon -Algorithm SHA256).Hash
    Check ($sourceHash -eq $artifactHash) "source/artifact icon hash mismatch: $($variant.name)"
    $bytes = [IO.File]::ReadAllBytes($sourceIcon)
    $count = [BitConverter]::ToUInt16($bytes, 4)
    Check ([BitConverter]::ToUInt16($bytes, 0) -eq 0) "ICO reserved field is not zero: $($variant.name)"
    Check ([BitConverter]::ToUInt16($bytes, 2) -eq 1) "ICO type is not 1: $($variant.name)"
    Check ($count -eq $sizes.Count) "ICO frame count mismatch: $($variant.name)"
    for ($i = 0; $i -lt $count; $i++) {
        $entry = 6 + 16 * $i
        $w = [int]$bytes[$entry]; if ($w -eq 0) { $w = 256 }
        $h = [int]$bytes[$entry + 1]; if ($h -eq 0) { $h = 256 }
        $bits = [BitConverter]::ToUInt16($bytes, $entry + 6)
        $length = [BitConverter]::ToUInt32($bytes, $entry + 8)
        $offset = [BitConverter]::ToUInt32($bytes, $entry + 12)
        Check ($w -eq $sizes[$i] -and $h -eq $sizes[$i]) "unexpected ICO dimensions at frame $i in $($variant.name)"
        Check ($bits -eq 32) "unexpected ICO bit depth at frame $i in $($variant.name)"
        Check ($offset + $length -le $bytes.Length) "ICO frame extends beyond file at frame $i in $($variant.name)"
        $png = New-Object byte[] $length
        [Array]::Copy($bytes, [int]$offset, $png, 0, [int]$length)
        $signature = @(137,80,78,71,13,10,26,10)
        $pngOk = $true
        for ($p = 0; $p -lt $signature.Count; $p++) { if ($png[$p] -ne $signature[$p]) { $pngOk = $false } }
        Check $pngOk "frame $i is not PNG in $($variant.name)"
        $bitmap = Load-Bitmap $png
        try {
            Check ($bitmap.Width -eq $w -and $bitmap.Height -eq $h) "decoded PNG dimensions mismatch at frame $i in $($variant.name)"
            $pixel = $bitmap.GetPixel([int]([Math]::Floor($w * 12.5 / 64.0)), [int]([Math]::Floor($h * 14.5 / 64.0)))
            Check ($pixel.A -ge 240) "stroke endpoint is unexpectedly transparent at frame $i in $($variant.name)"
            Check ([Math]::Abs($pixel.R - $variant.r) -le 4 -and [Math]::Abs($pixel.G - $variant.g) -le 4 -and [Math]::Abs($pixel.B - $variant.b) -le 4) "stroke color mismatch at frame $i in $($variant.name)"
            $corner = $bitmap.GetPixel(0, 0)
            Check ($corner.A -eq 0) "background corner is not transparent at frame $i in $($variant.name)"
            $joined = $bitmap.GetPixel([int]([Math]::Floor($w / 2.0)), [int]([Math]::Floor($h * 48.0 / 64.0)))
            Check ($joined.A -ge 240) "rounded join center is unexpectedly transparent at frame $i in $($variant.name)"
        } finally { $bitmap.Dispose() }
        if ($variant.name -eq 'UniVNI.ico') {
            $frames.Add([pscustomobject]@{ width = $w; height = $h; bits = $bits; png_sha256_prefix = ([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($png)) -replace '-','').Substring(0,16) })
        }
    }
}

foreach ($svgName in @('UniVNI.svg','UniVNI-dark.svg')) {
    $svg = [IO.File]::ReadAllText((Join-Path $source $svgName), [Text.Encoding]::UTF8)
    Check ($svg -match 'viewBox="0 0 64 64"') "SVG viewBox mismatch: $svgName"
    Check ($svg -match 'stroke-width="19"') "SVG stroke width mismatch: $svgName"
    Check ($svg -match 'stroke-linecap="round"') "SVG line cap mismatch: $svgName"
    Check ($svg -match 'stroke-linejoin="round"') "SVG line join mismatch: $svgName"
    Check ($svg -notmatch '<rect') "SVG contains an opaque background rectangle: $svgName"
}

foreach ($previewName in @('preview-light.png','preview-dark.png','preview-light-dark.png')) {
    $previewPath = Join-Path $iconDir $previewName
    Check (Test-Path -LiteralPath $previewPath) "missing preview: $previewName"
    if (Test-Path -LiteralPath $previewPath) {
        $preview = [Drawing.Image]::FromFile($previewPath)
        try {
            $expectedWidth = if ($previewName -eq 'preview-light-dark.png') { 1024 } else { 512 }
            Check ($preview.Width -eq $expectedWidth -and $preview.Height -eq 512) "preview dimensions mismatch: $previewName"
        } finally { $preview.Dispose() }
    }
}

$contrastPath = Join-Path $iconDir 'icon-contrast.json'
Check (Test-Path -LiteralPath $contrastPath) 'missing icon contrast metadata'
if (Test-Path -LiteralPath $contrastPath) {
    $contrast = Get-Content -LiteralPath $contrastPath -Raw -Encoding UTF8 | ConvertFrom-Json
    Check ($contrast.primary.contrast_ratio -ge 4.5) 'primary icon contrast is below 4.5:1'
    Check ($contrast.dark_contrast.contrast_ratio -ge 4.5) 'dark contrast variant is below 4.5:1'
    Check ([string]::Join(',', $contrast.png_sizes) -eq [string]::Join(',', $sizes)) 'reported PNG sizes mismatch'
}

[ordered]@{
    ok = ($errors.Count -eq 0)
    errors = @($errors)
    source_icon_sha256 = (Get-FileHash -LiteralPath (Join-Path $source 'UniVNI.ico') -Algorithm SHA256).Hash
    dark_icon_sha256 = (Get-FileHash -LiteralPath (Join-Path $source 'UniVNI-dark.ico') -Algorithm SHA256).Hash
    previews = @('preview-light-dark.png','preview-light.png','preview-dark.png')
    frames = @($frames)
} | ConvertTo-Json -Depth 8
if ($errors.Count -ne 0) { exit 1 }
