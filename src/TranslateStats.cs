using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using Windows.Media.Ocr;

static partial class Translate {
    static readonly Regex StatNumber = new Regex(
        @"^(?:(?<number>[0-9]+(?:[.,][0-9]+)?)|\(\s*(?<low>[0-9]+)\s*(?:[-–—]|\s)\s*(?<high>[0-9]+)\s*\))\s*(?:%|[09]/0|96)$",
        RegexOptions.CultureInvariant);

    sealed class StatReading {
        public string Number;
        public Rectangle TextBounds;
        public Rectangle NumberBounds;
    }

    static Rectangle OcrBounds(OcrWord word, double scale, int x, int y) {
        var bounds = word.BoundingRect;
        return Rectangle.FromLTRB(x + (int)Math.Floor(bounds.X / scale),
            y + (int)Math.Floor(bounds.Y / scale), x + (int)Math.Ceiling((bounds.X + bounds.Width) / scale),
            y + (int)Math.Ceiling((bounds.Y + bounds.Height) / scale));
    }

    static int StatKind(string text) {
        string key = text.Trim().ToLowerInvariant().Replace('İ', 'i').Replace('ı', 'i');
        if (key == "attack damage:" || key == "attack speed:") return 2;
        if (Regex.IsMatch(key, @"^%?\s*(increased|reduced|more|less) (attack speed|critical hit chance|crmcal hit chance|maximum life|energy shield)( o)?$"))
            return 1;
        return 0;
    }

    static int Intensity(byte[] pixels, int width, int height, int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) return 0;
        int at = (y * width + x) * 4;
        return Math.Max(pixels[at], Math.Max(pixels[at + 1], pixels[at + 2]));
    }

    static bool FindIdenticalNumber(byte[] pixels, int width, int height, StatReading reading,
                                    Rectangle current, out Point offset) {
        offset = Point.Empty;
        Rectangle known = reading.TextBounds;
        if (Math.Abs(known.Height - current.Height) > 2) return false;
        if (reading.NumberBounds.Left < known.Left - 84 || reading.NumberBounds.Top < known.Top - 3)
            return false;
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                int intersection = 0, visible = 0, conflictingStrokes = 0;
                for (int y = -3; y <= known.Height + 3; ++y) {
                    for (int x = -84; x <= -2; ++x) {
                        int left = Intensity(pixels, width, height, known.Left + x, known.Top + y);
                        int right = Intensity(pixels, width, height, current.Left + x + dx, current.Top + y + dy);
                        if (left > 100 || right > 100) ++visible;
                        if (left > 100 && right > 100) ++intersection;
                        if (Math.Max(left, right) > 145 && Math.Min(left, right) < 65) ++conflictingStrokes;
                    }
                }
                // Subpixel rendering or text color can shade edges differently. A
                // bright stroke missing from either copy still invalidates the match.
                if (visible >= 28 && intersection * 100 >= visible * 97 && conflictingStrokes == 0) {
                    offset = new Point(current.Left - known.Left + dx, current.Top - known.Top + dy);
                    return true;
                }
            }
        }
        return false;
    }

    static StatReading ReadStatStrip(OcrEngine engine, Bitmap source, Rectangle label, int kind) {
        const int zoom = 4, pad = 18;
        var strip = Rectangle.Intersect(new Rectangle(0, 0, source.Width, source.Height),
            Rectangle.FromLTRB(label.Left - (kind == 1 ? 95 : 13), label.Top - (kind == 1 ? 3 : 4),
               label.Right + (kind == 1 ? 28 : 126), label.Bottom + (kind == 1 ? 6 : 7)));
        int width = strip.Width * zoom + pad * 2, height = strip.Height * zoom + pad * 2;
        if (strip.IsEmpty || Math.Max(width, height) > OcrEngine.MaxImageDimension) return null;
        using (var bitmap = new Bitmap(width, height, PixelFormat.Format32bppArgb)) {
            using (var graphics = Graphics.FromImage(bitmap)) {
                graphics.Clear(Color.Black);
                graphics.InterpolationMode = InterpolationMode.HighQualityBicubic;
                graphics.DrawImage(source, new Rectangle(pad, pad, strip.Width * zoom, strip.Height * zoom),
                    strip, GraphicsUnit.Pixel);
            }
            var bytes = new byte[checked(width * height * 4)];
            var data = bitmap.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.ReadOnly,
                PixelFormat.Format32bppArgb);
            try { Marshal.Copy(data.Scan0, bytes, 0, bytes.Length); }
            finally { bitmap.UnlockBits(data); }
            var candidates = new List<KeyValuePair<Rectangle, string>>();
            foreach (var line in ReadImage(engine, bytes, width, height).Lines) {
                foreach (var word in line.Words) {
                    var r = OcrBounds(word, zoom, 0, 0);
                    r.Offset(strip.Left - pad / zoom, strip.Top - pad / zoom);
                    if (r.Bottom <= label.Top - 3 || r.Top >= label.Bottom + 3) continue;
                    bool beside = kind == 1 ? r.Left < label.Left - 2 && r.Right <= label.Left + 5
                                            : r.Left >= label.Right - 5;
                    if (beside) candidates.Add(new KeyValuePair<Rectangle, string>(r, word.Text));
                }
            }
            candidates.Sort((left, right) => left.Key.Left.CompareTo(right.Key.Left));
            var token = new StringBuilder();
            Rectangle numberBounds = Rectangle.Empty;
            foreach (var candidate in candidates) {
                if (token.Length > 0) token.Append(' ');
                token.Append(candidate.Value);
                numberBounds = numberBounds.IsEmpty ? candidate.Key : Rectangle.Union(numberBounds, candidate.Key);
            }
            var match = StatNumber.Match(token.ToString().Trim());
            if (!match.Success) return null;
            string number = match.Groups["number"].Success ? match.Groups["number"].Value
                : "(" + match.Groups["low"].Value + "—" + match.Groups["high"].Value + ")";
            return new StatReading { Number = number + "%", TextBounds = label, NumberBounds = numberBounds };
        }
    }

    static void RecoverStatNumbers(OcrEngine engine, OcrResult initial, byte[] pixels,
                                   int width, int height, int scale, int pad, string[] positioned) {
        Bitmap source = null;
        var verified = new List<StatReading>();
        try {
            for (int i = 0, scans = 0; i < initial.Lines.Count && scans < 8; ++i) {
                var line = initial.Lines[i];
                int kind = StatKind(line.Text);
                if (kind == 0 || line.Words.Count == 0) continue;
                Rectangle label = Rectangle.Empty, last = Rectangle.Empty;
                string text = line.Text.Trim();
                bool infoIcon = text.EndsWith(" CHANCE O", StringComparison.OrdinalIgnoreCase);
                var bounds = new StringBuilder();
                for (int j = 0; j < line.Words.Count; ++j) {
                    if (infoIcon && j == line.Words.Count - 1) break;
                    last = Rectangle.Intersect(new Rectangle(0, 0, width, height),
                        OcrBounds(line.Words[j], scale, -pad, -pad));
                    if (last.Width <= 0 || last.Height <= 0) continue;
                    label = label.IsEmpty ? last : Rectangle.Union(label, last);
                    if (bounds.Length > 0) bounds.Append(';');
                    AppendBounds(bounds, last);
                }
                if (label.IsEmpty) continue;
                StatReading reading = null;
                if (kind == 1) {
                    foreach (var known in verified) {
                        Point offset;
                        if (!FindIdenticalNumber(pixels, width, height, known, label, out offset)) continue;
                        var numberBounds = known.NumberBounds;
                        numberBounds.Offset(offset);
                        reading = new StatReading { Number = known.Number, TextBounds = label, NumberBounds = numberBounds };
                        break;
                    }
                }
                if (reading == null) {
                    if (source == null) {
                        source = new Bitmap(width, height, PixelFormat.Format32bppArgb);
                        var lockBits = source.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.WriteOnly,
                            PixelFormat.Format32bppArgb);
                        try { Marshal.Copy(pixels, 0, lockBits.Scan0, pixels.Length); }
                        finally { source.UnlockBits(lockBits); }
                    }
                    ++scans;
                    reading = ReadStatStrip(engine, source, label, kind);
                    if (reading != null && kind == 1) verified.Add(reading);
                }
                if (reading == null) continue;
                if (infoIcon) text = text.Substring(0, text.Length - 2);
                text = Regex.Replace(text, "CRmCAL", "CRITICAL", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
                if (text.StartsWith("%", StringComparison.Ordinal)) text = text.Substring(1).TrimStart();
                var coordinates = new StringBuilder();
                if (kind == 1) {
                    AppendBounds(coordinates, reading.NumberBounds);
                    coordinates.Append(';').Append(bounds);
                    text = reading.Number + " " + text;
                } else {
                    coordinates.Append(bounds).Append(';');
                    AppendBounds(coordinates, reading.NumberBounds);
                    text += " " + reading.Number;
                }
                positioned[i] = coordinates.Append('\t').Append(text).ToString();
            }
        } finally {
            if (source != null) source.Dispose();
        }
    }

    static void AppendBounds(StringBuilder builder, Rectangle r) {
        builder.AppendFormat(CultureInfo.InvariantCulture, "{0},{1},{2},{3}", r.Left, r.Top, r.Right, r.Bottom);
    }
}
