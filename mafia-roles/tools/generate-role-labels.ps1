param(
    [string]$Output = (Join-Path $PSScriptRoot '..\main\persian_roles.h'),
    [string]$PreviewPath
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$labels = @('شهروند', 'مافیا', 'دکتر', 'تک تیرانداز', 'کاراگاه', 'پدرخوانده', 'نوستراداموس')
$font = New-Object System.Drawing.Font('Tahoma', 26, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
if ($font.Name -ne 'Tahoma') {
    throw 'Tahoma is required to generate the Persian role labels.'
}
$format = New-Object System.Drawing.StringFormat
$format.FormatFlags = [System.Drawing.StringFormatFlags]::DirectionRightToLeft
$format.Alignment = [System.Drawing.StringAlignment]::Center
$format.LineAlignment = [System.Drawing.StringAlignment]::Center
$source = New-Object System.Text.StringBuilder
[void]$source.AppendLine("#pragma once`n`n#include <stdint.h>`n")
[void]$source.AppendLine('/* Pre-shaped Persian labels; regenerate with tools\generate-role-labels.ps1. */')
[void]$source.AppendLine("typedef struct {`n    unsigned int width, height, stride;`n    const uint8_t *pixels;`n} role_bitmap_t;`n")
$entries = @()
$preview = $null
$previewGraphics = $null
try {
    if ($PreviewPath) {
        $preview = New-Object System.Drawing.Bitmap(240, ($labels.Count * 50))
        $previewGraphics = [System.Drawing.Graphics]::FromImage($preview)
        $previewGraphics.Clear([System.Drawing.Color]::Black)
    }
    for ($index = 0; $index -lt $labels.Count; ++$index) {
        $bitmap = New-Object System.Drawing.Bitmap(216, 48)
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        try {
            $graphics.Clear([System.Drawing.Color]::Black)
            $graphics.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::SingleBitPerPixelGridFit
            $size = $graphics.MeasureString($labels[$index], $font)
            if ($size.Width -gt 212 -or $size.Height -gt 44) {
                throw "Role label $index does not fit the reveal screen."
            }
            $area = New-Object System.Drawing.RectangleF(0, 0, 216, 48)
            $graphics.DrawString($labels[$index], $font, [System.Drawing.Brushes]::White, $area, $format)
            $left = 216
            $right = -1
            $top = 48
            $bottom = -1
            for ($y = 0; $y -lt 48; ++$y) {
                for ($x = 0; $x -lt 216; ++$x) {
                    if ($bitmap.GetPixel($x, $y).R -ge 128) {
                        $left = [Math]::Min($left, $x)
                        $right = [Math]::Max($right, $x)
                        $top = [Math]::Min($top, $y)
                        $bottom = [Math]::Max($bottom, $y)
                    }
                }
            }
            if ($right -lt $left) {
                throw "Role label $index rendered empty."
            }
            $width = $right - $left + 1
            $height = $bottom - $top + 1
            $stride = [int][Math]::Ceiling($width / 8.0)
            [void]$source.AppendLine("static const uint8_t persian_role_$index[] = {")
            for ($y = $top; $y -le $bottom; ++$y) {
                $row = @()
                for ($byte = 0; $byte -lt $stride; ++$byte) {
                    $value = 0
                    for ($bit = 0; $bit -lt 8; ++$bit) {
                        $x = $left + $byte * 8 + $bit
                        if ($x -le $right -and $bitmap.GetPixel($x, $y).R -ge 128) {
                            $value = $value -bor (128 -shr $bit)
                        }
                    }
                    $row += ('0x{0:X2}' -f $value)
                }
                [void]$source.AppendLine('    ' + ($row -join ', ') + ',')
            }
            [void]$source.AppendLine("};`n")
            $entries += "    {$width, $height, $stride, persian_role_$index},"
            if ($previewGraphics) {
                $previewGraphics.DrawImageUnscaled($bitmap, 12, ($index * 50))
            }
            Write-Output "Role ${index}: ${width}x${height}, $($stride * $height) bytes"
        } finally {
            $graphics.Dispose()
            $bitmap.Dispose()
        }
    }
    [void]$source.AppendLine('static const role_bitmap_t persian_roles[] = {')
    [void]$source.AppendLine($entries -join "`n")
    [void]$source.AppendLine('};')
    [System.IO.File]::WriteAllText([System.IO.Path]::GetFullPath($Output), $source.ToString(), [System.Text.Encoding]::ASCII)
    if ($preview) {
        $preview.Save($PreviewPath, [System.Drawing.Imaging.ImageFormat]::Png)
    }
} finally {
    if ($previewGraphics) { $previewGraphics.Dispose() }
    if ($preview) { $preview.Dispose() }
    $format.Dispose()
    $font.Dispose()
}
