package main

/*
#cgo CFLAGS: -I/opt/homebrew/opt/zlib-ng-compat/include
#cgo LDFLAGS: -L/opt/homebrew/opt/zlib-ng-compat/lib -lz
#include <zlib.h>
#include <stdlib.h>
*/
import "C"

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"hash/crc32"
	"math"
	"math/rand"
	"os"
	"sort"
	"time"
	"unsafe"
)

func zlibNgCompress(input []byte) []byte {
	sourceLen := C.ulong(len(input))
	destLen := C.compressBound(sourceLen)
	dest := make([]byte, destLen)
	res := C.compress2(
		(*C.Bytef)(unsafe.Pointer(&dest[0])),
		&destLen,
		(*C.Bytef)(unsafe.Pointer(&input[0])),
		sourceLen,
		9,
	)
	if res != C.Z_OK {
		panic("compress2 failed")
	}
	return dest[:destLen]
}

const (
	W         = 80
	H         = 30
	DIGIT_W   = 11
	DIGIT_H   = 18
	STROKE_R  = 1.0
	AA        = 1.0
	SS        = 2
	X_START   = 14
	X_STEP    = 17
	X_JITTER  = 2
	Y_BASE    = 15
	Y_JITTER  = 2
	STROKE_R_SQ = STROKE_R * STROKE_R
)

var FONT = [][][]float64{
	{
		{0.50, 0.05, 0.78, 0.10, 0.95, 0.28, 1.00, 0.50, 0.95, 0.72, 0.78, 0.90, 0.50, 0.95,
			0.22, 0.90, 0.05, 0.72, 0.00, 0.50, 0.05, 0.28, 0.22, 0.10, 0.50, 0.05},
	},
	{
		{0.30, 0.20, 0.50, 0.05},
		{0.50, 0.05, 0.50, 0.95},
		{0.25, 0.95, 0.75, 0.95},
	},
	{
		{0.10, 0.25, 0.25, 0.10, 0.50, 0.05, 0.75, 0.10, 0.92, 0.28, 0.92, 0.42, 0.10, 0.95, 0.95, 0.95},
	},
	{
		{0.10, 0.20, 0.30, 0.08, 0.70, 0.08, 0.92, 0.22, 0.85, 0.42, 0.45, 0.50,
			0.85, 0.58, 0.92, 0.78, 0.70, 0.92, 0.30, 0.92, 0.10, 0.80},
	},
	{
		{0.70, 0.05, 0.05, 0.70, 0.95, 0.70},
		{0.70, 0.05, 0.70, 0.95},
	},
	{
		{0.95, 0.05, 0.10, 0.05, 0.10, 0.45, 0.60, 0.45, 0.85, 0.55, 0.95, 0.70,
			0.85, 0.90, 0.60, 0.95, 0.30, 0.95, 0.05, 0.85},
	},
	{
		{0.85, 0.10, 0.65, 0.05, 0.35, 0.10, 0.15, 0.30, 0.05, 0.55, 0.05, 0.80,
			0.25, 0.95, 0.55, 0.95, 0.85, 0.85, 0.95, 0.70, 0.80, 0.55, 0.50, 0.50,
			0.20, 0.55, 0.05, 0.65},
	},
	{
		{0.05, 0.05, 0.95, 0.05, 0.40, 0.95},
	},
	{
		{0.50, 0.05, 0.75, 0.12, 0.85, 0.27, 0.75, 0.45, 0.50, 0.50,
			0.25, 0.45, 0.15, 0.27, 0.25, 0.12, 0.50, 0.05},
		{0.50, 0.50, 0.78, 0.58, 0.92, 0.75, 0.78, 0.92, 0.50, 0.95,
			0.22, 0.92, 0.08, 0.75, 0.22, 0.58, 0.50, 0.50},
	},
	{
		{0.15, 0.90, 0.35, 0.95, 0.65, 0.90, 0.85, 0.70, 0.95, 0.45, 0.95, 0.20,
			0.75, 0.05, 0.45, 0.05, 0.15, 0.15, 0.05, 0.30, 0.20, 0.45, 0.50, 0.50,
			0.80, 0.45, 0.95, 0.35},
	},
}

func generate() (string, []byte) {
	return generateWithCode(fmt.Sprintf("%04d", rand.Intn(9999)))
}

func generateWithCode(code string) (string, []byte) {
	px := make([]byte, W*H*3)

	bgR := byte(rand.Intn(36) + 220)
	bgG := byte(rand.Intn(36) + 220)
	bgB := byte(rand.Intn(36) + 220)
	for i := 0; i < W*H; i++ {
		px[i*3] = bgR
		px[i*3+1] = bgG
		px[i*3+2] = bgB
	}

	for i := 0; i < 5; i++ {
		drawLine(px,
			rand.Intn(W), rand.Intn(H),
			rand.Intn(W), rand.Intn(H),
			byte(rand.Intn(100)+100), byte(rand.Intn(100)+100), byte(rand.Intn(100)+100))
	}

	for i := 0; i < 4; i++ {
		angleDeg := rand.Intn(31) - 15
		cx := X_START + i*X_STEP + (rand.Intn(2*X_JITTER+1) - X_JITTER)
		cy := Y_BASE + (rand.Intn(2*Y_JITTER+1) - Y_JITTER)
		digit := int(code[i] - '0')
		drawDigitRotated(px, digit, cx, cy, angleDeg,
			byte(rand.Intn(120)), byte(rand.Intn(120)), byte(rand.Intn(120)))
	}

	for i := 0; i < 50; i++ {
		setPixel(px, rand.Intn(W), rand.Intn(H),
			byte(rand.Intn(70)+150), byte(rand.Intn(70)+150), byte(rand.Intn(70)+150))
	}

	return code, encodePng(px, W, H)
}

func setPixel(px []byte, x, y int, r, g, b byte) {
	if uint(x) >= W || uint(y) >= H {
		return
	}
	i := (y*W + x) * 3
	px[i] = r
	px[i+1] = g
	px[i+2] = b
}

func blendPixel(px []byte, x, y int, r, g, b byte, alpha float64) {
	if uint(x) >= W || uint(y) >= H || alpha <= 0 {
		return
	}
	if alpha > 1 {
		alpha = 1
	}
	i := (y*W + x) * 3
	inv := 1 - alpha
	px[i] = byte(float64(r)*alpha + float64(px[i])*inv)
	px[i+1] = byte(float64(g)*alpha + float64(px[i+1])*inv)
	px[i+2] = byte(float64(b)*alpha + float64(px[i+2])*inv)
}

func iabs(x int) int {
	if x < 0 {
		return -x
	}
	return x
}

func drawLine(px []byte, x0, y0, x1, y1 int, r, g, b byte) {
	dx := iabs(x1 - x0)
	sx := -1
	if x0 < x1 {
		sx = 1
	}
	dy := -iabs(y1 - y0)
	sy := -1
	if y0 < y1 {
		sy = 1
	}
	err := dx + dy
	for {
		setPixel(px, x0, y0, r, g, b)
		if x0 == x1 && y0 == y1 {
			break
		}
		e2 := err * 2
		if e2 >= dy {
			err += dy
			x0 += sx
		}
		if e2 <= dx {
			err += dx
			y0 += sy
		}
	}
}

func distSegSq(px, py, ax, ay, bx, by float64) float64 {
	dx := bx - ax
	dy := by - ay
	len2 := dx*dx + dy*dy
	var t float64
	if len2 < 1e-9 {
		t = 0
	} else {
		t = ((px-ax)*dx + (py-ay)*dy) / len2
		if t < 0 {
			t = 0
		} else if t > 1 {
			t = 1
		}
	}
	cx := ax + t*dx
	cy := ay + t*dy
	ex := px - cx
	ey := py - cy
	return ex*ex + ey*ey
}

func digitCoverage(digit int, lx, ly float64) float64 {
	minDistSq := math.MaxFloat64
	strokes := FONT[digit]
	for _, stroke := range strokes {
		for i := 0; i+3 < len(stroke); i += 2 {
			ax := stroke[i] * DIGIT_W
			ay := stroke[i+1] * DIGIT_H
			bx := stroke[i+2] * DIGIT_W
			by := stroke[i+3] * DIGIT_H
			d2 := distSegSq(lx, ly, ax, ay, bx, by)
			if d2 <= STROKE_R_SQ {
				return 1.0
			}
			if d2 < minDistSq {
				minDistSq = d2
			}
		}
	}
	dist := math.Sqrt(minDistSq)
	if dist >= STROKE_R+AA {
		return 0.0
	}
	return 1.0 - (dist-STROKE_R)/AA
}

func drawDigitRotated(px []byte, digit, cx, cy, angleDeg int, r, g, b byte) {
	rad := float64(angleDeg) * math.Pi / 180.0
	cos := math.Cos(-rad)
	sin := math.Sin(-rad)

	bbox := int(math.Sqrt(DIGIT_W*DIGIT_W+DIGIT_H*DIGIT_H)/2 + STROKE_R + AA + 1)

	subStep := 1.0 / SS
	subStart := -0.5 + subStep/2.0
	subCount := float64(SS * SS)

	for dy := -bbox; dy <= bbox; dy++ {
		for dx := -bbox; dx <= bbox; dx++ {
			covSum := 0.0
			for sj := 0; sj < SS; sj++ {
				for si := 0; si < SS; si++ {
					subDx := float64(dx) + subStart + float64(si)*subStep
					subDy := float64(dy) + subStart + float64(sj)*subStep
					sx := subDx*cos - subDy*sin
					sy := subDx*sin + subDy*cos
					lx := sx + DIGIT_W/2.0
					ly := sy + DIGIT_H/2.0
					covSum += digitCoverage(digit, lx, ly)
				}
			}
			cov := covSum / subCount
			if cov > 0 {
				blendPixel(px, cx+dx, cy+dy, r, g, b, cov)
			}
		}
	}
}

func writeBE(s *bytes.Buffer, v int) {
	var buf [4]byte
	binary.BigEndian.PutUint32(buf[:], uint32(v))
	s.Write(buf[:])
}

func writeChunk(s *bytes.Buffer, typ string, data []byte) {
	writeBE(s, len(data))
	s.WriteString(typ)
	s.Write(data)
	h := crc32.NewIEEE()
	h.Write([]byte(typ))
	h.Write(data)
	writeBE(s, int(h.Sum32()))
}

func encodePng(rgb []byte, w, h int) []byte {
	var ms bytes.Buffer
	ms.Write([]byte{0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A})

	var ihdr bytes.Buffer
	writeBE(&ihdr, w)
	writeBE(&ihdr, h)
	ihdr.WriteByte(8)
	ihdr.WriteByte(2)
	ihdr.WriteByte(0)
	ihdr.WriteByte(0)
	ihdr.WriteByte(0)
	writeChunk(&ms, "IHDR", ihdr.Bytes())

	var fs bytes.Buffer
	for y := 0; y < h; y++ {
		fs.WriteByte(0)
		fs.Write(rgb[y*w*3 : (y+1)*w*3])
	}

	compressed := zlibNgCompress(fs.Bytes())
	writeChunk(&ms, "IDAT", compressed)

	writeChunk(&ms, "IEND", []byte{})
	return ms.Bytes()
}

func main() {
	if len(os.Args) >= 4 && os.Args[1] == "sample" {
		_, png := generateWithCode(os.Args[2])
		if err := os.WriteFile(os.Args[3], png, 0644); err != nil {
			panic(err)
		}
		return
	}

	const WARMUP = 1000
	const RUNS = 20000

	for i := 0; i < WARMUP; i++ {
		generate()
	}

	samples := make([]int64, RUNS)
	total0 := time.Now()
	for i := 0; i < RUNS; i++ {
		t0 := time.Now()
		generate()
		samples[i] = time.Since(t0).Nanoseconds()
	}
	total1 := time.Since(total0)

	sort.Slice(samples, func(i, j int) bool { return samples[i] < samples[j] })

	var sum int64
	for _, s := range samples {
		sum += s
	}

	mean := float64(sum) / RUNS / 1000.0
	p50 := float64(samples[RUNS/2]) / 1000.0
	p95 := float64(samples[int(RUNS*0.95)]) / 1000.0
	p99 := float64(samples[int(RUNS*0.99)]) / 1000.0
	pmin := float64(samples[0]) / 1000.0
	pmax := float64(samples[RUNS-1]) / 1000.0
	wallMs := float64(total1.Milliseconds())

	fmt.Printf("Go captcha benchmark\n")
	fmt.Printf("  warmup=%d, runs=%d\n", WARMUP, RUNS)
	fmt.Printf("  wall  = %.0f ms total (%.0f req/s)\n", wallMs, RUNS*1000.0/wallMs)
	fmt.Printf("  mean  = %8.1f us\n", mean)
	fmt.Printf("  p50   = %8.1f us\n", p50)
	fmt.Printf("  p95   = %8.1f us\n", p95)
	fmt.Printf("  p99   = %8.1f us\n", p99)
	fmt.Printf("  min   = %8.1f us\n", pmin)
	fmt.Printf("  max   = %8.1f us\n", pmax)
}
