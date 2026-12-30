using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Net;
using System.Text;
using System.Runtime.InteropServices;
using Windows.Storage.Streams;
using Windows.Foundation;
using System.Web.Script.Serialization;
using Windows.Globalization;
using Windows.Media.Ocr;
using Windows.Graphics.Imaging;

// The parent supplies an inherited, anonymous mapping. Header: width, height,
// state, text length. The image buffer is reused for the recognized text.
static partial class Translate {
    [DllImport("kernel32.dll")]
    static extern IntPtr MapViewOfFile(IntPtr mapping, uint access, uint high, uint low,
                                       UIntPtr size);
    [DllImport("kernel32.dll")]
    static extern bool UnmapViewOfFile(IntPtr p);
    static IntPtr view;
    static void Publish(int state, string text) {
        byte[] raw = Encoding.Unicode.GetBytes(text);
        if (raw.Length > 2097152)
            throw new InvalidDataException();
        Marshal.Copy(raw, 0, IntPtr.Add(view, 16), raw.Length);
        Marshal.WriteInt32(view, 12, raw.Length);
        System.Threading.Thread.MemoryBarrier();
        Marshal.WriteInt32(view, 8, state);
    }
    static byte[] EnlargePixels(byte[] source, int width, int height) {
        int stride = width * 4;
        int enlargedStride = stride * 2;
        byte[] result = new byte[checked(enlargedStride * height * 2)];
        for (int y = 0; y < height; ++y) {
            int current = y * stride, next = Math.Min(y + 1, height - 1) * stride;
            int upper = y * 2 * enlargedStride, lower = upper + enlargedStride;
            for (int x = 0; x < width; ++x) {
                int offset = x * 4, right = Math.Min(x + 1, width - 1) * 4;
                for (int channel = 0; channel < 4; ++channel) {
                    int topLeft = source[current + offset + channel];
                    int topRight = source[current + right + channel];
                    int bottomLeft = source[next + offset + channel];
                    int bottomRight = source[next + right + channel];
                    result[upper + offset * 2 + channel] = (byte)topLeft;
                    result[upper + offset * 2 + channel + 4] = (byte)((topLeft + topRight + 1) / 2);
                    result[lower + offset * 2 + channel] = (byte)((topLeft + bottomLeft + 1) / 2);
                    result[lower + offset * 2 + channel + 4] =
                        (byte)((topLeft + topRight + bottomLeft + bottomRight + 2) / 4);
                }
            }
        }
        return result;
    }

    static void ClarifyDarkText(byte[] pixels, int width, int height) {
        int dark = 0, samples = 0;
        for (int y = 0; y < height; y += 8) {
            for (int x = 0; x < width; x += 8) {
                int at = (y * width + x) * 4;
                if (Math.Max(pixels[at], Math.Max(pixels[at + 1], pixels[at + 2])) < 48) ++dark;
                ++samples;
            }
        }
        if (dark * 4 < samples * 3) return;
        for (int at = 0; at < pixels.Length; at += 4) {
            // Bright colored glyphs on a dark card can have very low luminance.
            int value = Math.Max(pixels[at], Math.Max(pixels[at + 1], pixels[at + 2]));
            byte gray = (byte)Math.Max(0, Math.Min(255, (value - 18) * 255 / 190));
            pixels[at] = pixels[at + 1] = pixels[at + 2] = gray;
        }
    }

    static byte[] EnlargeForOcr(byte[] source, int width, int height, int scale) {
        using (var image = new Bitmap(width, height, PixelFormat.Format32bppArgb)) {
            var pixels = image.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.WriteOnly,
                PixelFormat.Format32bppArgb);
            try {
                for (int y = 0; y < height; ++y)
                    Marshal.Copy(source, y * width * 4, IntPtr.Add(pixels.Scan0, y * pixels.Stride), width * 4);
            } finally { image.UnlockBits(pixels); }
            int w = width * scale, h = height * scale;
            using (var larger = new Bitmap(w, h, PixelFormat.Format32bppArgb)) {
                using (var g = Graphics.FromImage(larger)) {
                    g.CompositingMode = CompositingMode.SourceCopy;
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    using (var attributes = new ImageAttributes()) {
                        attributes.SetWrapMode(WrapMode.TileFlipXY);
                        g.DrawImage(image, new Rectangle(0, 0, w, h), 0, 0, width, height, GraphicsUnit.Pixel, attributes);
                    }
                }
                var data = larger.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly,
                    PixelFormat.Format32bppArgb);
                var output = new byte[checked(w * h * 4)];
                try {
                    for (int y = 0; y < h; ++y)
                        Marshal.Copy(IntPtr.Add(data.Scan0, y * data.Stride), output, y * w * 4, w * 4);
                } finally { larger.UnlockBits(data); }
                return output;
            }
        }
    }

    static OcrResult ReadImage(OcrEngine engine, byte[] pixels, int width, int height) {
        using (var writer = new DataWriter()) {
            writer.WriteBytes(pixels);
            using (var bitmap = SoftwareBitmap.CreateCopyFromBuffer(writer.DetachBuffer(),
                       BitmapPixelFormat.Bgra8, width, height, BitmapAlphaMode.Ignore)) {
                var op = engine.RecognizeAsync(bitmap);
                while (op.Status == AsyncStatus.Started) System.Threading.Thread.Sleep(8);
                return op.GetResults();
            }
        }
    }

    // Use the median perimeter colour so a glyph touching the edge isn't extended.
    static byte[] PadSelection(byte[] source, int width, int height, int pad) {
        int stride = width + 2 * pad;
        var output = new byte[stride * (height + 2 * pad) * 4];
        var edge = new byte[2 * (width + height)];
        for (int channel = 0; channel < 3; ++channel) {
            int n = 0;
            for (int x = 0; x < width; ++x) {
                edge[n++] = source[x * 4 + channel];
                edge[n++] = source[((height - 1) * width + x) * 4 + channel];
            }
            for (int y = 0; y < height; ++y) {
                edge[n++] = source[y * width * 4 + channel];
                edge[n++] = source[((y + 1) * width - 1) * 4 + channel];
            }
            Array.Sort(edge);
            for (int i = channel; i < output.Length; i += 4) output[i] = edge[n / 2];
        }
        for (int y = 0; y < height; ++y)
            System.Buffer.BlockCopy(source, y * width * 4, output, ((y + pad) * stride + pad) * 4, width * 4);
        for (int i = 3; i < output.Length; i += 4) output[i] = 255;
        return output;
    }

    static string PositionedWords(OcrLine line, int scale, int pad, int width, int height) {
        var positioned = new StringBuilder();
        foreach (var word in line.Words) {
            var bounds = Rectangle.Intersect(new Rectangle(0, 0, width, height),
                OcrBounds(word, scale, -pad, -pad));
            if (bounds.Width <= 0 || bounds.Height <= 0) continue;
            if (positioned.Length != 0) positioned.Append(';');
            AppendBounds(positioned, bounds);
        }
        return positioned.ToString();
    }

    // Accept only additional spaces between letters, backed by a visible gap.
    // Never alter digits, punctuation, line boundaries or existing spaces.
    internal static bool RestoresSpaces(string text, string candidate, Rectangle[] boxes) {
        if (candidate.Length <= text.Length || boxes.Length != candidate.Split(' ').Length) return false;
        int at = 0, word = 0;
        for (int i = 0; i < candidate.Length; ++i) {
            if (candidate[i] == ' ') ++word;
            if (at < text.Length && text[at] == candidate[i]) { ++at; continue; }
            if (candidate[i] != ' ' || at < 2 || at + 1 >= text.Length ||
                !Char.IsLetter(text[at - 2]) || !Char.IsLetter(text[at - 1]) ||
                !Char.IsLetter(text[at]) || !Char.IsLetter(text[at + 1])) return false;
            var left = boxes[word - 1];
            var right = boxes[word];
            if ((right.Left - left.Right) * 5 < Math.Max(left.Height, right.Height)) return false;
        }
        return at == text.Length;
    }

    static string Recognize(int width, int height, bool includeBounds) {
        var engine = OcrEngine.TryCreateFromLanguage(new Language("en"));
        if (engine == null) {
            foreach (var lang in OcrEngine.AvailableRecognizerLanguages) {
                if (lang.Script == "Latn") {
                    engine = OcrEngine.TryCreateFromLanguage(lang);
                    break;
                }
            }
        }
        if (engine == null)
            throw new InvalidOperationException("Windows dil ayarlarından İngilizce OCR yükleyin.");
        if (width > OcrEngine.MaxImageDimension || height > OcrEngine.MaxImageDimension)
            throw new InvalidOperationException("Daha küçük bir metin alanı seçin.");
        byte[] pixels = new byte[checked(width * height * 4)];
        Marshal.Copy(IntPtr.Add(view, 16), pixels, 0, pixels.Length);
        int scale = includeBounds && (long)width * height <= 800000 &&
                    Math.Max(width, height) * 2L <= OcrEngine.MaxImageDimension ? 2 : 1;
        const int margin = 8;
        int pad = Math.Min(width, height) <= 96 && (long)width * height <= 100000 &&
            (Math.Max(width, height) + margin * 2) * 3L <= OcrEngine.MaxImageDimension ? margin : 0;
        byte[] original = (includeBounds || pad != 0) && (long)width * height <= 800000 ? (byte[])pixels.Clone() : null;
        if (pad != 0) {
            scale = 3;
            pixels = EnlargeForOcr(PadSelection(pixels, width, height, pad),
                width + 2 * pad, height + 2 * pad, scale);
        } else {
            if (includeBounds) ClarifyDarkText(pixels, width, height);
            if (scale == 2) pixels = EnlargePixels(pixels, width, height);
        }
        var initial = ReadImage(engine, pixels, (width + 2 * pad) * scale, (height + 2 * pad) * scale);
        var lines = new string[initial.Lines.Count];
        for (int i = 0; i < lines.Length; ++i) {
            var line = initial.Lines[i];
            lines[i] = includeBounds ? PositionedWords(line, scale, pad, width, height) + "\t" + line.Text : line.Text;
        }
        if (includeBounds && original != null) {
            try { RecoverStatNumbers(engine, initial, original, width, height, scale, pad, lines); }
            catch (ExternalException) { }
            catch (InvalidOperationException) { }
        }
        var result = String.Join("\r\n", lines).Trim();
        if (original != null && (long)width * height <= 500000 &&
            Math.Max(width, height) * 3L <= OcrEngine.MaxImageDimension) {
            try {
                int alternativeScale = pad != 0 && Math.Max(width, height) * 4L <= OcrEngine.MaxImageDimension ? 4 : 3;
                // GDI+ interpolates premultiplied channels. The capture's alpha is unspecified.
                for (int at = 3; at < original.Length; at += 4) original[at] = 255;
                var alternative = ReadImage(engine, EnlargeForOcr(original, width, height, alternativeScale),
                    width * alternativeScale, height * alternativeScale);
                if (pad != 0 && initial.Lines.Count == alternative.Lines.Count) {
                    for (int i = 0; i < lines.Length; ++i) {
                        var other = alternative.Lines[i];
                        var text = lines[i].Substring(lines[i].IndexOf('\t') + 1);
                        if (other.Text.Length <= text.Length) continue;
                        var boxes = new Rectangle[other.Words.Count];
                        for (int j = 0; j < boxes.Length; ++j)
                            boxes[j] = OcrBounds(other.Words[j], 1, 0, 0);
                        if (RestoresSpaces(text, other.Text, boxes))
                            lines[i] = includeBounds ? PositionedWords(other, alternativeScale, 0, width, height)
                                + "\t" + other.Text : other.Text;
                    }
                    result = String.Join("\r\n", lines).Trim();
                }
                if (result.Length == 0) {
                    var fallback = new StringBuilder();
                    foreach (var line in alternative.Lines) {
                        if (includeBounds) fallback.Append(PositionedWords(line, alternativeScale, 0, width, height)).Append('\t');
                        fallback.Append(line.Text).Append("\r\n");
                    }
                    return fallback.ToString().TrimEnd();
                }
                if (!includeBounds) return result;
                var output = new StringBuilder(result);
                output.Append("\r\n#SECOND\r\n");
                foreach (var line in alternative.Lines)
                    output.Append(PositionedWords(line, alternativeScale, 0, width, height)).Append('\t').Append(line.Text).Append("\r\n");
                result = output.ToString().TrimEnd();
            } catch (ExternalException) { }
              catch (InvalidOperationException) { }
        }
        return result;
    }
    public class Response {
        public int responseStatus { get; set; }
        public Data responseData { get; set; }
    }
    public class Data {
        public string translatedText { get; set; }
    }
    static string Fetch(string text) {
        var request = (HttpWebRequest)WebRequest.Create(
            "https://api.mymemory.translated.net/get?langpair=en%7Ctr&q=" +
            Uri.EscapeDataString(text));
        request.Timeout = 12000;
        request.ReadWriteTimeout = 12000;
        request.AllowAutoRedirect = false;
        using (var response = request.GetResponse()) using (
            var reader = new StreamReader(response.GetResponseStream(), Encoding.UTF8)) {
            var body = new JavaScriptSerializer().Deserialize<Response>(reader.ReadToEnd());
            if (body.responseStatus != 200 || body.responseData == null ||
                String.IsNullOrWhiteSpace(body.responseData.translatedText))
                throw new InvalidDataException();
            return WebUtility.HtmlDecode(body.responseData.translatedText);
        }
    }
    static string TranslateLine(string source, Func<string, string> fetch) {
        var result = new StringBuilder();
        string chunk = "";
        foreach (string word in source.Split((char[])null, StringSplitOptions.RemoveEmptyEntries)) {
            if (Encoding.UTF8.GetByteCount(word) > 500)
                throw new InvalidDataException();
            string next = chunk.Length == 0 ? word : chunk + " " + word;
            if (Encoding.UTF8.GetByteCount(next) > 500) {
                result.Append(fetch(chunk)).Append(" ");
                chunk = word;
            } else
                chunk = next;
        }
        if (chunk.Length != 0) result.Append(fetch(chunk));
        return String.Join(" ", result.ToString().Split((char[])null, StringSplitOptions.RemoveEmptyEntries));
    }
    static string TranslateRows(string source, Func<string, string> fetch) {
        var rows = source.Replace("\r\n", "\n").Replace('\r', '\n').Split('\n');
        for (int i = 0; i < rows.Length; ++i)
            rows[i] = TranslateLine(rows[i], fetch);
        return String.Join("\r\n", rows);
    }
    static string Turkish(string source) {
        ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
        return TranslateRows(source, Fetch);
    }
    [MTAThread]
    internal static int Run(string[] args) {
        long handle;
        if (args.Length != 1 || !long.TryParse(args[0], out handle))
            return 1;
        view = MapViewOfFile(new IntPtr(handle), 6, 0, 0, UIntPtr.Zero);
        if (view == IntPtr.Zero)
            return 2;
        try {
            int mode = Marshal.ReadInt32(view, 8);
            bool localOnly = mode == 6 || mode == 7;
            int width = Marshal.ReadInt32(view), height = Marshal.ReadInt32(view, 4);
            string source = width == 0 ? Marshal.PtrToStringUni(IntPtr.Add(view, 16),
                                                                Marshal.ReadInt32(view, 12) / 2)
                                       : Recognize(width, height, mode == 7);
            if (String.IsNullOrWhiteSpace(source)) {
                Publish(4, "Metin okunamadı. Yazıyı daha yakından seçin.");
                return 0;
            }
            Publish(1, source);
            if (localOnly) return 0;
            // Network access is gated by the current selection and consent in the parent.
            for (int i = 0; Marshal.ReadInt32(view, 8) != 5; i++) {
                if (i >= 1000)
                    return 3;
                System.Threading.Thread.Sleep(10);
            }
            try {
                Publish(2, Turkish(source));
            } catch {
                Publish(3, source);
            }
        } catch (InvalidOperationException ex) {
            Publish(4, ex.Message);
        } catch {
            Publish(4, "Metin okunamadı. Windows OCR dilini kontrol edin.");
        } finally {
            UnmapViewOfFile(view);
        }
        return 0;
    }
}
[ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)]
public sealed class TranslationEntry {
    public int Run(string handle) { return Translate.Run(new string[]{handle}); }
}
