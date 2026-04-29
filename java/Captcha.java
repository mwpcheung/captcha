import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.lang.foreign.Arena;
import java.lang.foreign.FunctionDescriptor;
import java.lang.foreign.Linker;
import java.lang.foreign.MemorySegment;
import java.lang.foreign.SymbolLookup;
import java.lang.foreign.ValueLayout;
import java.lang.invoke.MethodHandle;
import java.util.Arrays;

public class Captcha {
    static final int W = 80;
    static final int H = 30;
    static final int DIGIT_W = 11;
    static final int DIGIT_H = 18;
    static final double STROKE_R = 1.0;
    static final double AA = 1.0;
    static final int SS = 2;
    static final int X_START = 14;
    static final int X_STEP = 17;
    static final int X_JITTER = 2;
    static final int Y_BASE = 15;
    static final int Y_JITTER = 2;
    static final double STROKE_R_SQ = STROKE_R * STROKE_R;

    static final double[][][] FONT = {
        { {0.50, 0.05, 0.78, 0.10, 0.95, 0.28, 1.00, 0.50, 0.95, 0.72, 0.78, 0.90, 0.50, 0.95,
           0.22, 0.90, 0.05, 0.72, 0.00, 0.50, 0.05, 0.28, 0.22, 0.10, 0.50, 0.05} },
        { {0.30, 0.20, 0.50, 0.05},
          {0.50, 0.05, 0.50, 0.95},
          {0.25, 0.95, 0.75, 0.95} },
        { {0.10, 0.25, 0.25, 0.10, 0.50, 0.05, 0.75, 0.10, 0.92, 0.28, 0.92, 0.42, 0.10, 0.95, 0.95, 0.95} },
        { {0.10, 0.20, 0.30, 0.08, 0.70, 0.08, 0.92, 0.22, 0.85, 0.42, 0.45, 0.50,
           0.85, 0.58, 0.92, 0.78, 0.70, 0.92, 0.30, 0.92, 0.10, 0.80} },
        { {0.70, 0.05, 0.05, 0.70, 0.95, 0.70},
          {0.70, 0.05, 0.70, 0.95} },
        { {0.95, 0.05, 0.10, 0.05, 0.10, 0.45, 0.60, 0.45, 0.85, 0.55, 0.95, 0.70,
           0.85, 0.90, 0.60, 0.95, 0.30, 0.95, 0.05, 0.85} },
        { {0.85, 0.10, 0.65, 0.05, 0.35, 0.10, 0.15, 0.30, 0.05, 0.55, 0.05, 0.80,
           0.25, 0.95, 0.55, 0.95, 0.85, 0.85, 0.95, 0.70, 0.80, 0.55, 0.50, 0.50,
           0.20, 0.55, 0.05, 0.65} },
        { {0.05, 0.05, 0.95, 0.05, 0.40, 0.95} },
        { {0.50, 0.05, 0.75, 0.12, 0.85, 0.27, 0.75, 0.45, 0.50, 0.50,
           0.25, 0.45, 0.15, 0.27, 0.25, 0.12, 0.50, 0.05},
          {0.50, 0.50, 0.78, 0.58, 0.92, 0.75, 0.78, 0.92, 0.50, 0.95,
           0.22, 0.92, 0.08, 0.75, 0.22, 0.58, 0.50, 0.50} },
        { {0.15, 0.90, 0.35, 0.95, 0.65, 0.90, 0.85, 0.70, 0.95, 0.45, 0.95, 0.20,
           0.75, 0.05, 0.45, 0.05, 0.15, 0.15, 0.05, 0.30, 0.20, 0.45, 0.50, 0.50,
           0.80, 0.45, 0.95, 0.35} }
    };

    static final java.util.Random rng = new java.util.Random(42);

    static int rndInt(int min, int max) {
        return min + rng.nextInt(max - min);
    }

    static byte[] px = new byte[W * H * 3];

    static void setPixel(int x, int y, int r, int g, int b) {
        if ((x | y) < 0 || x >= W || y >= H) return;
        int i = (y * W + x) * 3;
        px[i] = (byte) r;
        px[i + 1] = (byte) g;
        px[i + 2] = (byte) b;
    }

    static void blendPixel(int x, int y, int r, int g, int b, double alpha) {
        if ((x | y) < 0 || x >= W || y >= H || alpha <= 0) return;
        if (alpha > 1) alpha = 1;
        int i = (y * W + x) * 3;
        double inv = 1 - alpha;
        px[i]     = (byte) (r * alpha + (px[i]     & 0xff) * inv);
        px[i + 1] = (byte) (g * alpha + (px[i + 1] & 0xff) * inv);
        px[i + 2] = (byte) (b * alpha + (px[i + 2] & 0xff) * inv);
    }

    static void drawLine(int x0, int y0, int x1, int y1, int r, int g, int b) {
        int dx = Math.abs(x1 - x0);
        int sx = x0 < x1 ? 1 : -1;
        int dy = -Math.abs(y1 - y0);
        int sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true) {
            setPixel(x0, y0, r, g, b);
            if (x0 == x1 && y0 == y1) break;
            int e2 = err * 2;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    static double distSegSq(double px_, double py_, double ax, double ay, double bx, double by) {
        double dx = bx - ax, dy = by - ay;
        double len2 = dx * dx + dy * dy;
        double t = 0;
        if (len2 >= 1e-9) {
            t = ((px_ - ax) * dx + (py_ - ay) * dy) / len2;
            if (t < 0) t = 0; else if (t > 1) t = 1;
        }
        double cx = ax + t * dx, cy = ay + t * dy;
        double ex = px_ - cx, ey = py_ - cy;
        return ex * ex + ey * ey;
    }

    static double digitCoverage(int digit, double lx, double ly) {
        double minDistSq = Double.MAX_VALUE;
        double[][] strokes = FONT[digit];
        for (double[] stroke : strokes) {
            for (int i = 0; i + 3 < stroke.length; i += 2) {
                double ax = stroke[i] * DIGIT_W;
                double ay = stroke[i + 1] * DIGIT_H;
                double bx = stroke[i + 2] * DIGIT_W;
                double by = stroke[i + 3] * DIGIT_H;
                double d2 = distSegSq(lx, ly, ax, ay, bx, by);
                if (d2 <= STROKE_R_SQ) return 1.0;
                if (d2 < minDistSq) minDistSq = d2;
            }
        }
        double dist = Math.sqrt(minDistSq);
        if (dist >= STROKE_R + AA) return 0.0;
        return 1.0 - (dist - STROKE_R) / AA;
    }

    static void drawDigitRotated(int digit, int cx, int cy, int angleDeg, int r, int g, int b) {
        double rad = angleDeg * Math.PI / 180.0;
        double cos = Math.cos(-rad);
        double sin = Math.sin(-rad);
        int bbox = (int) (Math.sqrt(DIGIT_W * DIGIT_W + DIGIT_H * DIGIT_H) / 2 + STROKE_R + AA + 1);
        double subStep = 1.0 / SS;
        double subStart = -0.5 + subStep / 2.0;
        int subCount = SS * SS;

        for (int dy = -bbox; dy <= bbox; dy++) {
            for (int dx = -bbox; dx <= bbox; dx++) {
                double covSum = 0;
                for (int sj = 0; sj < SS; sj++) {
                    for (int si = 0; si < SS; si++) {
                        double subDx = dx + subStart + si * subStep;
                        double subDy = dy + subStart + sj * subStep;
                        double sx = subDx * cos - subDy * sin;
                        double sy = subDx * sin + subDy * cos;
                        double lx = sx + DIGIT_W / 2.0;
                        double ly = sy + DIGIT_H / 2.0;
                        covSum += digitCoverage(digit, lx, ly);
                    }
                }
                double cov = covSum / subCount;
                if (cov > 0) blendPixel(cx + dx, cy + dy, r, g, b, cov);
            }
        }
    }

    static int[] crcTable;
    static {
        crcTable = new int[256];
        for (int i = 0; i < 256; i++) {
            int c = i;
            for (int j = 0; j < 8; j++) {
                c = ((c & 1) != 0) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
            }
            crcTable[i] = c;
        }
    }

    static int crc32Buf(byte[] data, int off, int len) {
        int crc = 0xffffffff;
        for (int i = 0; i < len; i++) {
            crc = crcTable[(crc ^ data[off + i]) & 0xff] ^ (crc >>> 8);
        }
        return crc ^ 0xffffffff;
    }

    static void writeBE32(ByteArrayOutputStream s, int v) {
        s.write((v >>> 24) & 0xff);
        s.write((v >>> 16) & 0xff);
        s.write((v >>> 8) & 0xff);
        s.write(v & 0xff);
    }

    static byte[] CRC_BUF = new byte[1 << 16];
    static void writeChunk(ByteArrayOutputStream s, String type, byte[] data, int dataLen) throws IOException {
        writeBE32(s, dataLen);
        byte[] typeBytes = type.getBytes("ASCII");
        s.write(typeBytes);
        s.write(data, 0, dataLen);
        System.arraycopy(typeBytes, 0, CRC_BUF, 0, 4);
        System.arraycopy(data, 0, CRC_BUF, 4, dataLen);
        writeBE32(s, crc32Buf(CRC_BUF, 0, 4 + dataLen));
    }

    static byte[] FILTERED = new byte[(1 + W * 3) * H];
    static byte[] COMPRESSED = new byte[1 << 16];

    static final Arena ZLIB_ARENA = Arena.ofShared();
    static final MethodHandle COMPRESS2;
    static final MemorySegment SRC_SEG = ZLIB_ARENA.allocate(FILTERED.length);
    static final MemorySegment DST_SEG = ZLIB_ARENA.allocate(COMPRESSED.length);
    static final MemorySegment DST_LEN_SEG = ZLIB_ARENA.allocate(ValueLayout.JAVA_LONG);
    static {
        SymbolLookup zlib = SymbolLookup.libraryLookup(
            "/opt/homebrew/opt/zlib-ng-compat/lib/libz.1.dylib", ZLIB_ARENA);
        COMPRESS2 = Linker.nativeLinker().downcallHandle(
            zlib.find("compress2").orElseThrow(),
            FunctionDescriptor.of(
                ValueLayout.JAVA_INT,
                ValueLayout.ADDRESS,
                ValueLayout.ADDRESS,
                ValueLayout.ADDRESS,
                ValueLayout.JAVA_LONG,
                ValueLayout.JAVA_INT));
    }

    static int zlibNgCompress(byte[] input, int inputLen, byte[] output) throws Throwable {
        MemorySegment.copy(input, 0, SRC_SEG, ValueLayout.JAVA_BYTE, 0, inputLen);
        DST_LEN_SEG.set(ValueLayout.JAVA_LONG, 0, output.length);
        int rc = (int) COMPRESS2.invokeExact(DST_SEG, DST_LEN_SEG, SRC_SEG, (long) inputLen, 9);
        if (rc != 0) {
            throw new RuntimeException("compress2 failed: " + rc);
        }
        long outLen = DST_LEN_SEG.get(ValueLayout.JAVA_LONG, 0);
        MemorySegment.copy(DST_SEG, ValueLayout.JAVA_BYTE, 0, output, 0, (int) outLen);
        return (int) outLen;
    }

    static byte[] encodePng() throws IOException {
        ByteArrayOutputStream ms = new ByteArrayOutputStream(8192);
        ms.write(new byte[]{(byte)0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A});

        ByteArrayOutputStream ihdr = new ByteArrayOutputStream(13);
        writeBE32(ihdr, W);
        writeBE32(ihdr, H);
        ihdr.write(8); ihdr.write(2); ihdr.write(0); ihdr.write(0); ihdr.write(0);
        byte[] ihdrBytes = ihdr.toByteArray();
        writeChunk(ms, "IHDR", ihdrBytes, ihdrBytes.length);

        for (int y = 0; y < H; y++) {
            FILTERED[y * (1 + W * 3)] = 0;
            System.arraycopy(px, y * W * 3, FILTERED, y * (1 + W * 3) + 1, W * 3);
        }
        int compressedLen;
        try {
            compressedLen = zlibNgCompress(FILTERED, FILTERED.length, COMPRESSED);
        } catch (Throwable t) {
            throw new IOException(t);
        }
        writeChunk(ms, "IDAT", COMPRESSED, compressedLen);

        writeChunk(ms, "IEND", new byte[0], 0);
        return ms.toByteArray();
    }

    static byte[] generate() throws IOException {
        int code = rng.nextInt(9999);
        return generateWithCode(String.format("%04d", code));
    }

    static byte[] generateWithCode(String code) throws IOException {
        char[] codeChars = code.toCharArray();

        int bgR = 220 + rng.nextInt(36);
        int bgG = 220 + rng.nextInt(36);
        int bgB = 220 + rng.nextInt(36);
        for (int i = 0; i < W * H; i++) {
            px[i * 3] = (byte) bgR;
            px[i * 3 + 1] = (byte) bgG;
            px[i * 3 + 2] = (byte) bgB;
        }

        for (int i = 0; i < 5; i++) {
            drawLine(rng.nextInt(W), rng.nextInt(H),
                     rng.nextInt(W), rng.nextInt(H),
                     100 + rng.nextInt(100), 100 + rng.nextInt(100), 100 + rng.nextInt(100));
        }

        for (int i = 0; i < 4; i++) {
            int angle = rng.nextInt(31) - 15;
            int cx = X_START + i * X_STEP + (rng.nextInt(2 * X_JITTER + 1) - X_JITTER);
            int cy = Y_BASE + (rng.nextInt(2 * Y_JITTER + 1) - Y_JITTER);
            int digit = codeChars[i] - '0';
            drawDigitRotated(digit, cx, cy, angle,
                             rng.nextInt(120), rng.nextInt(120), rng.nextInt(120));
        }

        for (int i = 0; i < 50; i++) {
            setPixel(rng.nextInt(W), rng.nextInt(H),
                     150 + rng.nextInt(70), 150 + rng.nextInt(70), 150 + rng.nextInt(70));
        }

        return encodePng();
    }

    public static void main(String[] args) throws Exception {
        if (args.length >= 3 && args[0].equals("sample")) {
            byte[] png = generateWithCode(args[1]);
            java.nio.file.Files.write(java.nio.file.Paths.get(args[2]), png);
            return;
        }

        final int WARMUP = 1000;
        final int RUNS = 20000;

        for (int i = 0; i < WARMUP; i++) generate();

        long[] samples = new long[RUNS];
        long total0 = System.nanoTime();
        for (int i = 0; i < RUNS; i++) {
            long t0 = System.nanoTime();
            generate();
            samples[i] = System.nanoTime() - t0;
        }
        long totalNs = System.nanoTime() - total0;

        Arrays.sort(samples);
        long sum = 0;
        for (long s : samples) sum += s;
        double mean = sum / 1000.0 / RUNS;
        double p50 = samples[RUNS / 2] / 1000.0;
        double p95 = samples[(int)(RUNS * 0.95)] / 1000.0;
        double p99 = samples[(int)(RUNS * 0.99)] / 1000.0;
        double pmin = samples[0] / 1000.0;
        double pmax = samples[RUNS - 1] / 1000.0;
        double wallMs = totalNs / 1e6;

        System.out.println("Java captcha benchmark");
        System.out.printf("  warmup=%d, runs=%d%n", WARMUP, RUNS);
        System.out.printf("  wall  = %.0f ms total (%.0f req/s)%n", wallMs, RUNS * 1000.0 / wallMs);
        System.out.printf("  mean  = %8.1f us%n", mean);
        System.out.printf("  p50   = %8.1f us%n", p50);
        System.out.printf("  p95   = %8.1f us%n", p95);
        System.out.printf("  p99   = %8.1f us%n", p99);
        System.out.printf("  min   = %8.1f us%n", pmin);
        System.out.printf("  max   = %8.1f us%n", pmax);
    }
}
