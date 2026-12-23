#include <iostream>
#include <string>

#include <bitmap.hpp>
#include <drawer.hpp>
#include <color.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

int main() {
    // ---- bitmap_1c basics ----
    {
        scl2::bitmap_1c bm(8, 4);
        CHECK(bm.width() == 8 && bm.height() == 4, "bitmap_1c size (8x4)");
        CHECK(bm.pixelCount() == 32, "pixelCount == 32");
        CHECK(bm.sizeInBytes() == 4, "packed size == 4 bytes");
        CHECK(bm.getPixel(0, 0) == false, "default pixel is off");
        CHECK(bm.setPixel(0, 0, true) == false, "setPixel returns original value");
        CHECK(bm.getPixel(0, 0) == true, "pixel set to on");
        CHECK(bm.getPixel(7, 3) == false, "unrelated pixel untouched");
        try { bm.getPixel(8, 0); CHECK(false, "should throw on out-of-bounds"); }
        catch (const std::out_of_range&) { CHECK(true, "out-of-bounds getPixel throws"); }
    }

    // ---- resize preserving content with alignment ----
    {
        scl2::bitmap_1c bm(2, 2);
        bm.setPixel(0, 0, true);
        auto big = bm.resize(4, 4, scl2::Alignment::BottomRight);
        CHECK(big.getPixel(2, 2) == true, "resize copies content to BottomRight");
        CHECK(big.getPixel(0, 0) == false, "resize leaves other area empty");
        auto center = bm.resize(4, 4, scl2::Alignment::Center);
        CHECK(center.getPixel(1, 1) == true, "resize copies content to Center");
    }

    // ---- BMP export ----
    {
        scl2::bitmap_1c bm(8, 8);
        bm.setPixel(0, 0, true);
        auto bmp = bm.toBmp();
        // 8x8 -> row bytes = 1, padded to 4 per row, image = 4*8 = 32 bytes
        CHECK(bmp.size() == 14 + 40 + 8 + 32, "BMP file size (14+40+8+32)");
        CHECK(static_cast<unsigned char>(bmp[0]) == 'B' && static_cast<unsigned char>(bmp[1]) == 'M', "BMP magic 'BM'");
        CHECK(static_cast<unsigned char>(bmp[54]) == 255 && static_cast<unsigned char>(bmp[58]) == 0, "palette white/black (bit 1 = dark)");
    }

    // ---- BMP parse (fromBmp) ----
    {
        scl2::bitmap_1c src(8, 4);
        src.setPixel(0, 0, true);
        src.setPixel(7, 0, true);
        src.setPixel(3, 2, true);
        auto bytes = src.toBmp();
        auto back = scl2::bitmap_1c::fromBmp(bytes);
        CHECK(back.width() == 8 && back.height() == 4, "fromBmp round-trip size");
        bool same = true;
        for (size_t y = 0; y < 4; ++y)
            for (size_t x = 0; x < 8; ++x)
                if (back.getPixel(x, y) != src.getPixel(x, y)) same = false;
        CHECK(same, "fromBmp round-trip pixels (bottom-up)");

        // garbage / too-small input throws
        bool threw = false;
        try { scl2::bitmap_1c::fromBmp(scl2::bytearray(3)); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "fromBmp rejects non-BMP data");

        // top-down (negative biHeight): flip pixel rows and negate the height
        auto td = bytes;
        td[22] = std::byte{0xFC}; td[23] = std::byte{0xFF}; td[24] = std::byte{0xFF}; td[25] = std::byte{0xFF}; // -4
        const size_t off = 62, pr = 4, nrows = 4; // off_bits, padded row, rows
        for (size_t y = 0; y < nrows / 2; ++y) {
            for (size_t k = 0; k < pr; ++k) {
                const size_t a = off + y * pr + k;
                const size_t b = off + (nrows - 1 - y) * pr + k;
                std::byte tmp = td[a]; td[a] = td[b]; td[b] = tmp;
            }
        }
        auto tdown = scl2::bitmap_1c::fromBmp(td);
        same = true;
        for (size_t y = 0; y < 4; ++y)
            for (size_t x = 0; x < 8; ++x)
                if (tdown.getPixel(x, y) != src.getPixel(x, y)) same = false;
        CHECK(same, "fromBmp handles top-down (negative height)");

        // inverted palette: entry0 = black, entry1 = white -> 1 bit = light
        auto inv = bytes;
        inv[54] = inv[55] = inv[56] = std::byte{0}; inv[57] = std::byte{0};     // entry0 black
        inv[58] = inv[59] = inv[60] = std::byte{255}; inv[61] = std::byte{0};   // entry1 white
        auto parsed = scl2::bitmap_1c::fromBmp(inv);
        CHECK(parsed.getPixel(0, 0) == false, "fromBmp follows palette order (1=light)");
        CHECK(parsed.getPixel(3, 2) == false, "fromBmp inverted palette other pixel");
    }

    // ---- color BMP parse (bitmap<rgba8>::fromBmp) ----
    {
        // Build a 2x2 BMP: 14-byte file header + 40-byte info header + optional
        // 8-bit palette + DWORD-aligned pixel rows (bottom-up unless negative height).
        auto build_bmp = [](uint16_t bpp, bool top_down,
                            const std::function<void(scl2::bytearray&, size_t)>& fill)
            -> scl2::bytearray {
            const size_t bytes_pp = bpp / 8;
            const size_t padded = ((2 * bytes_pp + 3) / 4) * 4;
            const size_t pal_bytes = (bpp == 8) ? 4 * 256 : 0;
            const size_t off = 54 + pal_bytes;
            scl2::bytearray d(off + 2 * padded, std::byte{0});
            auto u16 = [&](size_t o, uint16_t v) { d[o] = static_cast<std::byte>(v & 0xFF); d[o+1] = static_cast<std::byte>((v>>8)&0xFF); };
            auto u32 = [&](size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) d[o+i] = static_cast<std::byte>((v >> (8*i)) & 0xFF); };
            d[0] = std::byte{'B'}; d[1] = std::byte{'M'};
            u32(2, static_cast<uint32_t>(d.size()));
            u32(10, static_cast<uint32_t>(off));
            u32(14, 40);
            u32(18, 2);                                        // width
            u32(22, top_down ? static_cast<uint32_t>(-2) : 2u); // height
            u16(26, 1);
            u16(28, bpp);
            fill(d, off);
            return d;
        };

        // ---- 24-bit, bottom-up (BGR -> RGB swap) ----
        auto bmp24 = build_bmp(24, false, [](scl2::bytearray& d, size_t off) {
            auto px = [&](size_t y, size_t x, uint8_t b, uint8_t g, uint8_t r) {
                size_t p = off + (1 - y) * 8 + x * 3;   // bottom-up
                d[p] = std::byte{b}; d[p+1] = std::byte{g}; d[p+2] = std::byte{r};
            };
            px(0, 0, 0, 0, 255);     // red   -> BGR(0,0,255)
            px(0, 1, 0, 255, 0);     // green -> BGR(0,255,0)
            px(1, 0, 255, 0, 0);     // blue  -> BGR(255,0,0)
            px(1, 1, 255, 255, 255); // white
        });
        auto r24 = scl2::bitmap<scl2::rgba8>::fromBmp(bmp24);
        CHECK(r24.width() == 2 && r24.height() == 2, "24-bit fromBmp size");
        CHECK(r24.getPixel(0, 0) == scl2::rgba8(255, 0, 0, 255), "24-bit (0,0) red (BGR swap)");
        CHECK(r24.getPixel(1, 0) == scl2::rgba8(0, 255, 0, 255), "24-bit (1,0) green");
        CHECK(r24.getPixel(0, 1) == scl2::rgba8(0, 0, 255, 255), "24-bit (0,1) blue");
        CHECK(r24.getPixel(1, 1) == scl2::rgba8(255, 255, 255, 255), "24-bit (1,1) white");

        // ---- 24-bit, top-down (negative height) ----
        auto bmp24td = build_bmp(24, true, [](scl2::bytearray& d, size_t off) {
            auto px = [&](size_t y, size_t x, uint8_t b, uint8_t g, uint8_t r) {
                size_t p = off + y * 8 + x * 3;         // top-down
                d[p] = std::byte{b}; d[p+1] = std::byte{g}; d[p+2] = std::byte{r};
            };
            px(0, 0, 0, 0, 255);     // red at (0,0)
            px(1, 1, 255, 255, 255); // white at (1,1)
        });
        auto r24td = scl2::bitmap<scl2::rgba8>::fromBmp(bmp24td);
        CHECK(r24td.getPixel(0, 0) == scl2::rgba8(255, 0, 0, 255), "24-bit top-down (0,0) red");
        CHECK(r24td.getPixel(1, 1) == scl2::rgba8(255, 255, 255, 255), "24-bit top-down (1,1) white");

        // ---- 32-bit with alpha ----
        auto bmp32 = build_bmp(32, false, [](scl2::bytearray& d, size_t off) {
            auto px = [&](size_t y, size_t x, uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
                size_t p = off + (1 - y) * 8 + x * 4;
                d[p] = std::byte{b}; d[p+1] = std::byte{g}; d[p+2] = std::byte{r}; d[p+3] = std::byte{a};
            };
            px(0, 0, 0, 0, 255, 128); // red, alpha 128
            px(1, 1, 0, 0, 0, 0);     // transparent black
        });
        auto r32 = scl2::bitmap<scl2::rgba8>::fromBmp(bmp32);
        CHECK(r32.getPixel(0, 0) == scl2::rgba8(255, 0, 0, 128), "32-bit alpha preserved");
        CHECK(r32.getPixel(1, 1) == scl2::rgba8(0, 0, 0, 0), "32-bit transparent black");

        // ---- 8-bit with palette ----
        auto bmp8 = build_bmp(8, false, [](scl2::bytearray& d, size_t off) {
            d[54+0] = std::byte{0}; d[54+1] = std::byte{0}; d[54+2] = std::byte{255}; d[54+3] = std::byte{0}; // 0 = red
            d[54+4] = std::byte{0}; d[54+5] = std::byte{255}; d[54+6] = std::byte{0}; d[54+7] = std::byte{0}; // 1 = green
            d[off + 0*4 + 0] = std::byte{0};   // bottom row (y=1): [0, 1]
            d[off + 0*4 + 1] = std::byte{1};
            d[off + 1*4 + 0] = std::byte{1};   // top row (y=0): [1, 0]
            d[off + 1*4 + 1] = std::byte{0};
        });
        auto r8 = scl2::bitmap<scl2::rgba8>::fromBmp(bmp8);
        CHECK(r8.getPixel(0, 0) == scl2::rgba8(0, 255, 0, 255), "8-bit palette (0,0) green");
        CHECK(r8.getPixel(1, 0) == scl2::rgba8(255, 0, 0, 255), "8-bit palette (1,0) red");
        CHECK(r8.getPixel(0, 1) == scl2::rgba8(255, 0, 0, 255), "8-bit palette (0,1) red");
        CHECK(r8.getPixel(1, 1) == scl2::rgba8(0, 255, 0, 255), "8-bit palette (1,1) green");

        // ---- 1-bit loader rejects color BMP ----
        bool threw = false;
        try { scl2::bitmap_1c::fromBmp(bmp24); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "bitmap_1c::fromBmp rejects 24-bit BMP");
    }

    // ---- row padding (byte / 32-bit alignment) ----
    {
        // width 10 -> ceil(10/8) = 2 bytes per row (byte aligned)
        scl2::bitmap_1c bm(10, 3);
        CHECK(bm.row_bytes() == 2, "byte-aligned row bytes for width 10");
        CHECK(bm.sizeInBytes() == 6, "padded size = 2 * 3");
        bm.setPixel(9, 0, true);
        CHECK(bm.getPixel(9, 0) == true, "pixel at row end");
        CHECK(bm.getPixel(0, 1) == false, "next row starts fresh (padding gap)");

        // 32-bit aligned rows
        scl2::bitmap_1c bm32(10, 3, 4);
        CHECK(bm32.row_align() == 4, "row align = 4");
        CHECK(bm32.row_bytes() == 4, "32-bit aligned row bytes for width 10");
        CHECK(bm32.sizeInBytes() == 12, "size = 4 * 3");

        // set_row_align reallocation clears pixels (resize semantics)
        scl2::bitmap_1c bm2(10, 3);
        bm2.setPixel(9, 0, true);
        bm2.set_row_align(4);
        CHECK(bm2.row_bytes() == 4, "set_row_align reallocates to 4");
        CHECK(bm2.getPixel(9, 0) == false, "set_row_align clears pixels (resize semantics)");
    }

    // ---- scaling (nearest-neighbor integer) ----
    {
        scl2::bitmap_1c bm(3, 2);
        bm.setPixel(0, 0, true);
        bm.setPixel(2, 1, true);
        auto big = bm.scaled(3);
        CHECK(big.width() == 9 && big.height() == 6, "scaled size 3x (9x6)");
        CHECK(big.getPixel(0, 0) && big.getPixel(2, 2), "upscaled pixel block (0,0)");
        CHECK(big.getPixel(6, 4) && big.getPixel(8, 5), "upscaled pixel block (2,1)");
        CHECK(big.getPixel(3, 0) == false, "gap stays empty after upscale");
        CHECK(bm.scaled(1).width() == 3, "scale 1 returns same size");

        auto small = big.scaled_down(3);
        CHECK(small.width() == 3 && small.height() == 2, "scaled_down back to 3x2");
        CHECK(small.getPixel(0, 0) == true && small.getPixel(2, 1) == true, "downscale recovers pixels");

        // color bitmap scaling
        scl2::bitmap<scl2::color> cb(2, 2, scl2::colors::white);
        cb.setPixel(1, 1, scl2::colors::red);
        auto cb2 = cb.scaled(2);
        CHECK(cb2.width() == 4 && cb2.height() == 4, "color scaled size 2x");
        CHECK(cb2.getPixel(3, 3) == scl2::colors::red, "color scaled pixel");
        CHECK(cb2.getPixel(0, 0) == scl2::colors::white, "color scaled background");
    }

    // ---- fit_into (Stretch modes) ----
    {
        scl2::bitmap_1c src(4, 2);
        src.setPixel(0, 0, true); // top-left
        src.setPixel(3, 1, true); // bottom-right

        // Fill: non-uniform stretch over the whole 8x8 target
        auto fill = src.fit_into(8, 8, scl2::Stretch::Fill);
        CHECK(fill.width() == 8 && fill.height() == 8, "fill target size");
        CHECK(fill.getPixel(0, 0) == true, "fill (0,0) = src(0,0)");
        CHECK(fill.getPixel(7, 7) == true, "fill (7,7) = src(3,1)");

        // Contain: scale=2 -> 8x4, letterboxed vertically, centered
        auto contain = src.fit_into(8, 8, scl2::Stretch::Contain);
        CHECK(contain.getPixel(0, 2) == true, "contain src(0,0) at (0,2)");
        CHECK(contain.getPixel(6, 4) == true, "contain src(3,1) at (6,4)");
        CHECK(contain.getPixel(0, 0) == false, "contain letterbox top");
        CHECK(contain.getPixel(0, 6) == false, "contain letterbox bottom");

        // Center: original size 4x2 centered -> ox=2, oy=3
        auto center = src.fit_into(8, 8, scl2::Stretch::Center);
        CHECK(center.getPixel(2, 3) == true, "center src(0,0) at (2,3)");
        CHECK(center.getPixel(5, 4) == true, "center src(3,1) at (5,4)");
        CHECK(center.getPixel(0, 0) == false, "center margin empty");

        // Tile: repeat 4x2 over 8x8, starting at top-left
        auto tile = src.fit_into(8, 8, scl2::Stretch::Tile, scl2::Alignment::TopLeft);
        CHECK(tile.getPixel(0, 0) == true, "tile (0,0) = src(0,0)");
        CHECK(tile.getPixel(4, 0) == true, "tile (4,0) repeats src(0,0)");
        CHECK(tile.getPixel(7, 1) == true, "tile (7,1) = src(3,1)");
        CHECK(tile.getPixel(5, 5) == false, "tile (5,5) = src(1,1)");
    }
    {
        // Cover: 4x2 -> 8x8, scale=4 -> 16x8, crops left/right, centered
        scl2::bitmap_1c csrc(4, 2);
        csrc.setPixel(1, 0, true);
        csrc.setPixel(2, 1, true);
        auto cover = csrc.fit_into(8, 8, scl2::Stretch::Cover);
        CHECK(cover.getPixel(0, 0) == true, "cover (0,0) = src(1,0)");
        CHECK(cover.getPixel(4, 4) == true, "cover (4,4) = src(2,1)");
        CHECK(cover.getPixel(7, 7) == true, "cover (7,7) = src(2,1)");
    }

    // ---- grayscale blend + pen/brush ----
    {
        scl2::bitmap<uint8_t> gray(16, 16, 0); // all black
        scl2::drawer<uint8_t> d(gray, 255, 0); // white pen

        // blend_at: 50% white onto black -> 128
        d.blend_at(4, 4, 255, 128);
        CHECK(gray.getPixel(4, 4) == 128, "50% blend gives mid gray");

        // opaque crossing lines leave no gap / white seam
        d.draw_line(0, 0, 15, 15);
        d.draw_line(15, 0, 0, 15);
        CHECK(gray.getPixel(7, 7) == 255, "crossing opaque lines stay opaque");

        // pen (outline) vs brush (fill)
        scl2::pen<uint8_t> p(200);
        scl2::brush<uint8_t> b(100);
        d.set_pen(p);
        d.set_brush(b);
        d.draw_rectangle(0, 0, 5, 5, scl2::fill_mode::solid);  // brush 100
        d.draw_rectangle(8, 8, 12, 12, scl2::fill_mode::none); // pen 200
        CHECK(gray.getPixel(2, 2) == 100, "solid fill uses brush color");
        CHECK(gray.getPixel(8, 8) == 200, "outline uses pen color");
    }

    // ---- rgba8 storage + anti-aliased drawing ----
    {
        scl2::bitmap<scl2::rgba8> rgb(8, 8);
        CHECK(rgb.getPixel(0, 0) == scl2::rgba8(0, 0, 0, 255), "rgba8 default pixel is opaque black");
        rgb.setPixel(1, 1, scl2::rgba8(255, 0, 0));
        CHECK(rgb.getPixel(1, 1) == scl2::rgba8(255, 0, 0), "rgba8 set/get round-trip");

        scl2::drawer<scl2::rgba8> d(rgb, scl2::rgba8(255, 255, 255), scl2::rgba8(0, 0, 0));

        // semi-transparent red over opaque black -> (128,0,0)
        d.blend_at(0, 0, scl2::rgba8(255, 0, 0, 128), 255);
        CHECK(rgb.getPixel(0, 0) == scl2::rgba8(128, 0, 0, 255), "source-over blend over opaque bg");

        // AA horizontal line: all full intensity, no intermediate gray
        d.draw_line_aa(0, 2, 7, 2);
        bool hline_ok = true;
        for (int x = 0; x < 8; ++x)
            if (rgb.getPixel(x, 2) != scl2::rgba8(255, 255, 255, 255)) hline_ok = false;
        CHECK(hline_ok, "AA horizontal line fully opaque");
        CHECK(rgb.getPixel(3, 3) == scl2::rgba8(0, 0, 0, 255), "AA horizontal leaves row below untouched");

        // AA shallow diagonal: neighbor pixels get intermediate gray
        d.draw_line_aa(0, 5, 7, 6);
        const auto p_lo = rgb.getPixel(3, 5);
        const auto p_hi = rgb.getPixel(3, 6);
        CHECK(p_lo.r > 0 && p_lo.r < 255, "AA shallow line low pixel is in between");
        CHECK(p_hi.r > 0 && p_hi.r < 255, "AA shallow line high pixel is in between");
        CHECK(p_lo.r > p_hi.r, "AA low pixel stronger than high pixel");

        // AA circle: hard-edge 1-bit must be unaffected (draw_circle_aa on bool)
        scl2::bitmap_1c bw(9, 9);
        scl2::drawer<bool> dbw(bw, true, false);
        dbw.draw_circle_aa(4.0, 4.0, 3.0);
        CHECK(bw.getPixel(4, 4) == false, "AA circle on 1-bit: center empty (ring)");
        CHECK(bw.getPixel(4, 1) == true, "AA circle on 1-bit: top on ring");
    }

    // ---- drawer: line (Bresenham) ----
    {
        scl2::bitmap_1c bm(16, 16);
        scl2::drawer<bool> d(bm, true, false);
        d.draw_line(0, 0, 15, 15);
        CHECK(bm.getPixel(0, 0) && bm.getPixel(7, 7) && bm.getPixel(15, 15), "diagonal line drawn");
        CHECK(bm.getPixel(0, 15) == false, "opposite corner empty");
    }

    // ---- drawer: rectangle outline vs solid ----
    {
        scl2::bitmap_1c outline(10, 10);
        scl2::drawer<bool> d1(outline, true, false);
        d1.draw_rectangle(2, 2, 6, 6, scl2::fill_mode::none);
        CHECK(outline.getPixel(2, 2) && outline.getPixel(6, 6), "rect outline corners");
        CHECK(outline.getPixel(4, 4) == false, "rect outline center empty");

        scl2::bitmap_1c solid(10, 10);
        scl2::drawer<bool> d2(solid, true, false);
        d2.draw_rectangle(2, 2, 6, 6, scl2::fill_mode::solid);
        CHECK(solid.getPixel(4, 4), "rect solid center filled");
        CHECK(solid.getPixel(1, 1) == false, "rect solid outside empty");
    }

    // ---- drawer: circle (floating-point ring algorithm) ----
    {
        scl2::bitmap_1c ring(21, 21);
        scl2::drawer<bool> d(ring, true, false);
        d.draw_circle(10.0, 10.0, 5.0, scl2::fill_mode::none);
        CHECK(ring.getPixel(10, 5),  "ring top");
        CHECK(ring.getPixel(10, 14), "ring bottom (inner band)");
        CHECK(ring.getPixel(5, 10),  "ring left");
        CHECK(ring.getPixel(14, 10), "ring right (inner band)");
        CHECK(ring.getPixel(10, 10) == false, "ring center empty");

        // A radius-5 ring is about 2*pi*5 ~ 31 pixels; check a sane range.
        size_t on = 0;
        for (size_t y = 0; y < ring.height(); ++y)
            for (size_t x = 0; x < ring.width(); ++x)
                if (ring.getPixel(x, y)) ++on;
        CHECK(on >= 24 && on <= 48, "ring pixel count in range");

        scl2::bitmap_1c solid(21, 21);
        scl2::drawer<bool> d2(solid, true, false);
        d2.draw_circle(10.0, 10.0, 5.0, scl2::fill_mode::solid);
        CHECK(solid.getPixel(10, 10), "solid circle center filled");
        CHECK(solid.getPixel(10, 5),  "solid circle reaches top");
        CHECK(solid.getPixel(0, 0) == false, "solid circle corner empty");
    }

    // ---- color bitmap + drawer (scl2::color as pixel) ----
    {
        scl2::bitmap<scl2::color> bm(8, 8, scl2::colors::white);
        scl2::drawer<scl2::color> d(bm, scl2::colors::red, scl2::colors::white);
        d.draw_rectangle(1, 1, 3, 3, scl2::fill_mode::solid);
        CHECK(bm.getPixel(2, 2) == scl2::colors::red, "color rect filled red");
        CHECK(bm.getPixel(0, 0) == scl2::colors::white, "color outside stays white");

        scl2::drawer<scl2::color> d2(bm, scl2::colors::blue, scl2::colors::white);
        d2.draw_pixel(7, 7);
        CHECK(bm.getPixel(7, 7) == scl2::colors::blue, "color pen switch to blue");
    }

    if (failed == 0) std::cout << "ALL PASS" << std::endl;
    else std::cout << failed << " FAILED" << std::endl;
    return failed;
}
