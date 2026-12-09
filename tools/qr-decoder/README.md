# Offline QR decoder

Windows-only helper for the **Import Old QR Image** action in
`Generate QR Code.jsx`. macOS uses the Swift/Vision path and is not affected.

## Shipped binary

`lib/OzoQrDecode.exe` (about 2 MB) is the native build. It is copied to the two
generated script folders by `tools/build-qr-decoder.ps1` (and staged by
`build-release.ps1` like every other `lib/` file).

The old PowerShell path (`lib/decode-qr.ps1` + `lib/zxing.dll`) is kept as a
fallback. The script uses it when the exe is missing or when the exe/job paths
are not ASCII, because the `.cmd` runner cannot carry Unicode paths.

## Interface

Both the native and managed implementations understand the same arguments:

```
OzoQrDecode.exe -Job <utf8-job-file>
OzoQrDecode.exe -ImagePath <image> -OutputPath <result> [-MaxSide <px>]
```

The job file has two lines: the image path, then the result path. UTF-8 with or
without a BOM is accepted. This keeps Unicode (e.g. Khmer) filenames off the
`cmd.exe` command line.

The result file is written atomically (`.partial` + rename) and contains
`OK:<base64-utf8>` or `ERROR:<base64-utf8>`, matching `decode-qr.ps1`. Exit code
is `0` on success and `2` on failure.

## Rebuilding

Native (default, needs git + cmake + ninja + MinGW-w64 g++ on PATH):

```powershell
powershell -ExecutionPolicy Bypass -File tools/build-qr-decoder.ps1
```

Managed fallback (needs the .NET SDK; larger and slower):

```powershell
powershell -ExecutionPolicy Bypass -File tools/build-qr-decoder.ps1 -Target managed
```

The native build pins ZXing-C++ v2.3.0 in `tools/qr-decoder/.build/` (ignored).
It configures with `-DCOMPILER_KNOWS_Os=OFF`: upstream builds `Barcode.cpp` with
`-Os`, and GCC 16's size-optimized path then references a `basic_string`
move-constructor symbol its bundled libstdc++ does not define.

True NativeAOT for the managed build was not used because this machine has no
MSVC linker/Windows SDK; pass `-p:PublishAot=true` to `dotnet publish` on a
machine that does.

## Measured on this machine

| Input | Native | Old PowerShell |
| --- | --- | --- |
| 1000 px QR, direct | ~19 ms | ~650 ms |
| 1000 px through `.cmd` + job file | ~35-65 ms | ~650 ms |
| 4000 px QR | ~140 ms | ~900 ms |
| Rotated / inverted | ~20-26 ms | ~650 ms |

## Source layout

- `native/main.cpp` - native entry point, argument/job parsing, result contract.
- `native/stb_image.h` - vendored stb_image (public domain / MIT).
- `OzoQrDecode.csproj`, `Program.cs` - optional managed fallback.
- `../../tools/build-qr-decoder.ps1` - build script.

See `lib/THIRD-PARTY-NOTICES.md` for licenses.
