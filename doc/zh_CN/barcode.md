# barcode - 一维条码编码器

+ 名称: Barcode
+ 命名空间: `scl2::barcode`
+ 文档版本: `1.1.0`

## CMake 信息

| 项目 | 值 |
|---------|---------|
| 命名空间 | `SharedCppLib2` |
| 库 | `barcode`（依赖 `bitmap`） |

引入方式：
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(target SharedCppLib2::barcode)
```

## 描述

一维条码编码器。模块只产出 1 位图像（`bitmap_1c`）；放大、写文件、以及条码下方的
可读文字都由调用方负责（库内没有字体渲染）。

| `Standard` | 数据 | 校验符 | 模块 |
|------------|------|--------|------|
| `code39`   | `0-9`、`A-Z`、`- . 空格 $ / + %`（43 个） | 可选，mod 43 | 每字符 9 个元素（3 个宽），字符间 1 个窄间隙 |
| `code128`  | 通过 A / B / C 三套码表覆盖 ASCII 0..127 | 强制，mod 103 | 每符号 11 个模块，终止符 13 个 |
| `ean13`    | 13 位数字，或省略校验位的 12 位 | 强制，mod 10 | 95 个模块，护线画得更高 |
| `upca`     | 12 位数字，或省略校验位的 11 位 | 强制，mod 10 | 95 个模块，与首位为 0 的 EAN-13 完全相同 |
| `ean8`     | 8 位数字，或省略校验位的 7 位 | 强制，mod 10 | 67 个模块，护线画得更高 |

Code 39 与 Code 128 是变长的；EAN / UPC 一族是定长的。Code 39 自校验，默认不带
校验符；Code 128 一定带。Code 128 在 C 码表里把两位数字压成一个符号，所以数字内容
会短很多。

EAN / UPC 的护线（起始、中间、终止三处标记）比数据条画得更高 —— 就是两端那两条、
中间那一条伸进可读数字区的细线。`element::guard` 标记它们，`generate()` 按整幅高度
绘制。

> [!NOTE]
> **没有解码器** —— 本模块只做编码。

## 快速开始

```cpp
#include <SharedCppLib2/barcode.hpp>
#include <SharedCppLib2/fileio.hpp>

scl2::barcode::options opt;      // 默认 Code 128
auto bm = scl2::barcode::encoder::generate("Hello, world!", opt);

scl2::writeFile("code128.bmp", bm.toBmp());
```

```cpp
scl2::barcode::options opt;
opt.standard = scl2::barcode::Standard::code39;
opt.wide_ratio = 3;              // 宽元素 = 3 个模块
opt.checksum = true;             // 追加 mod-43 校验符

auto bm = scl2::barcode::encoder::generate("CODE39", opt);
```

```cpp
scl2::barcode::options opt;
opt.standard = scl2::barcode::Standard::ean13;
opt.guard_extension = 5;         // 护线向下伸出的模块数

auto bm = scl2::barcode::encoder::generate("5901234123457", opt);
```

## 选项

```cpp
struct options {
    Standard standard = Standard::code128;
    int module_width = 2;     // 每个窄模块的像素数（>= 1）
    int height = 50;          // 数据条高度（像素，>= 1）
    int quiet_zone = 10;      // 两侧静区宽度的下限，单位是模块
    int wide_ratio = 3;       // 仅 Code 39：宽元素的模块数（2 或 3）
    bool checksum = false;    // 仅 Code 39：追加 mod-43 校验符
    int guard_extension = 5;  // 仅 EAN / UPC：护线伸出的模块数
    bool guard_above = false; // 仅 EAN / UPC：向上也伸出同样的长度
};
```

`quiet_zone` 是**下限**，以模块计数。每种码制有自己的下限 —— Code 39 / Code 128 为 10，
EAN-13 为 11，UPC-A 为 9，EAN-8 为 7 —— 填得比下限小时会被抬到下限。

`guard_extension` 以模块计数并乘上 `module_width`，所以有护线时的图高是
`height + guard_extension * module_width` 像素（开了 `guard_above` 时上下各一段）。

## API 参考

### encoder（静态方法）

| 方法 | 说明 |
|------|------|
| `generate(data, opt)` | 编码并返回图像（含静区） |
| `elements(data, opt)` | 模块序列：交替的条 / 空，以条开始；不含静区 |
| `code39_checksum(data)` | mod-43 校验字符（一个字符，不是整个符号） |
| `code128_checksum(data)` | 同一份数据经 `elements()` 那条路径得到的 mod-103 校验值 |
| `ean_check_digit(digits)` | 尚未带校验位的 GTIN 数字串的 mod-10 校验位 |
| `can_encode(data, standard)` | 按给定码制能否编码（空串返回 `false`） |

`elements()` 是图像下面那一层：`generate()` 就是渲染这些段。宽度为 1 的元素就是窄模块，
所以符号宽度 = `sum(width) + 2 * quiet_zone` 个模块。

### 类型

- `Standard` —— `code39` / `code128` / `ean13` / `ean8` / `upca`。
- `options` —— 见上。
- `element` —— 一段横向连续的同色模块：

```cpp
struct element {
    uint8_t width = 1;   // 宽度（模块）
    bool guard = false;  // 属于护线：要画得更高
};
```

只有 EAN / UPC 一族会置 `guard`；Code 39 与 Code 128 产出的元素 `guard` 恒为 false，
因此 `guard_extension` 对它们没有影响。

## 错误处理

无法表示的输入会抛 `std::invalid_argument`：

| 情况 | 消息 |
|------|------|
| 空数据 | `barcode: Code 39 / Code 128 needs at least one character` |
| Code 39 里的小写或其它不支持的字符 | `barcode: not encodable in Code 39: 'x'` |
| Code 39 数据里出现 `*` | `barcode: '*' delimits Code 39 and cannot be data` |
| Code 128 里大于 127 的字节 | `barcode: Code 128 encodes ASCII only (0..127)` |
| EAN / UPC 里出现非数字 | `barcode: EAN takes digits only, got 'x'` |
| EAN / UPC 位数不对 | `barcode: EAN-13 takes 12 or 13 digits` |
| EAN / UPC 校验位不对 | `barcode: EAN-13 check digit is '7', not '0'` |
| `wide_ratio` 不在 2..3 | `barcode: Code 39 wide_ratio must be 2 or 3` |
| `module_width` / `height` 小于 1、`quiet_zone` / `guard_extension` 为负 | 由 `generate()` 检查 |

## 说明

- **黑色模块是 `true`。** 与 `toBmp()` 一致：调色板第 0 项是白，第 1 项是黑。
- **Code 39 不能编码小写。** 完整 ASCII 的 Code 39（`+A` 那种两字符组合）没有实现；
  如果读码器接受，先把文本折成大写。
- **Code 128 的 A / B / C 是贪心选择，不是最优。** 连续数字达到 6 个（数据末尾 4 个、
  开头 4 个）就切到 C 码表，这是规范里的经验规则；完整做一遍动态规划在混合数据上还能再省
  一两个符号。当前码表放不下的字符：单独一个时用 `SHIFT`（保持当前码表），连续多个时切换码表。
  FNC1..FNC4（GS1-128）没有开放。
- **校验符是符号的一部分。** Code 128 与 EAN / UPC 一定包含；Code 39 只有
  `opt.checksum` 打开时才包含，此时读码器也必须配置成「期待校验符」。
- **EAN / UPC 收两种输入**：比完整长度少一位时补上算出的校验位；等于完整长度时校验，
  不符就拒绝。EAN-13 与 UPC-A 是两个独立码制而不是一个，因为 12 位数字本身就是一条
  完整的 UPC-A，合并会与「缺校验位的 EAN-13」冲突。
- **护线。** 起始（`101`）、中间（`01010`）、终止（`101`）三处图案标为 `element::guard`，
  按整幅高度绘制，于是它们比数据条向下多出 `guard_extension` 个模块（开 `guard_above`
  时向上也伸出）。多出来的那块正是印刷可读数字的位置。护线仍然只有 1 个模块宽——
  不同的只是高度。
- **不在条下方画文字。** 用 `generate()` 拿条码，文字自己画；模块不认识字体。

## 限制与路线图

- 没有解码（见上）。
- Code 39 只覆盖 43 个字符，不产出完整 ASCII 的两字符组合。
- Code 128 不开放 FNC 符号，因此不支持 GS1-128。
- EAN-2 / EAN-5 附加码没有实现，Codabar、ITF、Code 93 也没有。

## 相关模块

- [bitmap](bitmap.md) —— 编码器产出的 `bitmap_1c`，以及 BMP 读写。
- [qrcode](qrcode.md) —— 对应的二维（矩阵）码制。
- [png](png.md) —— 输出图像的另一种方式。
