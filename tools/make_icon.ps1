# Erzeugt resources/app.ico (16-256 px, PNG-komprimiert) und resources/app.png
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$res = Join-Path $root 'resources'

function New-IconBitmap([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.TextRenderingHint = 'AntiAliasGridFit'
    $g.Clear([System.Drawing.Color]::Transparent)
    $s = $size / 256.0
    # abgerundetes Quadrat mit Verlauf
    $r = 56 * $s
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rect = New-Object System.Drawing.RectangleF (8 * $s), (8 * $s), (240 * $s), (240 * $s)
    $path.AddArc($rect.X, $rect.Y, $r, $r, 180, 90)
    $path.AddArc($rect.Right - $r, $rect.Y, $r, $r, 270, 90)
    $path.AddArc($rect.Right - $r, $rect.Bottom - $r, $r, $r, 0, 90)
    $path.AddArc($rect.X, $rect.Bottom - $r, $r, $r, 90, 90)
    $path.CloseFigure()
    $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect, ([System.Drawing.Color]::FromArgb(255, 42, 98, 150)), ([System.Drawing.Color]::FromArgb(255, 20, 52, 86)), 90
    $g.FillPath($brush, $path)
    # Dokument
    $doc = New-Object System.Drawing.Drawing2D.GraphicsPath
    $dx = 62 * $s; $dy = 40 * $s; $dw = 132 * $s; $dh = 176 * $s; $fold = 34 * $s
    $doc.AddLine($dx, $dy, $dx + $dw - $fold, $dy)
    $doc.AddLine($dx + $dw - $fold, $dy, $dx + $dw, $dy + $fold)
    $doc.AddLine($dx + $dw, $dy + $fold, $dx + $dw, $dy + $dh)
    $doc.AddLine($dx + $dw, $dy + $dh, $dx, $dy + $dh)
    $doc.CloseFigure()
    $g.FillPath([System.Drawing.Brushes]::White, $doc)
    $foldBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 200, 214, 230))
    $g.FillPolygon($foldBrush, [System.Drawing.PointF[]]@(
        (New-Object System.Drawing.PointF ($dx + $dw - $fold), $dy),
        (New-Object System.Drawing.PointF ($dx + $dw - $fold), ($dy + $fold)),
        (New-Object System.Drawing.PointF ($dx + $dw), ($dy + $fold))))
    if ($size -ge 32) {
        $lineBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 190, 200, 212))
        foreach ($i in 0..2) { $g.FillRectangle($lineBrush, $dx + 20 * $s, $dy + (40 + 22 * $i) * $s, 70 * $s, 9 * $s) }
    }
    # Euro-Plakette
    $accent = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 245, 158, 11))
    $g.FillEllipse($accent, 128 * $s, 128 * $s, 96 * $s, 96 * $s)
    $font = New-Object System.Drawing.Font 'Segoe UI', ([float](60 * $s)), ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
    $sf = New-Object System.Drawing.StringFormat
    $sf.Alignment = 'Center'; $sf.LineAlignment = 'Center'
    $g.DrawString([string][char]0x20AC, $font, [System.Drawing.Brushes]::White, (New-Object System.Drawing.RectangleF (128 * $s), (130 * $s), (96 * $s), (96 * $s)), $sf)
    $g.Dispose()
    return $bmp
}

$sizes = 16, 24, 32, 48, 64, 128, 256
$pngs = @()
foreach ($sz in $sizes) {
    $bmp = New-IconBitmap $sz
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    if ($sz -eq 256) { $bmp.Save((Join-Path $res 'app.png'), [System.Drawing.Imaging.ImageFormat]::Png) }
    $pngs += , $ms.ToArray()
    $bmp.Dispose()
}
$out = New-Object System.IO.MemoryStream
$bw = New-Object System.IO.BinaryWriter $out
$bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $sz = $sizes[$i]; $len = $pngs[$i].Length
    $bw.Write([byte]($(if ($sz -ge 256) { 0 } else { $sz })))
    $bw.Write([byte]($(if ($sz -ge 256) { 0 } else { $sz })))
    $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([UInt16]1); $bw.Write([UInt16]32)
    $bw.Write([UInt32]$len); $bw.Write([UInt32]$offset)
    $offset += $len
}
foreach ($p in $pngs) { $bw.Write($p) }
$bw.Flush()
[System.IO.File]::WriteAllBytes((Join-Path $res 'app.ico'), $out.ToArray())
Write-Host "Icon erzeugt: $(Join-Path $res 'app.ico')"
