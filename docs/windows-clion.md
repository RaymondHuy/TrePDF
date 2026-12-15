# Windows / CLion setup

This local setup uses Qt 6.12.0 MinGW x64 and GCC 15.1.0.
CMake configuration and the application build have been verified with the
paths below. An offscreen startup check loaded the application for 12 seconds
without errors. The preset builds the application only; the full feature test
suite has not been run on Windows.

## Local toolchain

| Setting | Path |
| --- | --- |
| Qt prefix | `E:/Qt/6.12.0/mingw_64` |
| GCC / G++ / windres | `E:/Qt/Tools/mingw1510_64/bin` |
| CMake | `E:/App/CLion 2026.1.2/bin/cmake/win/x64/bin/cmake.exe` |
| Ninja | `E:/App/CLion 2026.1.2/bin/ninja/win/x64/ninja.exe` |
| ZLIB root | `E:/Qt/Tools/mingw1510_64/x86_64-w64-mingw32` |
| OCR root | `<repo>/_deps/windows/ocr-mingw1510` |

Use the MinGW Qt kit with this compiler. The separate `msvc2022_64` Qt kit
requires an MSVC toolchain and is not used by this preset. ZLIB headers and
the static library are already provided by the MinGW 15.1 sysroot.
The Qt kit's compiler runtime DLLs must match GCC 15.1; this installation
includes them. Qt TaskTree is also installed for Qt 6.12's QML dependencies.

`CMakeUserPresets.json` contains the machine-specific preset
`windows-clion-debug`, displayed as **Windows Qt 6.12.0 Debug**. It sets the
tool paths, dependency roots, a build-local PATH, and `BUILD_TESTING=OFF`.
The existing test suite includes Unix-specific code and is not enabled by
this application setup. The preset, `.idea/`, `_deps/`, and
`cmake-build-windows-qt612-debug/` are ignored by Git. This build directory
is separate from the old Qt 6.10/GCC 13 build to avoid reusing cached Qt module
paths or compiler checks. The profile name stays unchanged, so existing
run configurations continue to use it.

## Local PDF dependencies

Keep Windows packages separate from the checked-in macOS libraries:

```text
_deps/windows/
  downloads/
    pdfium-v8-win-x64.tgz
    qpdf-12.4.1-mingw64.zip
  pdfium/
    include/fpdfview.h
    lib/pdfium.dll.lib
    bin/pdfium.dll
  qpdf-package/qpdf-12.4.1-mingw64/
    include/qpdf/qpdf-c.h
    lib/libqpdf.a
    bin/qpdf30.dll
  ocr-mingw1510/
    include/tesseract/baseapi.h
    lib/libtesseract.a
    lib/libleptonica.a
    share/tessdata/
```

The checked-in `third_party/ocr` libraries are macOS arm64. The Windows
preset uses a separate native MinGW OCR package; build it with
`scripts/build-ocr.py --windows-toolchain mingw` as documented in
[`third_party/ocr/README.md`](../third_party/ocr/README.md). Its compiler and
zlib must match the toolchain above.

The downloaded packages and SHA-256 hashes are:

- [PDFium 160.0.8193.0, Windows x64 with V8/XFA](https://github.com/bblanchon/pdfium-binaries/releases/download/chromium%2F8193/pdfium-v8-win-x64.tgz):
  `54417c9d6dd95bb3ece1afe752201e976b4156db1b4e82657bffc1592df12778`
- [qpdf 12.4.1, MinGW x64](https://github.com/qpdf/qpdf/releases/download/v12.4.1/qpdf-12.4.1-mingw64.zip):
  `6a47eeddc8ff712a6e003314daae25569402c6e904ba82b7b9181d7b0301b689`

Verify replacement downloads with PowerShell `Get-FileHash -Algorithm SHA256`.
The PDFium V8 package preserves the V8/XFA build options used on macOS.
libxlsxwriter continues to build from its vendored 1.2.4 source. Its missing
upstream `dev/release/pkg-config.txt` template was restored: the repository's
general `[Rr]elease/` ignore rule had excluded that required CMake input, and
a narrow exception now keeps it in the repository.

## Configure and build

Run from the repository root in PowerShell:

```powershell
$trepdfCMake = 'E:/App/CLion 2026.1.2/bin/cmake/win/x64/bin/cmake.exe'
& $trepdfCMake --preset windows-clion-debug
& $trepdfCMake --build --preset windows-clion-debug
```

The executable is `cmake-build-windows-qt612-debug/Tre PDF.exe`. After linking,
the Windows deployment helper copies PDFium and qpdf DLLs and runs the Qt
kit's `windeployqt` to deploy Qt libraries, QML imports, plugins, and compiler
runtime beside the executable. It uses the compiler runtime selected by Qt,
avoiding the extra runtime copies shipped in qpdf's portable package.
Application translations remain embedded.

The Windows application target defines `NOMINMAX` to prevent Windows headers
from interfering with standard C++ `min`/`max` calls. On Windows-hosted MinGW,
the icon/version resource uses `windres --use-temp-file` so compiler paths
containing spaces, such as the CLion installation above, work during preprocessing.
The resource is built in a separate object target so C++ dependency include paths
(including the zlib sysroot) do not reach windres's argument parser.

In CLion:

1. Open this repository and reload the CMake project.
2. Go to **Settings > Build, Execution, Deployment > CMake** and enable the
   imported **Windows Qt 6.12.0 Debug** preset. Disable the old unconfigured
   default Debug profile if CLion still tries to load it.
3. Choose the `trepdf` run target with that CMake profile, then Build / Run.

If local installation paths change, update `CMakeUserPresets.json` and reload
CMake. No global PATH or shared Mac Qt path needs to change.

## HTML to PDF

Windows desktop uses the Evergreen Microsoft Edge WebView2 Runtime (122.0.2365.46
or newer). Install or update the runtime if prompted when converting. The app
ships the small SDK loader beside the executable. The Qt Quick renderer and
the installed Edge browser profile are independent of HTML conversion.
[Microsoft WebView2 Runtime distribution](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution).

CMake downloads Microsoft.Web.WebView2 1.0.3650.58 from NuGet and checks its
SHA-256. For an offline build, place the original
`microsoft.web.webview2.1.0.3650.58.nupkg` under `_deps/windows/downloads/`.
Both MinGW and MSVC use the same native SDK. Release packaging installs
`WebView2Loader.dll` and the SDK license and notices.

Each conversion creates a temporary InPrivate browser and a hidden native
window on the Qt GUI thread. Local HTML is served from a private intercepted
origin. The optional folder grant permits relative images, styles and fonts.
Local JavaScript starts disabled, independently of the website setting. Enabling
it permits inline scripts and, with the folder grant, relative `.js` and `.mjs`
files. The online asset setting excludes scripts.
Read handles are checked against their expected paths before reading.
Static websites use the shared downloader, while script-enabled websites
navigate in WebView2. Page preparation runs in an isolated scripting world.
Printing writes a staging PDF, then the shared worker validates it with PDFium
and atomically publishes it.

The controller has a 90-second deadline for loading and printing. The main
HTML and each local asset are limited to 16 MiB. The renderer limits resource
requests to 512, resource data to 64 MiB, and main-document redirects to five.
On JavaScript-enabled sites, WebView2 skips video streams and reporting requests.
After navigation, once 256 requests including at least 64 background requests
have been admitted, it reserves the remaining slots for images, CSS and fonts.
Extra subresources are blocked without discarding the loaded page. Late content
may be absent on busy sites.
Publication accepts at most 10,000 pages and 256 MiB of PDF data.

To run the focused regression suite from PowerShell with the Qt kit above:

```powershell
$env:Path = "E:/Qt/Tools/mingw1510_64/bin;E:/Qt/6.12.0/mingw_64/bin;$env:Path"
$env:QT_PLUGIN_PATH = 'E:/Qt/6.12.0/mingw_64/plugins'
$trepdfCMake = 'E:/App/CLion 2026.1.2/bin/cmake/win/x64/bin/cmake.exe'
& $trepdfCMake --preset windows-clion-debug -B build/html-debug -DBUILD_TESTING=ON
& $trepdfCMake --build build/html-debug --target trepdf_html_tests --parallel 4
ctest --test-dir build/html-debug -R '^HtmlToPdfTests$' --output-on-failure
```

The automated website fixtures run on loopback. For a separate visual check,
set `TREPDF_HTML_SAMPLE_URL` and `TREPDF_HTML_SAMPLE_DIR` to an HTTP(S) URL and
an existing empty absolute output directory, then run
`build/html-debug/trepdf_html_tests.exe websiteSamples`. This writes A4 and A3
portrait PDFs with 15 mm margins and a continuous Web page (Auto) PDF, each
with JavaScript both off and on.

## Local release package

`pipelines/build-windows.ps1` uses the separate MSVC Qt kit. With no override,
it selects `E:/Qt/6.12.0/msvc2022_64` when installed; `-QtRoot` and
`QT_ROOT_DIR` still take precedence. It prefers Visual Studio 2022 and also
accepts Visual Studio 2026, including Insiders, with x64 C++ tools and a
Windows SDK. Python 3.12+ x64, CMake and Ninja must be available on PATH.

```powershell
.\pipelines\build-windows.ps1 -CheckOnly
.\pipelines\build-windows.ps1
```

The script prepares its own MSVC PDF/OCR dependencies and deploys the application
to `artifacts/local/windows-x64/TrePDF-<version>-windows-x64/`. Open
`bin/Tre PDF.exe` inside that folder. Keep the complete folder together, including
Qt/PDF libraries, plugins, OCR data, licenses, `VERSION`, and `build-info.json`.
The script checks startup before reporting success and creates no ZIP or archive
checksum. Its build and dependencies are separated by Qt version under
`build/local/` and `_deps/local/`, independently of the CLion MinGW preset.

Automatic versions still account for existing application folders, older ZIP
outputs, and old `build/local-stage/windows-x64/` folders. Existing versions
are not overwritten, including folders left by an interrupted build.

## Saving an open PDF on Windows

`PDFiumDocument` owns the PDFium handle together with a custom Windows reader
opened with `FILE_SHARE_DELETE`. Main, form/preview, scan, export, and save
documents use this owner under their existing PDFium process lock. Replacing
the path leaves each old reader attached to the original file until its owner
closes it; reopening reads the new saved file.

`PDFAtomicSaveFile` retains `QSaveFile` staging and cancellation checks. On
Windows it commits that stage to the final path with `FileRenameInfoEx`
(`REPLACE_IF_EXISTS | POSIX_SEMANTICS`), because Qt's `MoveFileEx` replacement
still fails for live readers even when they share deletion. Unsupported
filesystems fall back to the ordinary atomic rename; there is no delete-first
or direct-write fallback. External readers that deny delete sharing and
read-only destinations still fail safely, leaving drafts available for retry.
PDF content/form/encryption stages use temporary directories rather than
retained `QTemporaryFile` handles that would also prevent replacement.

The custom PDFium access length is 32 bits on Windows. Files larger than 4 GiB
keep the native reader and its same-path save limitation. Non-Windows readers
keep PDFium's native loader and saves delegate directly to `QSaveFile`.

See `tests/windows-save/README.md` for the standalone reader/writer regressions
and the application-level Save/Save As, form, password, and page-four probes.

## macOS isolation

The preset is restricted to a Windows host. Windows DLL import and deployment
logic is guarded by `WIN32`; existing non-Windows imported-library behavior
and the `APPLE` bundle steps remain intact. The Mac Qt default and the checked-in
`third_party/pdfium` and `third_party/qpdf` arm64 dylibs are unchanged. Windows
dependencies and build output stay in the separate ignored directories above.
