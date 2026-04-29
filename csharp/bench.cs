using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Text;

if (args.Length >= 3 && args[0] == "sample")
{
    Captcha.Generate(out byte[] samplePng, args[1]);
    File.WriteAllBytes(args[2], samplePng);
    return;
}

const int WARMUP = 1000;
const int RUNS = 20000;

for (int i = 0; i < WARMUP; i++)
{
    Captcha.Generate(out _);
}

var samples = new long[RUNS];
long total0 = Stopwatch.GetTimestamp();
for (int i = 0; i < RUNS; i++)
{
    long t0 = Stopwatch.GetTimestamp();
    Captcha.Generate(out _);
    long t1 = Stopwatch.GetTimestamp();
    samples[i] = t1 - t0;
}
long total1 = Stopwatch.GetTimestamp();

Array.Sort(samples);
double freq = Stopwatch.Frequency;
double ToUs(long t) => t / freq * 1e6;
long sum = 0;
foreach (var s in samples) sum += s;

double mean = ToUs(sum) / RUNS;
double p50 = ToUs(samples[RUNS / 2]);
double p95 = ToUs(samples[(int)(RUNS * 0.95)]);
double p99 = ToUs(samples[(int)(RUNS * 0.99)]);
double pmin = ToUs(samples[0]);
double pmax = ToUs(samples[RUNS - 1]);
double wallMs = ToUs(total1 - total0) / 1000.0;

Console.WriteLine($"C# CaptchaRenderer benchmark");
Console.WriteLine($"  warmup={WARMUP}, runs={RUNS}");
Console.WriteLine($"  wall  = {wallMs:F0} ms total ({(RUNS * 1000.0 / wallMs):F0} req/s)");
Console.WriteLine($"  mean  = {mean,8:F1} us");
Console.WriteLine($"  p50   = {p50,8:F1} us");
Console.WriteLine($"  p95   = {p95,8:F1} us");
Console.WriteLine($"  p99   = {p99,8:F1} us");
Console.WriteLine($"  min   = {pmin,8:F1} us");
Console.WriteLine($"  max   = {pmax,8:F1} us");


static class Captcha
{
    public const int W = 80;
    public const int H = 30;

    const int DIGIT_W = 11;
    const int DIGIT_H = 18;
    const double STROKE_R = 1.0;
    const double AA = 1.0;
    const int SS = 2;
    const int X_START = 14;
    const int X_STEP = 17;
    const int X_JITTER = 2;
    const int Y_BASE = 15;
    const int Y_JITTER = 2;

    public static string Generate(out byte[] pngBytes, string forcedCode = null)
    {
        var rng = Random.Shared;
        string code = forcedCode ?? rng.Next(0, 9999).ToString("D4");
        byte[] px = new byte[W * H * 3];

        {
            byte r = (byte)rng.Next(220, 256);
            byte g = (byte)rng.Next(220, 256);
            byte b = (byte)rng.Next(220, 256);
            for (int i = 0; i < W * H; i++)
            {
                px[i * 3] = r;
                px[i * 3 + 1] = g;
                px[i * 3 + 2] = b;
            }
        }

        for (int i = 0; i < 5; i++)
        {
            DrawLine(px,
                rng.Next(W), rng.Next(H),
                rng.Next(W), rng.Next(H),
                (byte)rng.Next(100, 200), (byte)rng.Next(100, 200), (byte)rng.Next(100, 200));
        }

        for (int i = 0; i < 4; i++)
        {
            int angleDeg = rng.Next(-15, 16);
            int cx = X_START + i * X_STEP + rng.Next(-X_JITTER, X_JITTER + 1);
            int cy = Y_BASE + rng.Next(-Y_JITTER, Y_JITTER + 1);
            DrawDigitRotated(px, code[i] - '0', cx, cy, angleDeg,
                (byte)rng.Next(0, 120), (byte)rng.Next(0, 120), (byte)rng.Next(0, 120));
        }

        for (int i = 0; i < 50; i++)
        {
            SetPixel(px, rng.Next(W), rng.Next(H),
                (byte)rng.Next(150, 220), (byte)rng.Next(150, 220), (byte)rng.Next(150, 220));
        }

        pngBytes = EncodePng(px, W, H);
        return code;
    }

    static void SetPixel(byte[] px, int x, int y, byte r, byte g, byte b)
    {
        if ((uint)x >= W || (uint)y >= H)
        {
            return;
        }
        int i = (y * W + x) * 3;
        px[i] = r;
        px[i + 1] = g;
        px[i + 2] = b;
    }

    static void BlendPixel(byte[] px, int x, int y, byte r, byte g, byte b, double alpha)
    {
        if ((uint)x >= W || (uint)y >= H || alpha <= 0)
        {
            return;
        }
        if (alpha > 1)
        {
            alpha = 1;
        }
        int i = (y * W + x) * 3;
        double inv = 1 - alpha;
        px[i]     = (byte)(r * alpha + px[i]     * inv);
        px[i + 1] = (byte)(g * alpha + px[i + 1] * inv);
        px[i + 2] = (byte)(b * alpha + px[i + 2] * inv);
    }

    static void DrawLine(byte[] px, int x0, int y0, int x1, int y1, byte r, byte g, byte b)
    {
        int dx = Math.Abs(x1 - x0);
        int sx = x0 < x1 ? 1 : -1;
        int dy = -Math.Abs(y1 - y0);
        int sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true)
        {
            SetPixel(px, x0, y0, r, g, b);
            if (x0 == x1 && y0 == y1)
            {
                break;
            }
            int e2 = err * 2;
            if (e2 >= dy)
            {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx)
            {
                err += dx;
                y0 += sy;
            }
        }
    }

    static readonly double[][][] FONT = new double[][][]
    {
        new double[][]
        {
            new double[]
            {
                0.50, 0.05, 0.78, 0.10, 0.95, 0.28, 1.00, 0.50, 0.95, 0.72, 0.78, 0.90, 0.50, 0.95,
                0.22, 0.90, 0.05, 0.72, 0.00, 0.50, 0.05, 0.28, 0.22, 0.10, 0.50, 0.05
            }
        },
        new double[][]
        {
            new double[] { 0.30, 0.20, 0.50, 0.05 },
            new double[] { 0.50, 0.05, 0.50, 0.95 },
            new double[] { 0.25, 0.95, 0.75, 0.95 }
        },
        new double[][]
        {
            new double[]
            {
                0.10, 0.25, 0.25, 0.10, 0.50, 0.05, 0.75, 0.10, 0.92, 0.28, 0.92, 0.42, 0.10, 0.95, 0.95, 0.95
            }
        },
        new double[][]
        {
            new double[]
            {
                0.10, 0.20, 0.30, 0.08, 0.70, 0.08, 0.92, 0.22, 0.85, 0.42, 0.45, 0.50,
                0.85, 0.58, 0.92, 0.78, 0.70, 0.92, 0.30, 0.92, 0.10, 0.80
            }
        },
        new double[][]
        {
            new double[] { 0.70, 0.05, 0.05, 0.70, 0.95, 0.70 },
            new double[] { 0.70, 0.05, 0.70, 0.95 }
        },
        new double[][]
        {
            new double[]
            {
                0.95, 0.05, 0.10, 0.05, 0.10, 0.45, 0.60, 0.45, 0.85, 0.55, 0.95, 0.70,
                0.85, 0.90, 0.60, 0.95, 0.30, 0.95, 0.05, 0.85
            }
        },
        new double[][]
        {
            new double[]
            {
                0.85, 0.10, 0.65, 0.05, 0.35, 0.10, 0.15, 0.30, 0.05, 0.55, 0.05, 0.80,
                0.25, 0.95, 0.55, 0.95, 0.85, 0.85, 0.95, 0.70, 0.80, 0.55, 0.50, 0.50,
                0.20, 0.55, 0.05, 0.65
            }
        },
        new double[][]
        {
            new double[] { 0.05, 0.05, 0.95, 0.05, 0.40, 0.95 }
        },
        new double[][]
        {
            new double[]
            {
                0.50, 0.05, 0.75, 0.12, 0.85, 0.27, 0.75, 0.45, 0.50, 0.50,
                0.25, 0.45, 0.15, 0.27, 0.25, 0.12, 0.50, 0.05
            },
            new double[]
            {
                0.50, 0.50, 0.78, 0.58, 0.92, 0.75, 0.78, 0.92, 0.50, 0.95,
                0.22, 0.92, 0.08, 0.75, 0.22, 0.58, 0.50, 0.50
            }
        },
        new double[][]
        {
            new double[]
            {
                0.15, 0.90, 0.35, 0.95, 0.65, 0.90, 0.85, 0.70, 0.95, 0.45, 0.95, 0.20,
                0.75, 0.05, 0.45, 0.05, 0.15, 0.15, 0.05, 0.30, 0.20, 0.45, 0.50, 0.50,
                0.80, 0.45, 0.95, 0.35
            }
        }
    };

    static double DistSegSq(double px, double py, double ax, double ay, double bx, double by)
    {
        double dx = bx - ax;
        double dy = by - ay;
        double len2 = dx * dx + dy * dy;
        double t;
        if (len2 < 1e-9)
        {
            t = 0;
        }
        else
        {
            t = ((px - ax) * dx + (py - ay) * dy) / len2;
            if (t < 0)
            {
                t = 0;
            }
            else if (t > 1)
            {
                t = 1;
            }
        }
        double cx = ax + t * dx;
        double cy = ay + t * dy;
        double ex = px - cx;
        double ey = py - cy;
        return ex * ex + ey * ey;
    }

    static double DigitCoverage(int digit, double lx, double ly)
    {
        const double STROKE_R_SQ = STROKE_R * STROKE_R;
        double minDistSq = double.MaxValue;
        var strokes = FONT[digit];
        foreach (var stroke in strokes)
        {
            for (int i = 0; i + 3 < stroke.Length; i += 2)
            {
                double ax = stroke[i]     * DIGIT_W;
                double ay = stroke[i + 1] * DIGIT_H;
                double bx = stroke[i + 2] * DIGIT_W;
                double by = stroke[i + 3] * DIGIT_H;
                double d2 = DistSegSq(lx, ly, ax, ay, bx, by);
                if (d2 <= STROKE_R_SQ)
                {
                    return 1.0;
                }
                if (d2 < minDistSq)
                {
                    minDistSq = d2;
                }
            }
        }
        double dist = Math.Sqrt(minDistSq);
        if (dist >= STROKE_R + AA)
        {
            return 0.0;
        }
        return 1.0 - (dist - STROKE_R) / AA;
    }

    static void DrawDigitRotated(byte[] px, int digit, int cx, int cy, int angleDeg,
                                 byte r, byte g, byte b)
    {
        double rad = angleDeg * Math.PI / 180.0;
        double cos = Math.Cos(-rad);
        double sin = Math.Sin(-rad);

        int bbox = (int)(Math.Sqrt(DIGIT_W * DIGIT_W + DIGIT_H * DIGIT_H) / 2 + STROKE_R + AA + 1);

        double subStep = 1.0 / SS;
        double subStart = -0.5 + subStep / 2.0;
        int subCount = SS * SS;

        for (int dy = -bbox; dy <= bbox; dy++)
        {
            for (int dx = -bbox; dx <= bbox; dx++)
            {
                double covSum = 0;
                for (int sj = 0; sj < SS; sj++)
                {
                    for (int si = 0; si < SS; si++)
                    {
                        double subDx = dx + subStart + si * subStep;
                        double subDy = dy + subStart + sj * subStep;
                        double sx = subDx * cos - subDy * sin;
                        double sy = subDx * sin + subDy * cos;
                        double lx = sx + DIGIT_W / 2.0;
                        double ly = sy + DIGIT_H / 2.0;
                        covSum += DigitCoverage(digit, lx, ly);
                    }
                }
                double cov = covSum / subCount;
                if (cov > 0)
                {
                    BlendPixel(px, cx + dx, cy + dy, r, g, b, cov);
                }
            }
        }
    }

    static byte[] EncodePng(byte[] rgb, int w, int h)
    {
        using var ms = new MemoryStream();
        ms.Write(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A });

        using (var ihdr = new MemoryStream())
        {
            WriteBE(ihdr, w);
            WriteBE(ihdr, h);
            ihdr.WriteByte(8);
            ihdr.WriteByte(2);
            ihdr.WriteByte(0);
            ihdr.WriteByte(0);
            ihdr.WriteByte(0);
            WriteChunk(ms, "IHDR", ihdr.ToArray());
        }

        byte[] filtered;
        using (var fs = new MemoryStream())
        {
            for (int y = 0; y < h; y++)
            {
                fs.WriteByte(0);
                fs.Write(rgb, y * w * 3, w * 3);
            }
            filtered = fs.ToArray();
        }
        using (var compressed = new MemoryStream())
        {
            using (var zlib = new ZLibStream(compressed, CompressionLevel.Optimal, leaveOpen: true))
            {
                zlib.Write(filtered, 0, filtered.Length);
            }
            WriteChunk(ms, "IDAT", compressed.ToArray());
        }

        WriteChunk(ms, "IEND", Array.Empty<byte>());
        return ms.ToArray();
    }

    static void WriteBE(Stream s, int v)
    {
        s.WriteByte((byte)((v >> 24) & 0xFF));
        s.WriteByte((byte)((v >> 16) & 0xFF));
        s.WriteByte((byte)((v >> 8) & 0xFF));
        s.WriteByte((byte)(v & 0xFF));
    }

    static void WriteChunk(Stream s, string type, byte[] data)
    {
        WriteBE(s, data.Length);
        var typeBytes = Encoding.ASCII.GetBytes(type);
        s.Write(typeBytes);
        s.Write(data);
        WriteBE(s, (int)Crc32(typeBytes, data));
    }

    static uint Crc32(byte[] a, byte[] b)
    {
        uint crc = 0xFFFFFFFFu;
        foreach (var by in a)
        {
            crc = Crc32Step(crc, by);
        }
        foreach (var by in b)
        {
            crc = Crc32Step(crc, by);
        }
        return crc ^ 0xFFFFFFFFu;
    }

    static uint Crc32Step(uint crc, byte b)
    {
        crc ^= b;
        for (int i = 0; i < 8; i++)
        {
            if ((crc & 1) != 0)
            {
                crc = (crc >> 1) ^ 0xEDB88320u;
            }
            else
            {
                crc >>= 1;
            }
        }
        return crc;
    }
}
