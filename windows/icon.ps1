# Build PNG-compressed ICO entries directly from the shared Mac artwork.
param([Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$sizes = 16,20,24,28,32,40,48,56,64,80,96,128,256
$source = [Drawing.Bitmap]::FromFile("$PSScriptRoot/../Assets/AppIcon.png")
$writer = [IO.BinaryWriter]::new([IO.File]::Create($Destination))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    foreach ($n in $sizes) {
        $image = [Drawing.Bitmap]::new($n,$n)
        $g = [Drawing.Graphics]::FromImage($image)
        $stream = [IO.MemoryStream]::new()
        try {
            $g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $g.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::Half
            $g.DrawImage($source,[Drawing.Rectangle]::new(0,0,$n,$n))
            $image.Save($stream,[Drawing.Imaging.ImageFormat]::Png)
            $writer.Write([byte]($n % 256))
            $writer.Write([byte]($n % 256))
            $writer.Write([uint16]0)
            $writer.Write([uint16]1)
            $writer.Write([uint16]32)
            $writer.Write([uint32]$stream.Length)
            $writer.Write([uint32]$offset)
            $next = $writer.BaseStream.Position
            $writer.BaseStream.Position = $offset
            $writer.Write($stream.ToArray())
            $offset += $stream.Length
            $writer.BaseStream.Position = $next
        } finally {
            $stream.Dispose()
            $g.Dispose()
            $image.Dispose()
        }
    }
} finally {
    $writer.Dispose()
    $source.Dispose()
}
