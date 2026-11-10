# barcode - Linear Barcode Encoder

+ Name: Barcode
+ Namespace: `scl2::barcode`
+ Document Version: `1.1.0`

## CMake Info

| Item | Value |
|---------|---------|
| Namespace | `SharedCppLib2` |
| Library | `barcode` (depends on `bitmap`) |

To include:
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(target SharedCppLib2::barcode)
```

## Description

Linear (1D) barcode encoders. The module produces 1-bit images
(`bitmap_1c`); scaling, writing a file and drawing the human-readable text
under the bars are the caller's job (the library has no font renderer).

| `Standard` | Data | Check character | Modules |
|------------|------|-----------------|---------|
| `code39`   | `0-9`, `A-Z`, `- . space $ / + %` (43) | optional, mod 43 | 9 elements per character, 3 of them wide, one narrow gap between characters |
| `code128`  | ASCII 0..127 through code sets A / B / C | mandatory, mod 103 | 11 per symbol, 13 for the stop |
| `ean13`    | 13 digits, or 12 without the check digit | mandatory, mod 10 | 95, guard bars drawn taller |
| `upca`     | 12 digits, or 11 without the check digit | mandatory, mod 10 | 95, the same bars as an EAN-13 whose implied first digit is zero |
| `ean8`     | 8 digits, or 7 without the check digit | mandatory, mod 10 | 67, guard bars drawn taller |

Code 39 and 128 are variable length; the EAN / UPC family is fixed length.
Code 39 is self-checking and needs no check character by default; Code 128
always carries one. Code 128 also packs two digits into a single symbol in set
C, so numeric data comes out much shorter.

The EAN / UPC guard patterns (the start, centre and end markers) are printed
taller than the data bars — the two thin lines at the ends and the one in the
middle that run down into the human-readable digits. `element::guard` marks
them and `generate()` draws them at full height.

> [!NOTE]
> There is no decoder — the module only encodes.

## Quick Start

```cpp
#include <SharedCppLib2/barcode.hpp>
#include <SharedCppLib2/fileio.hpp>

scl2::barcode::options opt;      // Code 128 by default
auto bm = scl2::barcode::encoder::generate("Hello, world!", opt);

scl2::writeFile("code128.bmp", bm.toBmp());
```

```cpp
scl2::barcode::options opt;
opt.standard = scl2::barcode::Standard::code39;
opt.wide_ratio = 3;              // wide elements are 3 modules
opt.checksum = true;             // append the mod-43 check character

auto bm = scl2::barcode::encoder::generate("CODE39", opt);
```

```cpp
scl2::barcode::options opt;
opt.standard = scl2::barcode::Standard::ean13;
opt.guard_extension = 5;         // modules the guard bars stick out below

auto bm = scl2::barcode::encoder::generate("5901234123457", opt);
```

## Options

```cpp
struct options {
    Standard standard = Standard::code128;
    int module_width = 2;     // pixels per narrow module (>= 1)
    int height = 50;          // data bar height in pixels (>= 1)
    int quiet_zone = 10;      // minimum quiet zone in modules, on each side
    int wide_ratio = 3;       // Code 39 only: wide element width in modules (2 or 3)
    bool checksum = false;    // Code 39 only: append the mod-43 check character
    int guard_extension = 5;  // EAN / UPC only: how far guard bars stick out, in modules
    bool guard_above = false; // EAN / UPC only: extend above the data bars as well
};
```

`quiet_zone` is a **minimum**, counted in modules. Each standard has its own
floor — 10 for Code 39 / Code 128, 11 for EAN-13, 9 for UPC-A, 7 for EAN-8 —
and a smaller request is raised to it.

`guard_extension` is counted in modules and multiplied by `module_width`, so the
image is `height + guard_extension * module_width` pixels tall when guards are
present (and one more such band when `guard_above` is set).

## API Reference

### encoder (static methods)

| Method | Description |
|--------|-------------|
| `generate(data, opt)` | Encode and return the image, quiet zones included |
| `elements(data, opt)` | The modules as alternating bar / space runs, starting with a bar; no quiet zone |
| `code39_checksum(data)` | The mod-43 check character (one character, not a symbol) |
| `code128_checksum(data)` | The mod-103 check symbol value of the encoding `elements()` would produce |
| `ean_check_digit(digits)` | The mod-10 check digit of a GTIN digit string that does not have one yet |
| `can_encode(data, standard)` | Whether `data` can be encoded in that standard as given (`false` for empty data) |

`elements()` is the level below the image: `generate()` renders these runs. A
1-wide element is a narrow module, so the symbol is
`sum(width) + 2 * quiet_zone` modules wide.

### Types

- `Standard` — `code39` / `code128` / `ean13` / `ean8` / `upca`.
- `options` — see above.
- `element` — one horizontal run:

```cpp
struct element {
    uint8_t width = 1;   // run length in modules
    bool guard = false;  // part of a guard pattern: drawn taller
};
```

Only the EAN / UPC family sets `guard`; Code 39 and Code 128 emit
`guard == false` throughout, so `guard_extension` has no effect there.

## Errors

`std::invalid_argument` is thrown for input the symbology cannot represent:

| Situation | Message |
|-----------|---------|
| empty data | `barcode: Code 39 / Code 128 needs at least one character` |
| lowercase or an unsupported symbol in Code 39 | `barcode: not encodable in Code 39: 'x'` |
| `*` in Code 39 data | `barcode: '*' delimits Code 39 and cannot be data` |
| a byte above 127 in Code 128 | `barcode: Code 128 encodes ASCII only (0..127)` |
| a non-digit in an EAN / UPC string | `barcode: EAN takes digits only, got 'x'` |
| a wrong EAN / UPC length | `barcode: EAN-13 takes 12 or 13 digits` |
| a wrong EAN / UPC check digit | `barcode: EAN-13 check digit is '7', not '0'` |
| `wide_ratio` outside 2..3 | `barcode: Code 39 wide_ratio must be 2 or 3` |
| `module_width` / `height` below 1, negative `quiet_zone` / `guard_extension` | checked by `generate()` |

## Notes

- **The black modules are `true`.** That matches `toBmp()`, which writes palette
  entry 0 as white and entry 1 as black.
- **Code 39 cannot encode lowercase.** Full ASCII Code 39 (the `+A` style two
  character sequences) is not implemented; fold the text to upper case first if
  that is acceptable for the reader in use.
- **Code 128 uses code sets A / B / C greedily**, not optimally. Digits move to
  set C for a run of 6 (4 at the very end of the data, 4 at the start), which is
  the rule of thumb from the specification; a full dynamic-programming pass can
  save another symbol or two on mixed data. A character that the current set
  cannot hold costs `SHIFT` when it stands alone and a code-set switch when more
  of them follow. FNC1..FNC4 (GS1-128) are not exposed.
- **The check character is part of the symbol.** Code 128 and the EAN / UPC
  family always include it; Code 39 includes it when `opt.checksum` is set, and
  the reader must be configured to expect it.
- **EAN / UPC accept the data with or without the check digit**: one digit short
  of the full length gets the computed digit appended, the full length is
  verified and refused when it does not match. EAN-13 and UPC-A are separate
  standards rather than one entry, because a 12-digit string is a complete
  UPC-A and would otherwise be ambiguous with an EAN-13 missing its check
  digit.
- **Guard bars.** The start (`101`), centre (`01010`) and end (`101`) patterns
  are marked `element::guard` and drawn over the full image height, so they
  stick out below the data bars by `guard_extension` modules (and above too,
  with `guard_above`). That is the space the human-readable digits are printed
  in. They are still one module wide — only their height differs.
- **No text under the bars.** Use `generate()` for the bars and draw the text
  yourself; the module knows nothing about fonts.

## Limitations and roadmap

- No decoding (see above).
- Code 39 covers the 43-character set only; the full-ASCII two-character
  sequences are not emitted.
- Code 128 exposes no FNC symbols, so GS1-128 is out of reach.
- EAN-2 / EAN-5 add-on symbols are not implemented, and neither are Codabar,
  ITF or Code 93.

## See Also

- [bitmap](bitmap.md) — the `bitmap_1c` type produced by the encoder, plus BMP I/O.
- [qrcode](qrcode.md) — the 2D counterpart, matrix based.
- [png](png.md) — another way to write the result.
