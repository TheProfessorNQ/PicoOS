[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Source,
    [Parameter(Mandatory)] [string]$Destination
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$sourcePath = (Resolve-Path -LiteralPath $Source).Path
$destinationPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath(
    $Destination)
if ([string]::Equals($sourcePath, $destinationPath, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a separate output file for the packed image.'
}
$bitmap = [Drawing.Bitmap]::new($sourcePath)
try {
    if ($bitmap.Width -gt 1024 -or $bitmap.Height -gt 1024) {
        throw 'The image must be at most 1024 pixels wide and 1024 pixels tall.'
    }
    $palette = [Collections.Generic.List[Drawing.Color]]::new()
    $indices = [Collections.Generic.Dictionary[int, int]]::new()
    $stride = ($bitmap.Width + 1) -shr 1
    $packed = [byte[]]::new($stride * $bitmap.Height)
    $transparent = 255
    for ($row = 0; $row -lt $bitmap.Height; ++$row) {
        for ($column = 0; $column -lt $bitmap.Width; ++$column) {
            $color = $bitmap.GetPixel($column, $row)
            if ($color.A -eq 0) {
                $color = [Drawing.Color]::FromArgb(0, 0, 0, 0)
            } elseif ($color.A -ne 255) {
                throw "Pixel ($column, $row) uses partial transparency. Use fully transparent or opaque pixels."
            }
            $key = $color.ToArgb()
            $index = 0
            if (-not $indices.TryGetValue($key, [ref]$index)) {
                if ($palette.Count -eq 16) {
                    throw 'Reduce the source to at most 16 colors, including transparency.'
                }
                $index = $palette.Count
                $palette.Add($color)
                $indices.Add($key, $index)
                if ($color.A -eq 0) { $transparent = $index }
            }
            $offset = $row * $stride + ($column -shr 1)
            $shift = if (($column -band 1) -eq 0) { 4 } else { 0 }
            $packed[$offset] = $packed[$offset] -bor ($index -shl $shift)
        }
    }

    $output = [Collections.Generic.List[byte]]::new()
    $output.AddRange([Text.Encoding]::ASCII.GetBytes('PIM4'))
    $output.AddRange([byte[]](
        ($bitmap.Width -band 255), ($bitmap.Width -shr 8),
        ($bitmap.Height -band 255), ($bitmap.Height -shr 8),
        $palette.Count, $transparent
    ))
    foreach ($color in $palette) { $output.AddRange([byte[]]($color.R, $color.G, $color.B)) }
    $output.AddRange($packed)
    [IO.File]::WriteAllBytes($destinationPath, $output.ToArray())
} finally {
    $bitmap.Dispose()
}
