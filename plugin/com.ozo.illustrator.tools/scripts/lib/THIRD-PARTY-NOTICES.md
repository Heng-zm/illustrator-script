# Third-party notices

## Offline QR decoder (Windows)

`lib/OzoQrDecode.exe` is the prebuilt Windows helper used by the optional
**Import Old QR Image** feature. It is built from:

- **ZXing-C++** v2.3.0 (decoder core) — https://github.com/zxing-cpp/zxing-cpp
  - License: Apache License 2.0 — https://www.apache.org/licenses/LICENSE-2.0
- **stb_image** (PNG/JPEG/BMP/GIF/TGA loading) — https://github.com/nothings/stb
  - License: MIT / public domain (see the header of `stb_image.h`)

Its source lives in `tools/qr-decoder/native/` and is rebuilt with
`tools/build-qr-decoder.ps1`.

`lib/zxing.dll` is ZXing.Net 0.16.11 by the ZXing.Net authors.

- Project: https://github.com/micjahn/ZXing.Net
- Package: https://www.nuget.org/packages/ZXing.Net/0.16.11
- License: Apache License 2.0
- License text: https://www.apache.org/licenses/LICENSE-2.0

ZXing.Net is used only by the optional offline **Import Old QR Image** feature.
It remains as the PowerShell fallback (`lib/decode-qr.ps1`) and by the optional
managed build in `tools/qr-decoder/`.

The optional managed build also uses **StbImageSharp** 2.30.15
(https://github.com/StbSharp/StbImageSharp, MIT) to load images without GDI+.
