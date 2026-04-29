# captcha
> [English](README.md)

一个**轻量**的 4 位数字验证码渲染器。**~500 行代码、零原生依赖** —— 不用 FreeType、Skia、GDI+,只要有语言运行时的地方就能跑。
起因很朴素:常见的验证码渲染库**二进制动辄接近 10 MB**,而且**跨平台支持很糟糕** —— 不同 Linux 发行版要装不同的系统字体和动态库,容器里少一样就渲染不出来。于是干脆从头写一个轻量替代品。

**定位是"防脚本",不是"反爬虫对抗"。** 它的作用是挡掉随手写的小 bot,确保表单提交方是人类用户;**不主张**抗 OCR、抗专业攻击者、抗大模型识别。

实现层面用了向量折线字模 + 距离场抗锯齿(SDF)+ 2× 超采样 + 手写 PNG 编码器。C# 版本是生产代码。出于兴趣,后来又把同一套算法用 C / Go / Java / Rust 各实现了一遍,顺手做了跨语言性能对比 —— 见下文。

## 视觉样张

5 种语言渲染相同的 5 个 4 位验证码。算法、参数完全一致;视觉差异只来自各语言的 RNG 实现(决定背景色、抖动、干扰线位置、噪点)。80×30 PNG,每张约 1 KB。

|        | 0123 | 4567 | 8901 | 2468 | 1357 |
|--------|------|------|------|------|------|
| **C#**   | ![](samples/csharp-0123.png) | ![](samples/csharp-4567.png) | ![](samples/csharp-8901.png) | ![](samples/csharp-2468.png) | ![](samples/csharp-1357.png) |
| **Rust** | ![](samples/rust-0123.png)   | ![](samples/rust-4567.png)   | ![](samples/rust-8901.png)   | ![](samples/rust-2468.png)   | ![](samples/rust-1357.png)   |
| **C**    | ![](samples/c-0123.png)      | ![](samples/c-4567.png)      | ![](samples/c-8901.png)      | ![](samples/c-2468.png)      | ![](samples/c-1357.png)      |
| **Java** | ![](samples/java-0123.png)   | ![](samples/java-4567.png)   | ![](samples/java-8901.png)   | ![](samples/java-2468.png)   | ![](samples/java-1357.png)   |
| **Go**   | ![](samples/go-0123.png)     | ![](samples/go-4567.png)     | ![](samples/go-8901.png)     | ![](samples/go-2468.png)     | ![](samples/go-1357.png)     |

每张图的渲染流程:浅色随机背景 → 5 条 Bresenham 干扰线 → 4 位数字(随机颜色 + ±15° 旋转 + ±2 px 横纵抖动)→ 50 个噪点。

自己生成任意一张:

```bash
cd csharp && dotnet run -c Release bench.cs sample 4567 out.png
cd rust   && ./target/release/captcha sample 4567 out.png
cd c      && ./captcha sample 4567 out.png
cd java   && java Captcha sample 4567 out.png
cd go     && go run captcha.go sample 4567 out.png
```

## 性能 benchmark

测试机器:Apple Silicon arm64,macOS Darwin 25.4,单线程。每语言 1000 次预热 + 20000 次测量。每次迭代渲染一整张 80×30 PNG。

| # | 语言 | 工具链 | mean (μs) | p50 | p95 | p99 | min | req/s |
|---|---|---|---:|---:|---:|---:|---:|---:|
| 1 | C     | clang -O3, zlib-ng        | 680.5 | 682.0 |  868.0 |  931.0 | 325.0 | 1469 |
| 2 | Rust  | 1.91, `lto=fat`, zlib-ng  | 722.0 | 723.1 |  928.4 |  995.0 | 299.6 | 1385 |
| 3 | Java  | OpenJDK 25, FFM + zlib-ng | 766.7 | 770.3 |  972.2 | 1037.4 | 371.8 | 1304 |
| 4 | C#    | .NET 10 Release, zlib-ng  | 770.8 | 774.8 |  999.3 | 1069.9 | 328.2 | 1297 |
| 5 | Go    | 1.25, cgo + zlib-ng       | 832.7 | 836.6 | 1059.9 | 1133.1 | 382.8 | 1201 |

最初 C# 莫名其妙地第一(758 μs)。挖了一下发现是 .NET 6+ 默认捆绑了 [zlib-ng](https://github.com/zlib-ng/zlib-ng),其他 4 个语言默认都没带。把所有人都接到 zlib-ng 上(C / Rust 直接链,Java 通过 JDK 22+ 的 FFM,Go 通过 cgo)之后,5 名差距压到 ~150 μs —— 原生略胜托管,符合预期。

这个 benchmark 是数值 + 压缩密集场景。换工作负载形状(IO 密集、并发请求、GC 敏感路径)排名会完全不同。

## 算法

### 渲染流程

```
1. 80×30 字节缓冲填浅色随机背景(RGB 220-255)
2. 画 5 条 Bresenham 干扰线(深色,RGB 100-200)
3. 对 4 个数字中的每一个:
   a. 随机角度 ±15°、x 抖动 ±2 px、y 抖动 ±2 px、随机深色
   b. 对数字外接框内的每个像素:
      i.   在 2×2 子像素网格上取 4 个采样点
      ii.  反向旋转每个子样本到字符局部坐标
      iii. 计算子样本到最近线段的距离
      iv.  距离 → 覆盖率:
              dist <  STROKE_R          → 1.0(完全在笔画内)
              STROKE_R..STROKE_R+AA     → 线性衰减(抗锯齿带)
              dist >= STROKE_R+AA       → 0.0(笔画外)
      v.   4 个子样本覆盖率取平均
   c. 用最终覆盖率作为 alpha,把数字颜色和当前背景混合
4. 撒 50 个随机噪点
5. PNG 编码:signature + IHDR + IDAT(zlib 压缩的扫描线)+ IEND
```

### 为什么用距离场

位图字体在任意角度旋转下会出现明显锯齿。矢量字体引擎(FreeType / Skia / GDI+)处理旋转完美,但**体积大、有原生依赖、部署起来麻烦**(需要原生库、字体文件、平台特定的 ABI)。

中间路线:**把每个数字定义成多段折线,对每个输出像素求到最近线段的精确距离**。距离小于笔画半径 → 全覆盖;在 AA 带宽内 → 线性衰减;超过 → 0。配合 2×2 超采样,在 80×30 的尺寸下视觉上和真正的矢量光栅化几乎不可区分,而且代码 ~500 行就够、零依赖。

### 字模数据格式

每个数字 = 一组多边形折线(polyline)。每条折线是平铺的 `(x, y)` 双精度浮点数,坐标在 `[0, 1]²` 归一化盒子里。渲染时再缩放到实际像素尺寸。

```c
// 数字 "1":三条折线(帽子、主干、底座)
static const double D1_S0[] = {0.30, 0.20, 0.50, 0.05};   // 帽子
static const double D1_S1[] = {0.50, 0.05, 0.50, 0.95};   // 主干
static const double D1_S2[] = {0.25, 0.95, 0.75, 0.95};   // 底座

// 数字 "0":单条闭合椭圆,13 个顶点
static const double D0_S0[] = {
    0.50, 0.05, 0.78, 0.10, 0.95, 0.28, 1.00, 0.50,
    0.95, 0.72, 0.78, 0.90, 0.50, 0.95, 0.22, 0.90,
    0.05, 0.72, 0.00, 0.50, 0.05, 0.28, 0.22, 0.10,
    0.50, 0.05
};
```

**加新字符:** 把这个字符的折线定义追加到 `FONT` 表里就行。渲染器对字符本身不关心,它只画给它的折线数据。加 A-Z 26 个大写字母大概是 26 项 × 10-15 顶点 ≈ 50 行数据。

### 可调参数

| 参数 | 默认值 | 影响 |
|---|---|---|
| `DIGIT_W × DIGIT_H` | 11×18 px | 单个数字显示尺寸 |
| `STROKE_R` | 1.0 px | 笔画半径 —— 越大字越粗 |
| `AA` | 1.0 px | 抗锯齿衰减带宽 —— 越大边缘越柔 |
| `SS` | 2 | 超采样倍率(2 = 每像素 2×2 个子样本;开销随平方增长) |
| `X_STEP` | 17 px | 数字横向中心间距 |
| `X_JITTER`, `Y_JITTER` | ±2 px | 每个数字位置随机抖动幅度 |

## 跑 benchmark

5 个一起跑:

```bash
make all
```

单独跑某个语言:

```bash
make csharp    # 需要 .NET 10
make rust      # 需要 Rust 1.70+
make c         # 需要 clang + zlib-ng-compat (brew install zlib-ng-compat)
make java      # 需要 JDK 22+ + zlib-ng-compat(FFM API 绑定)
make go        # 需要 Go 1.22+ + zlib-ng-compat(cgo 绑定)
```

或者直接命令行调用:

```bash
cd csharp && dotnet run -c Release bench.cs
cd rust   && cargo run --release --quiet
make c                                           # 比手写 include/lib 路径方便
cd java   && javac Captcha.java && java Captcha
cd go     && go run captcha.go
```

每个版本输出格式相同:

```
<lang> captcha benchmark
  warmup=1000, runs=20000
  wall  = 17899 ms total (1117 req/s)
  mean  =    894.9 us
  p50   =    893.0 us
  p95   =   1084.0 us
  p99   =   1157.0 us
  min   =    496.0 us
  max   =  12636.0 us
```

## 目录结构

```
captcha/
├── README.md          (英文)
├── README.zh-CN.md    (中文)
├── LICENSE            (MIT)
├── Makefile
├── samples/           # 上面视觉样张表用的 PNG
├── csharp/
│   └── bench.cs       # .NET 10 单文件程序
├── rust/
│   ├── Cargo.toml
│   └── src/main.rs
├── c/
│   └── captcha.c
├── java/
│   └── Captcha.java
└── go/
    ├── go.mod
    └── captcha.go
```



## 许可

MIT。见 [LICENSE](LICENSE)。
