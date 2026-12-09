using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using StbImageSharp;
using ZXing;

namespace OzoQrDecode
{
    /// <summary>
    /// Standalone offline QR decoder for the Windows build of Ozo Tools.
    /// Replaces the per-decode powershell.exe process with a NativeAOT .exe
    /// (no JIT, ~tens of ms startup). Output contract matches lib/decode-qr.ps1:
    /// writes "OK:&lt;base64&gt;" or "ERROR:&lt;base64&gt;" to -OutputPath.
    /// </summary>
    internal static class Program
    {
        private const int DefaultMaxSide = 1200;
        private const int ExitOk = 0;
        private const int ExitError = 2;

        private static int Main(string[] args)
        {
            string imagePath = null;
            string outputPath = null;
            string jobPath = null;
            int maxSide = DefaultMaxSide;

            for (int i = 0; i < args.Length; i++)
            {
                string arg = args[i];
                switch (arg)
                {
                    case "-ImagePath":
                    case "--image":
                    case "-i":
                        if (++i < args.Length) imagePath = args[i];
                        break;
                    case "-OutputPath":
                    case "--output":
                    case "-o":
                        if (++i < args.Length) outputPath = args[i];
                        break;
                    case "-MaxSide":
                    case "--max-side":
                    case "-m":
                        if (++i < args.Length) int.TryParse(args[i], out maxSide);
                        break;
                    case "-Job":
                    case "--job":
                    case "-j":
                        if (++i < args.Length) jobPath = args[i];
                        break;
                    case "-DecoderPath":
                    case "--decoder":
                        // Accepted for drop-in compatibility with decode-qr.ps1.
                        if (++i < args.Length) { }
                        break;
                    default:
                        if (!arg.StartsWith("-", StringComparison.Ordinal))
                        {
                            if (imagePath == null) imagePath = arg;
                            else if (outputPath == null) outputPath = arg;
                        }
                        break;
                }
            }

            if (!string.IsNullOrEmpty(jobPath))
            {
                // Job file: line 1 image path, line 2 result path. UTF-8 may carry
                // a BOM. This keeps Unicode paths off the cmd.exe command line.
                try
                {
                    string[] lines = File.ReadAllLines(jobPath, Encoding.UTF8);
                    if (lines.Length >= 2)
                    {
                        imagePath = lines[0];
                        outputPath = lines[1];
                    }
                }
                catch { }
            }

            if (string.IsNullOrEmpty(imagePath))
            {
                WriteResult(outputPath, "ERROR", "No image path was provided to the QR decoder.");
                return ExitError;
            }

            try
            {
                string text = Decode(imagePath, maxSide);
                if (string.IsNullOrEmpty(text))
                {
                    WriteResult(outputPath, "ERROR", "No readable QR code was found in the selected image.");
                    return ExitError;
                }

                WriteResult(outputPath, "OK", text);
                return ExitOk;
            }
            catch (Exception ex)
            {
                WriteResult(outputPath, "ERROR", ex.Message);
                return ExitError;
            }
        }

        private static string Decode(string imagePath, int maxSide)
        {
            ImageResult image;
            using (FileStream stream = File.OpenRead(imagePath))
            {
                // Always returns RGBA, independent of the source format.
                image = ImageResult.FromStream(stream, ColorComponents.RedGreenBlueAlpha);
            }

            byte[] pixels = image.Data;
            int width = image.Width;
            int height = image.Height;

            // Large screenshots/photos are the dominant decode cost. A QR code is
            // still readable after a box downsample; this is the single biggest win.
            if (maxSide > 0 && Math.Max(width, height) > maxSide)
            {
                pixels = Downscale(pixels, width, height, maxSide, out width, out height);
            }

            var source = new RGBLuminanceSource(
                pixels, width, height, RGBLuminanceSource.BitmapFormat.RGBA32);

            var reader = new BarcodeReaderGeneric();
            reader.Options.PossibleFormats = new List<BarcodeFormat> { BarcodeFormat.QR_CODE };

            // Fast pass first: upright, normal polarity, default effort.
            reader.Options.TryHarder = false;
            reader.Options.TryInverted = false;
            reader.AutoRotate = false;

            Result result = reader.Decode(source);
            if (result != null && !string.IsNullOrEmpty(result.Text))
            {
                return result.Text;
            }

            // Hard fallback for rotated, inverted or damaged images.
            reader.Options.TryHarder = true;
            reader.Options.TryInverted = true;
            reader.AutoRotate = true;

            result = reader.Decode(source);
            return result == null ? null : result.Text;
        }

        /// <summary>Box-average downscale (fast, and good for QR binarization).</summary>
        private static byte[] Downscale(
            byte[] source, int sourceWidth, int sourceHeight, int maxSide,
            out int width, out int height)
        {
            double scale = maxSide / (double)Math.Max(sourceWidth, sourceHeight);
            width = Math.Max(1, (int)Math.Round(sourceWidth * scale));
            height = Math.Max(1, (int)Math.Round(sourceHeight * scale));

            var target = new byte[width * height * 4];

            for (int y = 0; y < height; y++)
            {
                int y0 = (int)((long)y * sourceHeight / height);
                int y1 = (int)((long)(y + 1) * sourceHeight / height);
                if (y1 <= y0) y1 = y0 + 1;

                for (int x = 0; x < width; x++)
                {
                    int x0 = (int)((long)x * sourceWidth / width);
                    int x1 = (int)((long)(x + 1) * sourceWidth / width);
                    if (x1 <= x0) x1 = x0 + 1;

                    int r = 0, g = 0, b = 0, a = 0, n = 0;
                    for (int sy = y0; sy < y1; sy++)
                    {
                        int rowOffset = sy * sourceWidth;
                        for (int sx = x0; sx < x1; sx++)
                        {
                            int offset = (rowOffset + sx) * 4;
                            r += source[offset];
                            g += source[offset + 1];
                            b += source[offset + 2];
                            a += source[offset + 3];
                            n++;
                        }
                    }

                    int targetOffset = (y * width + x) * 4;
                    target[targetOffset] = (byte)(r / n);
                    target[targetOffset + 1] = (byte)(g / n);
                    target[targetOffset + 2] = (byte)(b / n);
                    target[targetOffset + 3] = (byte)(a / n);
                }
            }

            return target;
        }

        private static void WriteResult(string outputPath, string status, string message)
        {
            if (string.IsNullOrEmpty(outputPath))
            {
                return;
            }

            string payload = Convert.ToBase64String(Encoding.UTF8.GetBytes(message ?? string.Empty));
            string partialPath = outputPath + ".partial";

            try
            {
                File.WriteAllText(partialPath, status + ":" + payload, Encoding.ASCII);
                File.Move(partialPath, outputPath, true);
            }
            finally
            {
                if (File.Exists(partialPath))
                {
                    try { File.Delete(partialPath); } catch { }
                }
            }
        }
    }
}
