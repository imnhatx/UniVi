param(
    [string]$WorkerRoot
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

if ($WorkerRoot) {
    $source = Join-Path $WorkerRoot 'candidate\source'
    $iconOut = Join-Path $WorkerRoot 'artifacts\icon'
} else {
    $source = Join-Path $PSScriptRoot '..\source'
    $iconOut = Join-Path $PSScriptRoot '..\artifacts\icon'
}
[IO.Directory]::CreateDirectory($iconOut) | Out-Null

$primarySvg = @(
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" role="img" aria-labelledby="title">',
    '  <title id="title">Univi black rounded V</title>',
    '  <path d="M12.5 14.5 L32 48 L51.5 14.5" fill="none" stroke="#000000"',
    '        stroke-width="19" stroke-linecap="round" stroke-linejoin="round"/>',
    '</svg>'
) -join [Environment]::NewLine
$darkSvg = @(
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" role="img" aria-labelledby="title">',
    '  <title id="title">Univi white rounded V for dark backgrounds</title>',
    '  <path d="M12.5 14.5 L32 48 L51.5 14.5" fill="none" stroke="#FFFFFF"',
    '        stroke-width="19" stroke-linecap="round" stroke-linejoin="round"/>',
    '</svg>'
) -join [Environment]::NewLine

$utf8 = [Text.UTF8Encoding]::new($false)
[IO.File]::WriteAllText((Join-Path $source 'UniVNI.svg'), $primarySvg + [Environment]::NewLine, $utf8)
[IO.File]::WriteAllText((Join-Path $source 'UniVNI-dark.svg'), $darkSvg + [Environment]::NewLine, $utf8)
[IO.File]::WriteAllText((Join-Path $iconOut 'UniVNI.svg'), $primarySvg + [Environment]::NewLine, $utf8)
[IO.File]::WriteAllText((Join-Path $iconOut 'UniVNI-dark.svg'), $darkSvg + [Environment]::NewLine, $utf8)

$sizes = @(16, 20, 24, 32, 48, 64, 128, 256)

function New-IconBitmap([int]$size, [Drawing.Color]$color) {
    $bitmap = [Drawing.Bitmap]::new($size, $size, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    try {
        $graphics.Clear([Drawing.Color]::Transparent)
        $graphics.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $graphics.CompositingQuality = [Drawing.Drawing2D.CompositingQuality]::HighQuality
        $scale = $size / 64.0
        $points = [Drawing.PointF[]]@(
            [Drawing.PointF]::new([single](12.5 * $scale), [single](14.5 * $scale)),
            [Drawing.PointF]::new([single](32.0 * $scale), [single](48.0 * $scale)),
            [Drawing.PointF]::new([single](51.5 * $scale), [single](14.5 * $scale))
        )
        $pen = [Drawing.Pen]::new($color, [single](19.0 * $scale))
        try {
            $pen.StartCap = [Drawing.Drawing2D.LineCap]::Round
            $pen.EndCap = [Drawing.Drawing2D.LineCap]::Round
            $pen.LineJoin = [Drawing.Drawing2D.LineJoin]::Round
            $graphics.DrawLines($pen, $points)
        } finally {
            $pen.Dispose()
        }
    } finally {
        $graphics.Dispose()
    }
    return $bitmap
}

function Get-PngBytes([Drawing.Bitmap]$bitmap) {
    $stream = [IO.MemoryStream]::new()
    try {
        $bitmap.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
        return ,$stream.ToArray()
    } finally {
        $stream.Dispose()
    }
}

function Write-Ico([string]$path, [Drawing.Color]$color) {
    $frames = [Collections.Generic.List[byte[]]]::new()
    foreach ($size in $sizes) {
        $bitmap = New-IconBitmap $size $color
        try { $frames.Add((Get-PngBytes $bitmap)) } finally { $bitmap.Dispose() }
    }
    $stream = [IO.File]::Open($path, [IO.FileMode]::Create, [IO.FileAccess]::Write, [IO.FileShare]::None)
    $writer = [IO.BinaryWriter]::new($stream)
    try {
        $writer.Write([UInt16]0)
        $writer.Write([UInt16]1)
        $writer.Write([UInt16]$sizes.Count)
        $offset = 6 + 16 * $sizes.Count
        for ($i = 0; $i -lt $sizes.Count; $i++) {
            $size = $sizes[$i]
            $writer.Write([byte]$(if ($size -eq 256) { 0 } else { $size }))
            $writer.Write([byte]$(if ($size -eq 256) { 0 } else { $size }))
            $writer.Write([byte]0)
            $writer.Write([byte]0)
            $writer.Write([UInt16]1)
            $writer.Write([UInt16]32)
            $writer.Write([UInt32]$frames[$i].Length)
            $writer.Write([UInt32]$offset)
            $offset += $frames[$i].Length
        }
        foreach ($frame in $frames) { $writer.Write($frame) }
    } finally {
        $writer.Dispose()
        $stream.Dispose()
    }
}

$primaryIco = Join-Path $source 'UniVNI.ico'
$darkIco = Join-Path $source 'UniVNI-dark.ico'
Write-Ico $primaryIco ([Drawing.Color]::Black)
Write-Ico $darkIco ([Drawing.Color]::White)
[IO.File]::Copy($primaryIco, (Join-Path $iconOut 'UniVNI.ico'), $true)
[IO.File]::Copy($darkIco, (Join-Path $iconOut 'UniVNI-dark.ico'), $true)

function Write-Preview([string]$path, [Drawing.Color]$background, [Drawing.Color]$foreground, [string]$label) {
    $bitmap = [Drawing.Bitmap]::new(512, 512, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    try {
        $graphics.Clear($background)
        $graphics.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $points = [Drawing.PointF[]]@(
            [Drawing.PointF]::new(150, 122),
            [Drawing.PointF]::new(256, 352),
            [Drawing.PointF]::new(362, 122)
        )
        $pen = [Drawing.Pen]::new($foreground, 152)
        try {
            $pen.StartCap = [Drawing.Drawing2D.LineCap]::Round
            $pen.EndCap = [Drawing.Drawing2D.LineCap]::Round
            $pen.LineJoin = [Drawing.Drawing2D.LineJoin]::Round
            $graphics.DrawLines($pen, $points)
        } finally {
            $pen.Dispose()
        }
        $font = [Drawing.Font]::new('Segoe UI', 22)
        $textColor = if ($background.R -gt 128) { [Drawing.Color]::FromArgb(30,30,30) } else { [Drawing.Color]::White }
        $brush = [Drawing.SolidBrush]::new($textColor)
        try { $graphics.DrawString($label, $font, $brush, [Drawing.PointF]::new(18, 18)) } finally { $brush.Dispose(); $font.Dispose() }
    } finally {
        $graphics.Dispose()
    }
    try { $bitmap.Save($path, [Drawing.Imaging.ImageFormat]::Png) } finally { $bitmap.Dispose() }
}

function Write-CombinedPreview([string]$path) {
    $bitmap = [Drawing.Bitmap]::new(1024, 512, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $light = [Drawing.Image]::FromFile((Join-Path $iconOut 'preview-light.png'))
    $dark = [Drawing.Image]::FromFile((Join-Path $iconOut 'preview-dark.png'))
    try {
        $graphics.DrawImage($light, 0, 0, 512, 512)
        $graphics.DrawImage($dark, 512, 0, 512, 512)
    } finally {
        $light.Dispose()
        $dark.Dispose()
        $graphics.Dispose()
    }
    try { $bitmap.Save($path, [Drawing.Imaging.ImageFormat]::Png) } finally { $bitmap.Dispose() }
}

Write-Preview (Join-Path $iconOut 'preview-light.png') ([Drawing.Color]::FromArgb(243,243,243)) ([Drawing.Color]::Black) 'Black primary / light tray'
Write-Preview (Join-Path $iconOut 'preview-dark.png') ([Drawing.Color]::FromArgb(32,32,32)) ([Drawing.Color]::White) 'White contrast / dark tray'
Write-CombinedPreview (Join-Path $iconOut 'preview-light-dark.png')

function Get-RelativeLuminance([int]$r, [int]$g, [int]$b) {
    $channels = @($r, $g, $b) | ForEach-Object {
        $v = $_ / 255.0
        if ($v -le 0.03928) { $v / 12.92 } else { [Math]::Pow(($v + 0.055) / 1.055, 2.4) }
    }
    return 0.2126 * $channels[0] + 0.7152 * $channels[1] + 0.0722 * $channels[2]
}
function Get-ContrastRatio($l1, $l2) {
    $high = [Math]::Max($l1, $l2)
    $low = [Math]::Min($l1, $l2)
    return [Math]::Round(($high + 0.05) / ($low + 0.05), 2)
}
$black = Get-RelativeLuminance 0 0 0
$white = Get-RelativeLuminance 255 255 255
$lightBg = Get-RelativeLuminance 243 243 243
$darkBg = Get-RelativeLuminance 32 32 32
$metadata = [ordered]@{
    icon = 'UniVNI.ico'
    png_sizes = $sizes
    transparent_background = $true
    shape = 'thick rounded V, round caps and rounded bottom join'
    primary = [ordered]@{ rgba = '#000000'; background = '#F3F3F3'; contrast_ratio = (Get-ContrastRatio $black $lightBg) }
    dark_contrast = [ordered]@{ rgba = '#FFFFFF'; background = '#202020'; contrast_ratio = (Get-ContrastRatio $white $darkBg) }
    unsuitable_cross_mode = [ordered]@{ black_on_dark = (Get-ContrastRatio $black $darkBg); white_on_light = (Get-ContrastRatio $white $lightBg) }
    resource_variant = 'UniVNI.ico (black, resource 101 and installer)'
    supplied_contrast_variant = 'UniVNI-dark.ico (white, artifact only until runtime theme selection is reviewed)'
}
$json = $metadata | ConvertTo-Json -Depth 8
[IO.File]::WriteAllText((Join-Path $iconOut 'icon-contrast.json'), $json + [Environment]::NewLine, $utf8)

$bytes = [IO.File]::ReadAllBytes($primaryIco)
$count = [BitConverter]::ToUInt16($bytes, 4)
$actualSizes = for ($i = 0; $i -lt $count; $i++) {
    $w = [int]$bytes[6 + 16 * $i]; if ($w -eq 0) { $w = 256 }
    $h = [int]$bytes[7 + 16 * $i]; if ($h -eq 0) { $h = 256 }
    [pscustomobject]@{ width = $w; height = $h; bits = [BitConverter]::ToUInt16($bytes, 12 + 16 * $i) }
}
[ordered]@{
    ico = $primaryIco
    sha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $primaryIco).Hash
    frames = $actualSizes
    previews = @('preview-light.png','preview-dark.png','preview-light-dark.png')
} | ConvertTo-Json -Depth 6
