# PicoOS Brand Contract

The project and firmware are named **PicoOS**. The visual wordmark is always
rendered as **PicOS**.

## Wordmark construction

- `Pic` is electric cobalt blue.
- `OS` is vivid warm orange.
- The capital `O` is the transition point: its main face is orange with a
  visible offset cobalt-blue shadow or echo behind it.
- The intended character is optimistic early-2000s consumer technology:
  forward-leaning, chunky, glossy, lightly beveled, and energetic.
- Keep the silhouette and color split legible on the PicoCalc's 320x320 display.
- Do not render the visual logo as plain `PicoOS`, all one color, or without the
  two-color `O` treatment.

`picos-wordmark-master.png` is the transparent high-resolution master. The
hardware-check header uses compact text. After the checks, normal startup shows
the original artwork centered on black for two seconds before the launcher.
Safe mode goes straight from checks to the launcher. Waking from standby
resumes the existing screen.

The firmware embeds `picos-startup.pal8` (288 × 70, top-down indices followed
by a 256-entry BGRA palette). It draws one scanline at a time. Normal builds
use the checked-in asset. To regenerate it from the master with FFmpeg 8,
run this in PowerShell from the repository root:

```powershell
$filter = 'crop=1856:448:74:175,format=gbrap,premultiply=inplace=1,format=gbrp,scale=288:70:flags=lanczos,split[a][b];[a]palettegen=reserve_transparent=0[pal];[b][pal]paletteuse=dither=bayer:bayer_scale=4'
ffmpeg -v error -y -i assets/branding/picos-wordmark-master.png -filter_complex $filter -frames:v 1 -pix_fmt pal8 -f rawvideo assets/branding/picos-startup.pal8
```

The product name remains `PicoOS` in prose, filenames, firmware metadata, and
technical identifiers. `PicOS` is the stylized display wordmark only.
