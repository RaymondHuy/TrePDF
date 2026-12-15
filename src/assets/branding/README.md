# TrePDF application icon

`TrePDF-logo.png` is the approved soft-orange variant of the supplied logo.
Its bamboo background has fewer details, while the white PDF letters and folded
paper corner remain part of the artwork. The exterior is transparent. Keep it
in the repository so packaged apps do not depend on a file in Downloads. The
original supplied image remains in Downloads.

- `TrePDF-logo.png` remains the 1254×1254 master; it is not a runtime resource.
- Qt sets the application icon at startup from `:/trepdf/branding/TrePDF-icon-512.png`.
  This checked-in 512×512 RGBA image supports 256-point icons at 2× DPR.
  On macOS this also sets the Dock icon when CLion or a terminal launches
  `Tre PDF.app/Contents/MacOS/Tre PDF` directly.
- macOS bundles `TrePDF.icns` in `Contents/Resources` and references it through
  `CFBundleIconFile`. It contains standard 16–512 point icons at 1× and 2×.
  Finder uses this icon for the app bundle.
- Windows embeds `TrePDF.ico` through `TrePDF.rc.in`. The ICO contains PNG
  images at 16, 24, 32, 48, 64, 128 and 256 pixels.

The platform icons are resized copies of the transparent PNG; retain RGBA at all
sizes. When replacing the logo, regenerate both platform files from the same
source image and the runtime PNG; ordinary builds use these checked-in assets.
Regenerate the runtime image on macOS with:

```sh
sips -z 512 512 src/assets/branding/TrePDF-logo.png \
  --out src/assets/branding/TrePDF-icon-512.png
```

The runtime PNG has 1,048,576 bytes per RGBA32 buffer, versus 6,290,064 for the
master. These are pixel-buffer sizes, not a prediction of process footprint.

The artwork was edited with the built-in `imagegen` tool using
`transparent_background: true`. Latest edit prompt summary:

> Soften the orange bamboo background and reduce its detail so the icon remains clear at small sizes. Preserve the rounded-square silhouette, white PDF lettering, and white folded paper corner. Keep the exterior transparent with clean edges and no background matte.
