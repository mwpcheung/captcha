use flate2::write::ZlibEncoder;
use flate2::Compression;
use rand::Rng;
use rand::SeedableRng;
use rand::rngs::SmallRng;
use std::io::Write;
use std::time::Instant;

const W: usize = 80;
const H: usize = 30;
const DIGIT_W: f64 = 11.0;
const DIGIT_H: f64 = 18.0;
const STROKE_R: f64 = 1.0;
const AA: f64 = 1.0;
const SS: usize = 2;
const X_START: i32 = 14;
const X_STEP: i32 = 17;
const X_JITTER: i32 = 2;
const Y_BASE: i32 = 15;
const Y_JITTER: i32 = 2;
const STROKE_R_SQ: f64 = STROKE_R * STROKE_R;

static FONT: &[&[&[f64]]] = &[
    &[&[
        0.50, 0.05, 0.78, 0.10, 0.95, 0.28, 1.00, 0.50, 0.95, 0.72, 0.78, 0.90, 0.50, 0.95,
        0.22, 0.90, 0.05, 0.72, 0.00, 0.50, 0.05, 0.28, 0.22, 0.10, 0.50, 0.05,
    ]],
    &[
        &[0.30, 0.20, 0.50, 0.05],
        &[0.50, 0.05, 0.50, 0.95],
        &[0.25, 0.95, 0.75, 0.95],
    ],
    &[&[
        0.10, 0.25, 0.25, 0.10, 0.50, 0.05, 0.75, 0.10, 0.92, 0.28, 0.92, 0.42, 0.10, 0.95, 0.95,
        0.95,
    ]],
    &[&[
        0.10, 0.20, 0.30, 0.08, 0.70, 0.08, 0.92, 0.22, 0.85, 0.42, 0.45, 0.50, 0.85, 0.58, 0.92,
        0.78, 0.70, 0.92, 0.30, 0.92, 0.10, 0.80,
    ]],
    &[
        &[0.70, 0.05, 0.05, 0.70, 0.95, 0.70],
        &[0.70, 0.05, 0.70, 0.95],
    ],
    &[&[
        0.95, 0.05, 0.10, 0.05, 0.10, 0.45, 0.60, 0.45, 0.85, 0.55, 0.95, 0.70, 0.85, 0.90, 0.60,
        0.95, 0.30, 0.95, 0.05, 0.85,
    ]],
    &[&[
        0.85, 0.10, 0.65, 0.05, 0.35, 0.10, 0.15, 0.30, 0.05, 0.55, 0.05, 0.80, 0.25, 0.95, 0.55,
        0.95, 0.85, 0.85, 0.95, 0.70, 0.80, 0.55, 0.50, 0.50, 0.20, 0.55, 0.05, 0.65,
    ]],
    &[&[0.05, 0.05, 0.95, 0.05, 0.40, 0.95]],
    &[
        &[
            0.50, 0.05, 0.75, 0.12, 0.85, 0.27, 0.75, 0.45, 0.50, 0.50, 0.25, 0.45, 0.15, 0.27,
            0.25, 0.12, 0.50, 0.05,
        ],
        &[
            0.50, 0.50, 0.78, 0.58, 0.92, 0.75, 0.78, 0.92, 0.50, 0.95, 0.22, 0.92, 0.08, 0.75,
            0.22, 0.58, 0.50, 0.50,
        ],
    ],
    &[&[
        0.15, 0.90, 0.35, 0.95, 0.65, 0.90, 0.85, 0.70, 0.95, 0.45, 0.95, 0.20, 0.75, 0.05, 0.45,
        0.05, 0.15, 0.15, 0.05, 0.30, 0.20, 0.45, 0.50, 0.50, 0.80, 0.45, 0.95, 0.35,
    ]],
];

#[inline(always)]
fn set_pixel(px: &mut [u8], x: i32, y: i32, r: u8, g: u8, b: u8) {
    if (x as u32) >= W as u32 || (y as u32) >= H as u32 {
        return;
    }
    let i = (y as usize * W + x as usize) * 3;
    px[i] = r;
    px[i + 1] = g;
    px[i + 2] = b;
}

#[inline(always)]
fn blend_pixel(px: &mut [u8], x: i32, y: i32, r: u8, g: u8, b: u8, alpha: f64) {
    if (x as u32) >= W as u32 || (y as u32) >= H as u32 || alpha <= 0.0 {
        return;
    }
    let alpha = if alpha > 1.0 { 1.0 } else { alpha };
    let i = (y as usize * W + x as usize) * 3;
    let inv = 1.0 - alpha;
    px[i] = (r as f64 * alpha + px[i] as f64 * inv) as u8;
    px[i + 1] = (g as f64 * alpha + px[i + 1] as f64 * inv) as u8;
    px[i + 2] = (b as f64 * alpha + px[i + 2] as f64 * inv) as u8;
}

fn draw_line(px: &mut [u8], mut x0: i32, mut y0: i32, x1: i32, y1: i32, r: u8, g: u8, b: u8) {
    let dx = (x1 - x0).abs();
    let sx = if x0 < x1 { 1 } else { -1 };
    let dy = -(y1 - y0).abs();
    let sy = if y0 < y1 { 1 } else { -1 };
    let mut err = dx + dy;
    loop {
        set_pixel(px, x0, y0, r, g, b);
        if x0 == x1 && y0 == y1 {
            break;
        }
        let e2 = err * 2;
        if e2 >= dy {
            err += dy;
            x0 += sx;
        }
        if e2 <= dx {
            err += dx;
            y0 += sy;
        }
    }
}

#[inline(always)]
fn dist_seg_sq(px: f64, py: f64, ax: f64, ay: f64, bx: f64, by: f64) -> f64 {
    let dx = bx - ax;
    let dy = by - ay;
    let len2 = dx * dx + dy * dy;
    let mut t = 0.0;
    if len2 >= 1e-9 {
        t = ((px - ax) * dx + (py - ay) * dy) / len2;
        if t < 0.0 {
            t = 0.0;
        } else if t > 1.0 {
            t = 1.0;
        }
    }
    let cx = ax + t * dx;
    let cy = ay + t * dy;
    let ex = px - cx;
    let ey = py - cy;
    ex * ex + ey * ey
}

#[inline(always)]
fn digit_coverage(digit: usize, lx: f64, ly: f64) -> f64 {
    let mut min_dist_sq = f64::MAX;
    let strokes = FONT[digit];
    for stroke in strokes {
        let mut i = 0;
        while i + 3 < stroke.len() {
            let ax = stroke[i] * DIGIT_W;
            let ay = stroke[i + 1] * DIGIT_H;
            let bx = stroke[i + 2] * DIGIT_W;
            let by = stroke[i + 3] * DIGIT_H;
            let d2 = dist_seg_sq(lx, ly, ax, ay, bx, by);
            if d2 <= STROKE_R_SQ {
                return 1.0;
            }
            if d2 < min_dist_sq {
                min_dist_sq = d2;
            }
            i += 2;
        }
    }
    let dist = min_dist_sq.sqrt();
    if dist >= STROKE_R + AA {
        return 0.0;
    }
    1.0 - (dist - STROKE_R) / AA
}

fn draw_digit_rotated(
    px: &mut [u8],
    digit: usize,
    cx: i32,
    cy: i32,
    angle_deg: i32,
    r: u8,
    g: u8,
    b: u8,
) {
    let rad = angle_deg as f64 * std::f64::consts::PI / 180.0;
    let cos = (-rad).cos();
    let sin = (-rad).sin();
    let bbox =
        (((DIGIT_W * DIGIT_W + DIGIT_H * DIGIT_H).sqrt()) / 2.0 + STROKE_R + AA + 1.0) as i32;
    let sub_step = 1.0 / SS as f64;
    let sub_start = -0.5 + sub_step / 2.0;
    let sub_count = (SS * SS) as f64;

    for dy in -bbox..=bbox {
        for dx in -bbox..=bbox {
            let mut cov_sum = 0.0;
            for sj in 0..SS {
                for si in 0..SS {
                    let sub_dx = dx as f64 + sub_start + si as f64 * sub_step;
                    let sub_dy = dy as f64 + sub_start + sj as f64 * sub_step;
                    let sx = sub_dx * cos - sub_dy * sin;
                    let sy = sub_dx * sin + sub_dy * cos;
                    let lx = sx + DIGIT_W / 2.0;
                    let ly = sy + DIGIT_H / 2.0;
                    cov_sum += digit_coverage(digit, lx, ly);
                }
            }
            let cov = cov_sum / sub_count;
            if cov > 0.0 {
                blend_pixel(px, cx + dx, cy + dy, r, g, b, cov);
            }
        }
    }
}

static CRC_TABLE: once_cell_init::Lazy = once_cell_init::Lazy::new();

mod once_cell_init {
    pub struct Lazy {
        pub table: std::sync::OnceLock<[u32; 256]>,
    }
    impl Lazy {
        pub const fn new() -> Self {
            Self {
                table: std::sync::OnceLock::new(),
            }
        }
        pub fn get(&self) -> &[u32; 256] {
            self.table.get_or_init(|| {
                let mut t = [0u32; 256];
                for i in 0..256u32 {
                    let mut c = i;
                    for _ in 0..8 {
                        c = if c & 1 != 0 { 0xedb88320 ^ (c >> 1) } else { c >> 1 };
                    }
                    t[i as usize] = c;
                }
                t
            })
        }
    }
}

fn crc32_buf(data: &[u8]) -> u32 {
    let table = CRC_TABLE.get();
    let mut crc: u32 = 0xffffffff;
    for &b in data {
        crc = table[((crc ^ b as u32) & 0xff) as usize] ^ (crc >> 8);
    }
    crc ^ 0xffffffff
}

fn write_be32(buf: &mut Vec<u8>, v: u32) {
    buf.extend_from_slice(&v.to_be_bytes());
}

fn write_chunk(buf: &mut Vec<u8>, type_: &[u8; 4], data: &[u8]) {
    write_be32(buf, data.len() as u32);
    buf.extend_from_slice(type_);
    buf.extend_from_slice(data);
    let mut crc_in = Vec::with_capacity(4 + data.len());
    crc_in.extend_from_slice(type_);
    crc_in.extend_from_slice(data);
    let crc = crc32_buf(&crc_in);
    write_be32(buf, crc);
}

fn encode_png(rgb: &[u8]) -> Vec<u8> {
    let mut out = Vec::with_capacity(8192);
    out.extend_from_slice(&[0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]);

    let mut ihdr = Vec::with_capacity(13);
    write_be32(&mut ihdr, W as u32);
    write_be32(&mut ihdr, H as u32);
    ihdr.push(8);
    ihdr.push(2);
    ihdr.push(0);
    ihdr.push(0);
    ihdr.push(0);
    write_chunk(&mut out, b"IHDR", &ihdr);

    let mut filtered = Vec::with_capacity((1 + W * 3) * H);
    for y in 0..H {
        filtered.push(0);
        filtered.extend_from_slice(&rgb[y * W * 3..(y + 1) * W * 3]);
    }
    let mut compressed = Vec::with_capacity(8192);
    {
        let mut e = ZlibEncoder::new(&mut compressed, Compression::best());
        e.write_all(&filtered).unwrap();
        e.finish().unwrap();
    }
    write_chunk(&mut out, b"IDAT", &compressed);
    write_chunk(&mut out, b"IEND", &[]);
    out
}

fn generate(rng: &mut SmallRng, px: &mut [u8]) -> (String, Vec<u8>) {
    let code_int: u32 = rng.gen_range(0..9999);
    let code = format!("{:04}", code_int);
    generate_with_code(rng, px, &code)
}

fn generate_with_code(rng: &mut SmallRng, px: &mut [u8], code: &str) -> (String, Vec<u8>) {
    let code = code.to_string();
    let bg_r = (220 + rng.gen_range(0..36)) as u8;
    let bg_g = (220 + rng.gen_range(0..36)) as u8;
    let bg_b = (220 + rng.gen_range(0..36)) as u8;
    for i in 0..W * H {
        px[i * 3] = bg_r;
        px[i * 3 + 1] = bg_g;
        px[i * 3 + 2] = bg_b;
    }

    for _ in 0..5 {
        draw_line(
            px,
            rng.gen_range(0..W as i32),
            rng.gen_range(0..H as i32),
            rng.gen_range(0..W as i32),
            rng.gen_range(0..H as i32),
            (100 + rng.gen_range(0..100)) as u8,
            (100 + rng.gen_range(0..100)) as u8,
            (100 + rng.gen_range(0..100)) as u8,
        );
    }

    let bytes = code.as_bytes();
    for i in 0..4 {
        let angle = rng.gen_range(-15..16);
        let cx = X_START + i * X_STEP + rng.gen_range(-X_JITTER..=X_JITTER);
        let cy = Y_BASE + rng.gen_range(-Y_JITTER..=Y_JITTER);
        let digit = (bytes[i as usize] - b'0') as usize;
        draw_digit_rotated(
            px,
            digit,
            cx,
            cy,
            angle,
            rng.gen_range(0..120),
            rng.gen_range(0..120),
            rng.gen_range(0..120),
        );
    }

    for _ in 0..50 {
        set_pixel(
            px,
            rng.gen_range(0..W as i32),
            rng.gen_range(0..H as i32),
            (150 + rng.gen_range(0..70)) as u8,
            (150 + rng.gen_range(0..70)) as u8,
            (150 + rng.gen_range(0..70)) as u8,
        );
    }

    let png = encode_png(px);
    (code, png)
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() >= 4 && args[1] == "sample" {
        let mut rng = SmallRng::from_entropy();
        let mut px = vec![0u8; W * H * 3];
        let (_, png) = generate_with_code(&mut rng, &mut px, &args[2]);
        std::fs::write(&args[3], png).unwrap();
        return;
    }

    const WARMUP: usize = 1000;
    const RUNS: usize = 20000;

    let mut rng = SmallRng::seed_from_u64(42);
    let mut px = vec![0u8; W * H * 3];

    for _ in 0..WARMUP {
        generate(&mut rng, &mut px);
    }

    let mut samples = vec![0u64; RUNS];
    let total0 = Instant::now();
    for i in 0..RUNS {
        let t0 = Instant::now();
        generate(&mut rng, &mut px);
        samples[i] = t0.elapsed().as_nanos() as u64;
    }
    let total = total0.elapsed();

    samples.sort();
    let sum: u64 = samples.iter().sum();
    let mean = sum as f64 / 1000.0 / RUNS as f64;
    let p50 = samples[RUNS / 2] as f64 / 1000.0;
    let p95 = samples[(RUNS as f64 * 0.95) as usize] as f64 / 1000.0;
    let p99 = samples[(RUNS as f64 * 0.99) as usize] as f64 / 1000.0;
    let pmin = samples[0] as f64 / 1000.0;
    let pmax = samples[RUNS - 1] as f64 / 1000.0;
    let wall_ms = total.as_secs_f64() * 1000.0;

    println!("Rust captcha benchmark");
    println!("  warmup={}, runs={}", WARMUP, RUNS);
    println!(
        "  wall  = {:.0} ms total ({:.0} req/s)",
        wall_ms,
        RUNS as f64 * 1000.0 / wall_ms
    );
    println!("  mean  = {:>8.1} us", mean);
    println!("  p50   = {:>8.1} us", p50);
    println!("  p95   = {:>8.1} us", p95);
    println!("  p99   = {:>8.1} us", p99);
    println!("  min   = {:>8.1} us", pmin);
    println!("  max   = {:>8.1} us", pmax);
}
