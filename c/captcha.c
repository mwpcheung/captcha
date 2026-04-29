// build: clang -O3 -o captcha captcha.c -lz -lm
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <zlib.h>

#define W 80
#define H 30
#define DIGIT_W 11
#define DIGIT_H 18
#define STROKE_R 1.0
#define AA 1.0
#define SS 2
#define X_START 14
#define X_STEP 17
#define X_JITTER 2
#define Y_BASE 15
#define Y_JITTER 2
#define STROKE_R_SQ (STROKE_R * STROKE_R)

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct { const double *data; int len; } Stroke;
typedef struct { int n; Stroke strokes[5]; } Digit;

static const double D0_S0[] = {0.50, 0.05, 0.78, 0.10, 0.95, 0.28, 1.00, 0.50, 0.95, 0.72, 0.78, 0.90, 0.50, 0.95,
                                0.22, 0.90, 0.05, 0.72, 0.00, 0.50, 0.05, 0.28, 0.22, 0.10, 0.50, 0.05};
static const double D1_S0[] = {0.30, 0.20, 0.50, 0.05};
static const double D1_S1[] = {0.50, 0.05, 0.50, 0.95};
static const double D1_S2[] = {0.25, 0.95, 0.75, 0.95};
static const double D2_S0[] = {0.10, 0.25, 0.25, 0.10, 0.50, 0.05, 0.75, 0.10, 0.92, 0.28, 0.92, 0.42, 0.10, 0.95, 0.95, 0.95};
static const double D3_S0[] = {0.10, 0.20, 0.30, 0.08, 0.70, 0.08, 0.92, 0.22, 0.85, 0.42, 0.45, 0.50,
                                0.85, 0.58, 0.92, 0.78, 0.70, 0.92, 0.30, 0.92, 0.10, 0.80};
static const double D4_S0[] = {0.70, 0.05, 0.05, 0.70, 0.95, 0.70};
static const double D4_S1[] = {0.70, 0.05, 0.70, 0.95};
static const double D5_S0[] = {0.95, 0.05, 0.10, 0.05, 0.10, 0.45, 0.60, 0.45, 0.85, 0.55, 0.95, 0.70,
                                0.85, 0.90, 0.60, 0.95, 0.30, 0.95, 0.05, 0.85};
static const double D6_S0[] = {0.85, 0.10, 0.65, 0.05, 0.35, 0.10, 0.15, 0.30, 0.05, 0.55, 0.05, 0.80,
                                0.25, 0.95, 0.55, 0.95, 0.85, 0.85, 0.95, 0.70, 0.80, 0.55, 0.50, 0.50,
                                0.20, 0.55, 0.05, 0.65};
static const double D7_S0[] = {0.05, 0.05, 0.95, 0.05, 0.40, 0.95};
static const double D8_S0[] = {0.50, 0.05, 0.75, 0.12, 0.85, 0.27, 0.75, 0.45, 0.50, 0.50,
                                0.25, 0.45, 0.15, 0.27, 0.25, 0.12, 0.50, 0.05};
static const double D8_S1[] = {0.50, 0.50, 0.78, 0.58, 0.92, 0.75, 0.78, 0.92, 0.50, 0.95,
                                0.22, 0.92, 0.08, 0.75, 0.22, 0.58, 0.50, 0.50};
static const double D9_S0[] = {0.15, 0.90, 0.35, 0.95, 0.65, 0.90, 0.85, 0.70, 0.95, 0.45, 0.95, 0.20,
                                0.75, 0.05, 0.45, 0.05, 0.15, 0.15, 0.05, 0.30, 0.20, 0.45, 0.50, 0.50,
                                0.80, 0.45, 0.95, 0.35};

#define LEN(arr) ((int)(sizeof(arr)/sizeof(double)))

static const Digit FONT[10] = {
    {1, {{D0_S0, LEN(D0_S0)}}},
    {3, {{D1_S0, LEN(D1_S0)}, {D1_S1, LEN(D1_S1)}, {D1_S2, LEN(D1_S2)}}},
    {1, {{D2_S0, LEN(D2_S0)}}},
    {1, {{D3_S0, LEN(D3_S0)}}},
    {2, {{D4_S0, LEN(D4_S0)}, {D4_S1, LEN(D4_S1)}}},
    {1, {{D5_S0, LEN(D5_S0)}}},
    {1, {{D6_S0, LEN(D6_S0)}}},
    {1, {{D7_S0, LEN(D7_S0)}}},
    {2, {{D8_S0, LEN(D8_S0)}, {D8_S1, LEN(D8_S1)}}},
    {1, {{D9_S0, LEN(D9_S0)}}},
};

static unsigned char px_buf[W * H * 3];

static inline void set_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if ((unsigned)x >= W || (unsigned)y >= H) return;
    int i = (y * W + x) * 3;
    px_buf[i] = r; px_buf[i+1] = g; px_buf[i+2] = b;
}

static inline void blend_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, double alpha) {
    if ((unsigned)x >= W || (unsigned)y >= H || alpha <= 0) return;
    if (alpha > 1) alpha = 1;
    int i = (y * W + x) * 3;
    double inv = 1 - alpha;
    px_buf[i]   = (uint8_t)(r * alpha + px_buf[i]   * inv);
    px_buf[i+1] = (uint8_t)(g * alpha + px_buf[i+1] * inv);
    px_buf[i+2] = (uint8_t)(b * alpha + px_buf[i+2] * inv);
}

static inline int iabs(int x) { return x < 0 ? -x : x; }

static void draw_line(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
    int dx = iabs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -iabs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (1) {
        set_pixel(x0, y0, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static inline double dist_seg_sq(double px_, double py_, double ax, double ay, double bx, double by) {
    double dx = bx - ax;
    double dy = by - ay;
    double len2 = dx*dx + dy*dy;
    double t = 0;
    if (len2 >= 1e-9) {
        t = ((px_ - ax) * dx + (py_ - ay) * dy) / len2;
        if (t < 0) t = 0;
        else if (t > 1) t = 1;
    }
    double cx = ax + t*dx;
    double cy = ay + t*dy;
    double ex = px_ - cx;
    double ey = py_ - cy;
    return ex*ex + ey*ey;
}

static inline double digit_coverage(int digit, double lx, double ly) {
    double min_dist_sq = 1e30;
    const Digit *d = &FONT[digit];
    for (int s = 0; s < d->n; s++) {
        const double *stroke = d->strokes[s].data;
        int len = d->strokes[s].len;
        for (int i = 0; i + 3 < len; i += 2) {
            double ax = stroke[i] * DIGIT_W;
            double ay = stroke[i+1] * DIGIT_H;
            double bx = stroke[i+2] * DIGIT_W;
            double by = stroke[i+3] * DIGIT_H;
            double d2 = dist_seg_sq(lx, ly, ax, ay, bx, by);
            if (d2 <= STROKE_R_SQ) return 1.0;
            if (d2 < min_dist_sq) min_dist_sq = d2;
        }
    }
    double dist = sqrt(min_dist_sq);
    if (dist >= STROKE_R + AA) return 0.0;
    return 1.0 - (dist - STROKE_R) / AA;
}

static void draw_digit_rotated(int digit, int cx, int cy, int angle_deg,
                               uint8_t r, uint8_t g, uint8_t b) {
    double rad = angle_deg * M_PI / 180.0;
    double cos_t = cos(-rad);
    double sin_t = sin(-rad);
    int bbox = (int)(sqrt((double)(DIGIT_W * DIGIT_W + DIGIT_H * DIGIT_H)) / 2 + STROKE_R + AA + 1);
    double sub_step = 1.0 / SS;
    double sub_start = -0.5 + sub_step / 2.0;
    double sub_count = SS * SS;

    for (int dy = -bbox; dy <= bbox; dy++) {
        for (int dx = -bbox; dx <= bbox; dx++) {
            double cov_sum = 0;
            for (int sj = 0; sj < SS; sj++) {
                for (int si = 0; si < SS; si++) {
                    double sub_dx = dx + sub_start + si * sub_step;
                    double sub_dy = dy + sub_start + sj * sub_step;
                    double sx = sub_dx * cos_t - sub_dy * sin_t;
                    double sy = sub_dx * sin_t + sub_dy * cos_t;
                    double lx = sx + DIGIT_W / 2.0;
                    double ly = sy + DIGIT_H / 2.0;
                    cov_sum += digit_coverage(digit, lx, ly);
                }
            }
            double cov = cov_sum / sub_count;
            if (cov > 0) blend_pixel(cx + dx, cy + dy, r, g, b, cov);
        }
    }
}

static uint32_t crc_table[256];
static int crc_inited = 0;
static void init_crc(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int j = 0; j < 8; j++) {
            c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
        }
        crc_table[i] = c;
    }
    crc_inited = 1;
}
static uint32_t crc32_buf(const uint8_t *buf, size_t len) {
    if (!crc_inited) init_crc();
    uint32_t crc = 0xffffffff;
    for (size_t i = 0; i < len; i++) {
        crc = crc_table[(crc ^ buf[i]) & 0xff] ^ (crc >> 8);
    }
    return crc ^ 0xffffffff;
}

static inline void write_be32(unsigned char *buf, uint32_t v) {
    buf[0] = (v >> 24) & 0xff;
    buf[1] = (v >> 16) & 0xff;
    buf[2] = (v >> 8) & 0xff;
    buf[3] = v & 0xff;
}

static uint8_t* append_chunk(uint8_t *dst, const char *type, const uint8_t *data, size_t len) {
    write_be32(dst, (uint32_t)len); dst += 4;
    memcpy(dst, type, 4); dst += 4;
    if (len > 0) memcpy(dst, data, len);
    static uint8_t crc_in[1 << 16];
    memcpy(crc_in, type, 4);
    if (len > 0) memcpy(crc_in + 4, data, len);
    uint32_t crc = crc32_buf(crc_in, 4 + len);
    dst += len;
    write_be32(dst, crc); dst += 4;
    return dst;
}

static size_t encode_png(uint8_t *out) {
    uint8_t *dst = out;
    static const uint8_t sig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    memcpy(dst, sig, 8); dst += 8;

    uint8_t ihdr[13];
    write_be32(ihdr, W);
    write_be32(ihdr + 4, H);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    dst = append_chunk(dst, "IHDR", ihdr, 13);

    static uint8_t filtered[(1 + W * 3) * H];
    for (int y = 0; y < H; y++) {
        filtered[y * (1 + W * 3)] = 0;
        memcpy(filtered + y * (1 + W * 3) + 1, px_buf + y * W * 3, W * 3);
    }
    static uint8_t compressed[1 << 16];
    uLongf compressed_len = sizeof(compressed);
    if (compress2(compressed, &compressed_len, filtered, sizeof(filtered), 9) != Z_OK) {
        return 0;
    }
    dst = append_chunk(dst, "IDAT", compressed, compressed_len);
    dst = append_chunk(dst, "IEND", NULL, 0);

    return dst - out;
}

static int generate_with_code(char *code_out, uint8_t *png_out, const char *forced) {
    if (forced) {
        memcpy(code_out, forced, 4);
        code_out[4] = '\0';
    } else {
        int code = rand() % 9999;
        snprintf(code_out, 5, "%04d", code);
    }

    uint8_t bg_r = 220 + rand() % 36;
    uint8_t bg_g = 220 + rand() % 36;
    uint8_t bg_b = 220 + rand() % 36;
    for (int i = 0; i < W * H; i++) {
        px_buf[i*3] = bg_r; px_buf[i*3+1] = bg_g; px_buf[i*3+2] = bg_b;
    }

    for (int i = 0; i < 5; i++) {
        draw_line(rand()%W, rand()%H, rand()%W, rand()%H,
                  100 + rand()%100, 100 + rand()%100, 100 + rand()%100);
    }

    for (int i = 0; i < 4; i++) {
        int angle = rand()%31 - 15;
        int cx = X_START + i * X_STEP + (rand()%(2*X_JITTER+1) - X_JITTER);
        int cy = Y_BASE + (rand()%(2*Y_JITTER+1) - Y_JITTER);
        int digit = code_out[i] - '0';
        draw_digit_rotated(digit, cx, cy, angle,
                           rand()%120, rand()%120, rand()%120);
    }

    for (int i = 0; i < 50; i++) {
        set_pixel(rand()%W, rand()%H,
                  150 + rand()%70, 150 + rand()%70, 150 + rand()%70);
    }

    return (int)encode_png(png_out);
}

static int cmp_int64(const void *a, const void *b) {
    int64_t va = *(const int64_t*)a, vb = *(const int64_t*)b;
    return va < vb ? -1 : va > vb ? 1 : 0;
}

int main(int argc, char **argv) {
    char code[5];
    static uint8_t png_buf[8192];

    srand((unsigned)time(NULL));
    init_crc();

    if (argc >= 4 && strcmp(argv[1], "sample") == 0) {
        int n = generate_with_code(code, png_buf, argv[2]);
        FILE *f = fopen(argv[3], "wb");
        if (!f) return 1;
        fwrite(png_buf, 1, n, f);
        fclose(f);
        return 0;
    }

    const int WARMUP = 1000;
    const int RUNS = 20000;

    srand(42);

    for (int i = 0; i < WARMUP; i++) {
        generate_with_code(code, png_buf, NULL);
    }

    int64_t *samples = malloc(RUNS * sizeof(int64_t));

    struct timespec t_total_start, t_total_end;
    clock_gettime(CLOCK_MONOTONIC, &t_total_start);

    for (int i = 0; i < RUNS; i++) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        generate_with_code(code, png_buf, NULL);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        samples[i] = (t1.tv_sec - t0.tv_sec) * 1000000000LL + (t1.tv_nsec - t0.tv_nsec);
    }

    clock_gettime(CLOCK_MONOTONIC, &t_total_end);
    int64_t total_ns = (t_total_end.tv_sec - t_total_start.tv_sec) * 1000000000LL
                     + (t_total_end.tv_nsec - t_total_start.tv_nsec);

    qsort(samples, RUNS, sizeof(int64_t), cmp_int64);

    int64_t sum = 0;
    for (int i = 0; i < RUNS; i++) sum += samples[i];

    double mean = (double)sum / RUNS / 1000.0;
    double p50 = samples[RUNS/2] / 1000.0;
    double p95 = samples[(int)(RUNS*0.95)] / 1000.0;
    double p99 = samples[(int)(RUNS*0.99)] / 1000.0;
    double pmin = samples[0] / 1000.0;
    double pmax = samples[RUNS-1] / 1000.0;
    double wallMs = total_ns / 1e6;

    printf("C captcha benchmark\n");
    printf("  warmup=%d, runs=%d\n", WARMUP, RUNS);
    printf("  wall  = %.0f ms total (%.0f req/s)\n", wallMs, RUNS * 1000.0 / wallMs);
    printf("  mean  = %8.1f us\n", mean);
    printf("  p50   = %8.1f us\n", p50);
    printf("  p95   = %8.1f us\n", p95);
    printf("  p99   = %8.1f us\n", p99);
    printf("  min   = %8.1f us\n", pmin);
    printf("  max   = %8.1f us\n", pmax);

    free(samples);
    return 0;
}
