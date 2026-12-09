// OzoQrDecode - offline QR decoder for Ozo Tools (Windows).
//
// Output contract matches lib/decode-qr.ps1: writes "OK:<base64-utf8>" or
// "ERROR:<base64-utf8>" to the output path, atomically via a .partial file.
//
// Built with tools/build-qr-decoder.ps1 against ZXing-C++ and stb_image.
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "Barcode.h"
#include "BarcodeFormat.h"
#include "ReadBarcode.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"

namespace {

std::wstring WideFromUtf8(const std::string& value)
{
    if (value.empty())
        return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                   nullptr, 0);
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        result.data(), size);
    return result;
}

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out)
{
    FILE* file = _wfopen(path.c_str(), L"rb");
    if (!file)
        return false;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }
    long size = ftell(file);
    if (size < 0) {
        fclose(file);
        return false;
    }
    rewind(file);
    out.resize(static_cast<size_t>(size));
    size_t read = size > 0 ? fread(out.data(), 1, out.size(), file) : 0;
    fclose(file);
    out.resize(read);
    return true;
}

bool WriteResultFile(const std::wstring& path, const std::string& contents)
{
    if (path.empty())
        return false;
    std::wstring staging = path + L".partial";
    FILE* file = _wfopen(staging.c_str(), L"wb");
    if (!file)
        return false;
    bool ok = fwrite(contents.data(), 1, contents.size(), file) == contents.size();
    fclose(file);
    if (!ok) {
        DeleteFileW(staging.c_str());
        return false;
    }
    return MoveFileExW(staging.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

const char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64Encode(const std::string& input)
{
    std::string output;
    output.reserve((input.size() + 2) / 3 * 4);
    size_t index = 0;
    while (index + 2 < input.size()) {
        uint32_t block = (static_cast<uint8_t>(input[index]) << 16) |
                         (static_cast<uint8_t>(input[index + 1]) << 8) |
                         static_cast<uint8_t>(input[index + 2]);
        output += kBase64[(block >> 18) & 63];
        output += kBase64[(block >> 12) & 63];
        output += kBase64[(block >> 6) & 63];
        output += kBase64[block & 63];
        index += 3;
    }
    size_t remaining = input.size() - index;
    if (remaining == 1) {
        uint32_t block = static_cast<uint8_t>(input[index]) << 16;
        output += kBase64[(block >> 18) & 63];
        output += kBase64[(block >> 12) & 63];
        output += "==";
    } else if (remaining == 2) {
        uint32_t block = (static_cast<uint8_t>(input[index]) << 16) |
                         (static_cast<uint8_t>(input[index + 1]) << 8);
        output += kBase64[(block >> 18) & 63];
        output += kBase64[(block >> 12) & 63];
        output += kBase64[(block >> 6) & 63];
        output += '=';
    }
    return output;
}

void WriteResult(const std::wstring& outputPath, const char* status, const std::string& message)
{
    if (outputPath.empty())
        return;
    WriteResultFile(outputPath, std::string(status) + ":" + Base64Encode(message));
}

std::string DecodeImage(const std::wstring& imagePath)
{
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(imagePath, bytes) || bytes.empty())
        return {};

    int width = 0;
    int height = 0;
    int channels = 0;
    // Force a single luminance channel; ZXing only needs grayscale.
    unsigned char* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                                                  &width, &height, &channels, 1);
    if (!pixels)
        return {};

    ZXing::ImageView view(pixels, width, height, ZXing::ImageFormat::Lum);
    ZXing::ReaderOptions options;
    options.setFormats(ZXing::BarcodeFormat::QRCode);
    options.setTryDownscale(true);

    // Fast pass first: upright, normal polarity, default effort.
    options.setTryHarder(false);
    options.setTryRotate(false);
    options.setTryInvert(false);

    ZXing::Barcode barcode = ZXing::ReadBarcode(view, options);
    if (!barcode.isValid()) {
        // Hard fallback for rotated, inverted or damaged images.
        options.setTryHarder(true);
        options.setTryRotate(true);
        options.setTryInvert(true);
        barcode = ZXing::ReadBarcode(view, options);
    }

    std::string text;
    if (barcode.isValid())
        text = barcode.text(ZXing::TextMode::Plain);

    stbi_image_free(pixels);
    return text;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    std::wstring imagePath;
    std::wstring outputPath;
    std::wstring jobPath;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"-ImagePath" || arg == L"--image" || arg == L"-i") {
            if (++i < argc)
                imagePath = argv[i];
        } else if (arg == L"-OutputPath" || arg == L"--output" || arg == L"-o") {
            if (++i < argc)
                outputPath = argv[i];
        } else if (arg == L"-Job" || arg == L"--job" || arg == L"-j") {
            if (++i < argc)
                jobPath = argv[i];
        } else if (arg == L"-MaxSide" || arg == L"--max-side" || arg == L"-m" ||
                   arg == L"-DecoderPath" || arg == L"--decoder") {
            // Accepted for drop-in compatibility with decode-qr.ps1.
            if (++i < argc) { }
        } else if (!arg.empty() && arg[0] != L'-') {
            if (imagePath.empty())
                imagePath = arg;
            else if (outputPath.empty())
                outputPath = arg;
        }
    }

    if (!jobPath.empty()) {
        std::vector<uint8_t> job;
        if (ReadFileBytes(jobPath, job)) {
            std::string text(reinterpret_cast<const char*>(job.data()), job.size());
            if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
                static_cast<unsigned char>(text[1]) == 0xBB &&
                static_cast<unsigned char>(text[2]) == 0xBF) {
                text.erase(0, 3);
            }
            size_t firstBreak = text.find('\n');
            if (firstBreak != std::string::npos) {
                std::string first = text.substr(0, firstBreak);
                if (!first.empty() && first.back() == '\r')
                    first.pop_back();
                std::string second = text.substr(firstBreak + 1);
                size_t secondBreak = second.find('\n');
                if (secondBreak != std::string::npos)
                    second.resize(secondBreak);
                if (!second.empty() && second.back() == '\r')
                    second.pop_back();
                imagePath = WideFromUtf8(first);
                outputPath = WideFromUtf8(second);
            }
        }
    }

    if (imagePath.empty()) {
        WriteResult(outputPath, "ERROR", "No image path was provided to the QR decoder.");
        return 2;
    }

    std::string decoded;
    try {
        decoded = DecodeImage(imagePath);
    } catch (const std::exception& error) {
        WriteResult(outputPath, "ERROR", error.what());
        return 2;
    } catch (...) {
        WriteResult(outputPath, "ERROR", "The QR decoder failed unexpectedly.");
        return 2;
    }

    if (decoded.empty()) {
        WriteResult(outputPath, "ERROR", "No readable QR code was found in the selected image.");
        return 2;
    }

    WriteResult(outputPath, "OK", decoded);
    return 0;
}
