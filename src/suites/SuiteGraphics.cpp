#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"
#include "core/PixelDiff.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#endif

namespace {

bool writeSolidBmp24(const std::filesystem::path &path, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    if (w <= 0 || h <= 0) return false;
    int rowStride = ((w * 3 + 3) / 4) * 4;
    uint32_t imgSize = static_cast<uint32_t>(rowStride * h);
    uint32_t fileSize = 54u + imgSize;

    std::vector<uint8_t> buf(fileSize, 0);
    // BITMAPFILEHEADER
    buf[0] = 'B'; buf[1] = 'M';
    buf[2] = static_cast<uint8_t>(fileSize & 0xFFu);
    buf[3] = static_cast<uint8_t>((fileSize >> 8) & 0xFFu);
    buf[4] = static_cast<uint8_t>((fileSize >> 16) & 0xFFu);
    buf[5] = static_cast<uint8_t>((fileSize >> 24) & 0xFFu);
    buf[10] = 54;
    // BITMAPINFOHEADER
    buf[14] = 40;
    buf[18] = static_cast<uint8_t>(w & 0xFF);
    buf[19] = static_cast<uint8_t>((w >> 8) & 0xFF);
    buf[20] = static_cast<uint8_t>((w >> 16) & 0xFF);
    buf[21] = static_cast<uint8_t>((w >> 24) & 0xFF);
    buf[22] = static_cast<uint8_t>(h & 0xFF);
    buf[23] = static_cast<uint8_t>((h >> 8) & 0xFF);
    buf[24] = static_cast<uint8_t>((h >> 16) & 0xFF);
    buf[25] = static_cast<uint8_t>((h >> 24) & 0xFF);
    buf[26] = 1;  // planes
    buf[28] = 24; // bpp
    buf[34] = static_cast<uint8_t>(imgSize & 0xFFu);
    buf[35] = static_cast<uint8_t>((imgSize >> 8) & 0xFFu);
    buf[36] = static_cast<uint8_t>((imgSize >> 16) & 0xFFu);
    buf[37] = static_cast<uint8_t>((imgSize >> 24) & 0xFFu);

    for (int y = 0; y < h; ++y) {
        uint8_t *row = buf.data() + 54 + static_cast<size_t>(y) * static_cast<size_t>(rowStride);
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = b;
            row[x * 3 + 1] = g;
            row[x * 3 + 2] = r;
        }
    }
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(reinterpret_cast<const char *>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return ofs.good();
}

// Valid minimal 1x1 baseline JFIF grayscale JPEG (ITU-T T.81)
bool writeMinimalJpeg(const std::filesystem::path &path) {
    static const uint8_t kJpeg1x1[] = {
        0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 0x4A, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00, 0x00, 0x01,
        0x00, 0x01, 0x00, 0x00, 0xFF, 0xDB, 0x00, 0x43, 0x00, 0x08, 0x06, 0x06, 0x07, 0x06, 0x05, 0x08,
        0x07, 0x07, 0x07, 0x09, 0x09, 0x08, 0x0A, 0x0C, 0x14, 0x0D, 0x0C, 0x0B, 0x0B, 0x0C, 0x19, 0x12,
        0x13, 0x0F, 0x14, 0x1D, 0x1A, 0x1F, 0x1E, 0x1D, 0x1A, 0x1C, 0x1C, 0x20, 0x24, 0x2E, 0x27, 0x20,
        0x22, 0x2C, 0x23, 0x1C, 0x1C, 0x28, 0x37, 0x29, 0x2C, 0x30, 0x31, 0x34, 0x34, 0x34, 0x1F, 0x27,
        0x39, 0x3D, 0x38, 0x32, 0x3C, 0x2E, 0x33, 0x34, 0x32, 0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01,
        0x00, 0x01, 0x01, 0x01, 0x11, 0x00, 0xFF, 0xC4, 0x00, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0xFF, 0xC4, 0x00, 0x14,
        0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00, 0xD2, 0xCF, 0x20, 0xFF,
        0xD9
    };
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(reinterpret_cast<const char *>(kJpeg1x1), sizeof(kJpeg1x1));
    return ofs.good();
}

} // namespace

// G1: Canvas 2D vector primitives pixel readback + OnPaint exception safety
LAB_TEST("graphics/canvas_2d_and_onpaint_exception", ctx) {
    // Declare callback-captured state BEFORE Owned<Form> so unwind cannot UAF
    int exCaught = 0;
    bool shouldThrow = true;
    int goodPaints = 0;
    std::vector<int32_t> denseWave;
    denseWave.reserve(5000 * 2);
    for (int i = 0; i < 5000; ++i) {
        int32_t x = 20 + (i * 360) / 5000;
        int32_t y = 210 + static_cast<int32_t>(std::sin(i * 0.05) * 18.0);
        denseWave.push_back(x);
        denseWave.push_back(y);
    }
    lab::ExceptionHandlerGuard exGuard([&](const std::exception &) { ++exCaught; });

    auto form = laz::Form::createStandalone();
    form->name("G1CanvasForm")
        .caption("G1 Canvas")
        .borderStyle("bsNone")
        .setStr("Position", "poDesigned")
        .bounds(40, 40, 400, 300)
        .clientSize(400, 300);
    ctx.attachForm(form->raw());

    auto pb = form->add<laz::PaintBox>().name("Pb2D").align(LAZ_AL_CLIENT);

    pb.onPaint([&]() {
        auto c = pb.canvas();
        if (shouldThrow) {
            c.brush(0xFFFFFF, 0).pen(0xFFFFFF, 1, 0).rectangle(0, 0, 400, 300);
            throw std::runtime_error("intentional G1 OnPaint failure");
        }
        ++goodPaints;
        // White background
        c.brush(0xFFFFFF, 0).pen(0xFFFFFF, 1, 0).rectangle(0, 0, 400, 300);
        // Red filled rectangle (LCL TColor = 0x00BBGGRR -> red = 0x0000DC)
        c.brush(0x0000DC, 0).pen(0x0000DC, 2, 0).rectangle(20, 20, 140, 120);
        // Green filled ellipse
        c.brush(0x20C820, 0).pen(0x20C820, 2, 0).ellipse(180, 20, 300, 120);
        // Thick blue horizontal line via moveTo / lineTo (0xE04010 -> R=16,G=64,B=224)
        c.pen(0xE04010, 8, 0).moveTo(20, 155).lineTo(380, 155);

        // Edge polyline calls: 0 points & 1 point must not crash
        int32_t singlePt[2] = {10, 10};
        LAZ_INVOKE(laz_canvas_polyline, c.raw(), nullptr, 0, 0);
        LAZ_INVOKE(laz_canvas_polyline, c.raw(), singlePt, 1, 0);

        // Closed triangle polygon
        std::vector<int32_t> tri = {330, 30, 385, 115, 315, 115};
        c.brush(0xE09010, 0).pen(0x804000, 2, 0).polygon(tri);

        // 5,000-point open polyline
        c.pen(0x202020, 1, 0).polyline(denseWave);

        // ASCII + CJK textOut
        c.brush(0xFFFFFF, 1 /* bsClear */)
         .font("Sans", 11, 0x000000, true)
         .textOut(20, 250, "Canvas 2D OK / 图形渲染测试");
    });

    form->show();
    pb.repaint();
    lab::LabDriver::yield(6, 6);
    LAB_CHECK(ctx, exCaught >= 1, "OnPaint exception should be caught by exception firewall");

    // Recover cleanly: next paint must draw without leaked DC/QPainter/Cairo context
    shouldThrow = false;
    pb.invalidate();
    pb.repaint();
    lab::LabDriver::yield(8, 8);
    LAB_CHECK(ctx, goodPaints >= 1, "OnPaint should recover cleanly after exception");

    std::string pngPath = ctx.artifactPath("g1_canvas_2d.png");
    bool pixelsVerified = false;
    if (laz::inspect::capturePng(*form, pngPath)) {
        lab::pixel::RgbaImage img;
        std::string err;
        LAB_CHECK(ctx, lab::pixel::decodePngFile(pngPath, img, err), "decode G1 PNG: " + err);
        double sx = 1.0, sy = 1.0;
        if (lab::pixel::computeCaptureScale(img, 400, 300, sx, sy)) {
            auto redSample  = lab::pixel::sampleScaledRegionRgb(img, sx, sy, 50, 50, 60, 40);
            auto grnSample  = lab::pixel::sampleScaledRegionRgb(img, sx, sy, 220, 50, 40, 40);
            auto bgSample   = lab::pixel::sampleScaledRegionRgb(img, sx, sy, 148, 40, 24, 40);
            auto lineSample = lab::pixel::sampleScaledRegionRgb(img, sx, sy, 120, 153, 160, 4);
            LAB_CHECK(ctx, redSample.r > 180.0 && redSample.g < 60.0 && redSample.b < 60.0,
                      "G1 red rectangle RGB mismatch: (" + std::to_string(int(redSample.r)) + "," +
                      std::to_string(int(redSample.g)) + "," + std::to_string(int(redSample.b)) + ")");
            LAB_CHECK(ctx, grnSample.g > 160.0 && grnSample.r < 80.0 && grnSample.b < 80.0,
                      "G1 green ellipse RGB mismatch: (" + std::to_string(int(grnSample.r)) + "," +
                      std::to_string(int(grnSample.g)) + "," + std::to_string(int(grnSample.b)) + ")");
            LAB_CHECK(ctx, bgSample.r > 220.0 && bgSample.g > 220.0 && bgSample.b > 220.0,
                      "G1 white background mismatch");
            LAB_CHECK(ctx, lineSample.b > 170.0 && lineSample.r < 70.0,
                      "G1 blue line RGB mismatch: (" + std::to_string(int(lineSample.r)) + "," +
                      std::to_string(int(lineSample.g)) + "," + std::to_string(int(lineSample.b)) + ")");
            pixelsVerified = true;
        }
    }
    ctx.noteMetric("exCaught=" + std::to_string(exCaught) + " paints=" + std::to_string(goodPaints) +
                   " pixels=" + (pixelsVerified ? "ok" : "headless_skip"));

    form->hide();
    ctx.clearForensics();
}

// G2: blitRgba odd dimensions, non-compact padded stride_bytes, clipping & invalid bounds protection
LAB_TEST("graphics/blit_rgba_stride_clip_and_bounds", ctx) {
    // Declare callback-captured buffers & flags BEFORE Owned<Form>
    constexpr int kW = 101;
    constexpr int kH = 73;
    constexpr int kPad = 37;
    constexpr int kStride = kW * 4 + kPad; // 441 bytes (unaligned & poisoned tail)
    std::vector<uint8_t> buf(static_cast<size_t>(kStride) * static_cast<size_t>(kH), 0xAA);
    for (int y = 0; y < kH; ++y) {
        uint8_t *row = buf.data() + static_cast<size_t>(y) * static_cast<size_t>(kStride);
        for (int x = 0; x < kW; ++x) {
            if (x < kW / 2) {
                row[x * 4 + 0] = 225; row[x * 4 + 1] = 25; row[x * 4 + 2] = 35; row[x * 4 + 3] = 255;
            } else {
                row[x * 4 + 0] = 25; row[x * 4 + 1] = 70; row[x * 4 + 2] = 225; row[x * 4 + 3] = 255;
            }
        }
    }

    bool mainBlitOk = false;
    bool negClipOk = false;
    bool rightClipOk = false;
    bool zeroRejected = false;
    bool nullRejected = false;
    bool hugeRejected = false;

    auto form = laz::Form::createStandalone();
    form->name("G2BlitForm")
        .caption("G2 Blit")
        .borderStyle("bsNone")
        .setStr("Position", "poDesigned")
        .bounds(40, 40, 320, 220)
        .clientSize(320, 220);
    ctx.attachForm(form->raw());

    auto pb = form->add<laz::PaintBox>().name("PbBlit").align(LAZ_AL_CLIENT);

    pb.onPaint([&]() {
        auto c = pb.canvas();
        c.brush(0xFFFFFF, 0).pen(0xFFFFFF, 1, 0).rectangle(0, 0, 320, 220);

        mainBlitOk = c.blitRgba(60, 50, kW, kH, buf.data(), kStride);
        // Negative origin & right/bottom edge clipping must not crash
        negClipOk = c.blitRgba(-25, -15, kW, kH, buf.data(), kStride);
        rightClipOk = c.blitRgba(270, 175, kW, kH, buf.data(), kStride);

        // Edge/invalid arguments must fail gracefully
        zeroRejected = !c.blitRgba(0, 0, 0, 0, buf.data(), 0) &&
                       !c.blitRgba(0, 0, -5, 10, buf.data(), 0);
        nullRejected = !c.blitRgba(0, 0, 16, 16, nullptr, 64);
        hugeRejected = !c.blitRgba(0, 0, 1000000, 1000000, nullptr, 0);
    });

    form->show();
    pb.repaint();
    lab::LabDriver::yield(8, 8);

    LAB_CHECK(ctx, mainBlitOk, "odd-size non-compact stride blitRgba must succeed");
    LAB_CHECK(ctx, negClipOk && rightClipOk, "clipped blitRgba at negative/edge coordinates must succeed");
    LAB_CHECK(ctx, zeroRejected && nullRejected && hugeRejected, "invalid blitRgba inputs must be rejected");

    std::string pngPath = ctx.artifactPath("g2_blit_stride.png");
    bool pixelsVerified = false;
    if (laz::inspect::capturePng(*form, pngPath)) {
        lab::pixel::RgbaImage img;
        std::string err;
        LAB_CHECK(ctx, lab::pixel::decodePngFile(pngPath, img, err), "decode G2 PNG: " + err);
        double sx = 1.0, sy = 1.0;
        if (lab::pixel::computeCaptureScale(img, 320, 220, sx, sy)) {
            auto leftHalf  = lab::pixel::sampleScaledRegionRgb(img, sx, sy, 70, 62, 30, 48);
            auto rightHalf = lab::pixel::sampleScaledRegionRgb(img, sx, sy, 120, 62, 30, 48);
            LAB_CHECK(ctx, leftHalf.r > 200.0 && leftHalf.g < 50.0 && leftHalf.b < 60.0,
                      "G2 padded-stride left half not red: (" + std::to_string(int(leftHalf.r)) + "," +
                      std::to_string(int(leftHalf.g)) + "," + std::to_string(int(leftHalf.b)) + ")");
            LAB_CHECK(ctx, rightHalf.b > 200.0 && rightHalf.r < 50.0 && rightHalf.g < 95.0,
                      "G2 padded-stride right half not blue: (" + std::to_string(int(rightHalf.r)) + "," +
                      std::to_string(int(rightHalf.g)) + "," + std::to_string(int(rightHalf.b)) + ")");
            pixelsVerified = true;
        }
    }
    ctx.noteMetric(std::string("odd=101x73 stride=441 pixels=") + (pixelsVerified ? "ok" : "headless_skip"));

    form->hide();
    ctx.clearForensics();
}

// G3: TImage loading PNG/BMP/JPG under CJK+spaces path + Stretch/Proportional/Center + error paths
LAB_TEST("graphics/image_formats_and_error_paths", ctx) {
    // RAII temp dir declared BEFORE Owned<Form>
    lab::TempDirGuard tmpDir("lazcpp_lab_图像 测试_g3");

    lab::pixel::RgbaImage orange;
    orange.width = 64;
    orange.height = 64;
    orange.rgba.resize(64u * 64u * 4u);
    for (size_t i = 0; i < orange.rgba.size(); i += 4) {
        orange.rgba[i + 0] = 230;
        orange.rgba[i + 1] = 115;
        orange.rgba[i + 2] = 20;
        orange.rgba[i + 3] = 255;
    }
    auto pngFile   = tmpDir.child("样本_orange.png");
    auto bmpFile   = tmpDir.child("样本_teal.bmp");
    auto jpgFile   = tmpDir.child("样本_tiny.jpg");
    auto badFile   = tmpDir.child("损坏_corrupt.png");
    auto emptyFile = tmpDir.child("empty.png");

    {
        std::string tmpAscii = ctx.artifactPath("g3_src_orange.png");
        LAB_CHECK(ctx, lab::pixel::encodePngFile(tmpAscii, orange), "encode test PNG");
        std::error_code ec;
        std::filesystem::copy_file(tmpAscii, pngFile, std::filesystem::copy_options::overwrite_existing, ec);
        LAB_CHECK(ctx, !ec, "copy PNG to CJK path");
    }
    LAB_CHECK(ctx, writeSolidBmp24(bmpFile, 64, 64, 20, 185, 195), "write test BMP");
    LAB_CHECK(ctx, writeMinimalJpeg(jpgFile), "write test JPG");
    {
        std::ofstream bf(badFile, std::ios::binary | std::ios::trunc);
        bf << "NOT_A_VALID_PNG_PAYLOAD_0123456789";
        std::ofstream ef(emptyFile, std::ios::binary | std::ios::trunc);
    }

    auto form = laz::Form::createStandalone();
    form->name("G3ImageForm")
        .caption("G3 Image")
        .borderStyle("bsNone")
        .setStr("Position", "poDesigned")
        .bounds(40, 40, 260, 200)
        .clientSize(260, 200);
    ctx.attachForm(form->raw());

    auto img = form->add<laz::Image>().name("ImgBox").bounds(20, 20, 200, 140);
    img.stretch(true).proportional(true).setBool("Center", true);
    form->show();
    lab::LabDriver::yield(4, 4);

    // Load PNG from CJK+spaces path
    bool pngOk = img.loadFromFile(lab::toUtf8(pngFile));
    LAB_CHECK(ctx, pngOk, "TImage load PNG from CJK+spaces path failed: " + ctx.runtime().lastErrorMessage());
    img.repaint();
    lab::LabDriver::yield(6, 6);

    bool pixelChecked = false;
    std::string capPng = ctx.artifactPath("g3_image_png.png");
    if (laz::inspect::capturePng(*form, capPng)) {
        lab::pixel::RgbaImage dec;
        std::string err;
        LAB_CHECK(ctx, lab::pixel::decodePngFile(capPng, dec, err), "decode G3 PNG cap: " + err);
        double sx = 1.0, sy = 1.0;
        if (lab::pixel::computeCaptureScale(dec, 260, 200, sx, sy)) {
            auto c = lab::pixel::sampleScaledRegionRgb(dec, sx, sy, 90, 60, 60, 60);
            LAB_CHECK(ctx, c.r > 200.0 && c.g > 85.0 && c.g < 145.0 && c.b < 50.0,
                      "G3 PNG rendered RGB mismatch: (" + std::to_string(int(c.r)) + "," +
                      std::to_string(int(c.g)) + "," + std::to_string(int(c.b)) + ")");
            pixelChecked = true;
        }
    }

    // Load BMP from CJK+spaces path
    bool bmpOk = img.loadFromFile(lab::toUtf8(bmpFile));
    LAB_CHECK(ctx, bmpOk, "TImage load BMP from CJK+spaces path failed: " + ctx.runtime().lastErrorMessage());
    img.repaint();
    lab::LabDriver::yield(6, 6);

    std::string capBmp = ctx.artifactPath("g3_image_bmp.png");
    if (pixelChecked && laz::inspect::capturePng(*form, capBmp)) {
        lab::pixel::RgbaImage dec;
        std::string err;
        LAB_CHECK(ctx, lab::pixel::decodePngFile(capBmp, dec, err), "decode G3 BMP cap: " + err);
        double sx = 1.0, sy = 1.0;
        if (lab::pixel::computeCaptureScale(dec, 260, 200, sx, sy)) {
            auto c = lab::pixel::sampleScaledRegionRgb(dec, sx, sy, 90, 60, 60, 60);
            LAB_CHECK(ctx, c.r < 55.0 && c.g > 155.0 && c.b > 165.0,
                      "G3 BMP rendered RGB mismatch: (" + std::to_string(int(c.r)) + "," +
                      std::to_string(int(c.g)) + "," + std::to_string(int(c.b)) + ")");
        }
    }

    // Load JPG from CJK+spaces path & toggle Stretch/Proportional/Center
    bool jpgOk = img.loadFromFile(lab::toUtf8(jpgFile));
    LAB_CHECK(ctx, jpgOk, "TImage load JPG from CJK+spaces path failed: " + ctx.runtime().lastErrorMessage());
    img.stretch(false).proportional(false).setBool("Center", false);
    img.repaint();
    lab::LabDriver::yield(3, 3);

    // Negative paths: corrupt, empty (regression sentinel for LAB-11), missing (CJK)
    LAB_CHECK(ctx, !img.loadFromFile(lab::toUtf8(badFile)), "corrupt PNG must fail cleanly");
    LAB_CHECK(ctx, !img.loadFromFile(lab::toUtf8(emptyFile)), "empty file must fail cleanly (LAB-11)");
    LAB_CHECK(ctx, !img.loadFromFile(lab::toUtf8(tmpDir.child("不存在的文件.png"))),
              "missing CJK file must fail cleanly");

    ctx.noteMetric(std::string("png=ok bmp=ok jpg=ok neg=3/3 pixels=") + (pixelChecked ? "ok" : "skip"));
    form->hide();
    ctx.clearForensics();
}

// G3b: v1.5.0 hardening regression (dynamically generated malformed BMPs, unpaired EndUpdate, B-05 error hook)
LAB_TEST("graphics/v150_hardening_regression", ctx) {
    lab::TempDirGuard tmpDir("lazcpp_lab_v150_bmp");

    auto writeMalBmp = [](const std::filesystem::path &path, uint32_t w, uint32_t h,
                          uint16_t bpp, uint32_t clrUsed, uint32_t comp) {
        std::vector<uint8_t> d;
        auto pushU16 = [&](uint16_t v) {
            d.push_back(static_cast<uint8_t>(v & 0xFFu));
            d.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
        };
        auto pushU32 = [&](uint32_t v) {
            d.push_back(static_cast<uint8_t>(v & 0xFFu));
            d.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
            d.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
            d.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
        };
        d.push_back('B'); d.push_back('M');
        pushU32(70); pushU16(0); pushU16(0); pushU32(54);
        pushU32(40); pushU32(w); pushU32(h); pushU16(1); pushU16(bpp);
        pushU32(comp); pushU32(16); pushU32(2835); pushU32(2835);
        pushU32(clrUsed); pushU32(0);
        d.resize(70, 0);
        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        ofs.write(reinterpret_cast<const char *>(d.data()), static_cast<std::streamsize>(d.size()));
        return ofs.good();
    };

    auto oomPath   = tmpDir.child("oom.bmp");
    auto minhPath  = tmpDir.child("minh.bmp");
    auto clrPath   = tmpDir.child("clr.bmp");
    auto bf24Path  = tmpDir.child("bf24.bmp");
    auto spoofPath = tmpDir.child("spoof.png");

    LAB_CHECK(ctx, writeMalBmp(oomPath,   2u, 1191182338u, 24, 0u,     0u), "write oom.bmp");
    LAB_CHECK(ctx, writeMalBmp(minhPath,  2u, 0x80000000u, 24, 0u,     0u), "write minh.bmp");
    LAB_CHECK(ctx, writeMalBmp(clrPath,   2u, 2u,          1,  99999u, 0u), "write clr.bmp");
    LAB_CHECK(ctx, writeMalBmp(bf24Path,  2u, 2u,          24, 0u,     3u), "write bf24.bmp");
    LAB_CHECK(ctx, writeMalBmp(spoofPath, 2u, 1191182338u, 24, 0u,     0u), "write spoof.png");

    int errHookCalls = 0;
    int32_t errHookCode = LAZ_OK;
    laz::Runtime::setErrorHandler([&](int32_t code, const std::string &) {
        ++errHookCalls;
        errHookCode = code;
    });

    auto form = laz::Form::createStandalone();
    form->name("G3bHardeningForm").bounds(40, 40, 320, 220);
    ctx.attachForm(form->raw());

    // B-05: error handler fires on missing RTTI property
    (void)form->getInt("DefinitelyMissingPropXYZ");
    laz::Runtime::setErrorHandler(nullptr);
    LAB_CHECK(ctx, errHookCalls >= 1 && errHookCode != LAZ_OK,
              "B-05 setErrorHandler must fire on missing RTTI property");

    // LAB-24: malformed BMPs rejected with LAZ_ERR_INVALID (magic-byte check prevents spoofed .png bypass)
    LazHandle img = LAZ_INVOKE(laz_create_control, "TImage", form->raw(), form->raw());
    LAB_CHECK(ctx, img != nullptr, "create TImage for malformed BMP tests");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(oomPath).c_str())   == LAZ_ERR_INVALID, "oom.bmp must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(minhPath).c_str())  == LAZ_ERR_INVALID, "minh.bmp must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(clrPath).c_str())   == LAZ_ERR_INVALID, "clr.bmp must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(bf24Path).c_str())  == LAZ_ERR_INVALID, "bf24.bmp must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(spoofPath).c_str()) == LAZ_ERR_INVALID, "spoof.png must return LAZ_ERR_INVALID");

    // LAB-25: unpaired EndUpdate on TListView and TTreeView must not SIGFPE (RaiseGDBException)
    LazHandle lv = LAZ_INVOKE(laz_create_control, "TListView", form->raw(), form->raw());
    LazHandle tv = LAZ_INVOKE(laz_create_control, "TTreeView", form->raw(), form->raw());
    LAB_CHECK(ctx, lv != nullptr && tv != nullptr, "create TListView/TTreeView");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, lv, "EndUpdate", nullptr, 0, nullptr) == LAZ_OK,
              "unpaired TListView.EndUpdate must return LAZ_OK");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, tv, "EndUpdate", nullptr, 0, nullptr) == LAZ_OK,
              "unpaired TTreeView.EndUpdate must return LAZ_OK");

    // LAB-29 (v1.5.1): ordinal/enum bounds checks prevent SetOrdProp crashes
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Align", 2147483647) == LAZ_ERR_INVALID,
              "LAB-29 Align=INT32_MAX must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Align", -1) == LAZ_ERR_INVALID,
              "LAB-29 Align=-1 must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Anchors", -1) == LAZ_ERR_INVALID,
              "LAB-29 Anchors=-1 must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Color", static_cast<int64_t>(0x8000000Fu)) == LAZ_OK,
              "LAB-29 valid system TColor must return LAZ_OK");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Visible", 256) == LAZ_OK,
              "LAB-29 Boolean 256 must normalize cleanly");
    int64_t visOut = 0;
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_int, form->raw(), "Visible", &visOut) == LAZ_OK && visOut == 1,
              "LAB-29 Boolean 256 must normalize to 1");

    // LAB-28 (v1.5.1): malformed PNM headers rejected before FPC 3.2.2 TFPReaderPNM.ReadInteger
    auto writeRaw = [](const std::filesystem::path &path, const uint8_t *data, size_t len) {
        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        ofs.write(reinterpret_cast<const char *>(data), static_cast<std::streamsize>(len));
        return ofs.good();
    };
    const uint8_t badPnm[] = {
        'P','6',10,'2',' ','3',10,'2','5','5',0xF4,0x00,0xFF,0xFF,0xFF,0x00,0xFF,0xFF,0x00,0xFF,0xFF,0xFF,0xFF
    };
    const char maxvalPnm[] = "P6\n1 1\n99999\n\x00\x00\x00";
    const char badP3[]     = "P3\n1 1\n255\n12345678 0 0\n";
    const char pamP7[]     = "P7\nWIDTH 1\nHEIGHT 1\nENDHDR\n\x00";
    const char okP3[]      = "P3\n2 1\n255\n255 0 0  0 255 0\n";
    auto pBadPnm = tmpDir.child("bad.pnm");
    auto pMaxPnm = tmpDir.child("maxval.pnm");
    auto pBadP3  = tmpDir.child("bad_p3.pnm");
    auto pPam    = tmpDir.child("pam.pnm");
    auto pOkP3   = tmpDir.child("ok_p3.pnm");
    LAB_CHECK(ctx, writeRaw(pBadPnm, badPnm, sizeof(badPnm)), "write bad.pnm");
    LAB_CHECK(ctx, writeRaw(pMaxPnm, reinterpret_cast<const uint8_t *>(maxvalPnm), sizeof(maxvalPnm) - 1), "write maxval.pnm");
    LAB_CHECK(ctx, writeRaw(pBadP3,  reinterpret_cast<const uint8_t *>(badP3),     sizeof(badP3) - 1),     "write bad_p3.pnm");
    LAB_CHECK(ctx, writeRaw(pPam,    reinterpret_cast<const uint8_t *>(pamP7),     sizeof(pamP7) - 1),     "write pam.pnm");
    LAB_CHECK(ctx, writeRaw(pOkP3,   reinterpret_cast<const uint8_t *>(okP3),      sizeof(okP3) - 1),      "write ok_p3.pnm");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pBadPnm).c_str()) == LAZ_ERR_INVALID, "bad.pnm must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pMaxPnm).c_str()) == LAZ_ERR_INVALID, "maxval.pnm must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pBadP3).c_str())  == LAZ_ERR_INVALID, "bad_p3.pnm must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pPam).c_str())    == LAZ_ERR_INVALID, "pam.pnm must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pOkP3).c_str())   == LAZ_OK,          "ok_p3.pnm must return LAZ_OK");

    // LAB-30 (v1.5.2): FPC #42244 (57B GIF89a LZW heap corruption), EOICode bypass, & FPC 3.2.2 SkipBlock hangs
    const uint8_t gifLzw[] = {
        0x47,0x49,0x46,0x38,0x39,0x61,0x01,0x00,0x01,0x00,0x88,0x00,0x00,0x00,0x00,0xFF,
        0xFF,0xFF,0x7F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
        0xFF,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x00,0x00,0x2C,0x00,0x00,0x00,0x00,0x01,0x00,
        0x01,0x00,0x00,0x02,0x02,0xB7,0x01,0x00,0x3B
    };
    const uint8_t gifPlain[] = {
        0x47,0x49,0x46,0x38,0x39,0x61,0x01,0x00,0x01,0x00,0x80,0x00,0x00,0x00,0x00,0x00,
        0x02,0x02,0x44,0xBE,0x21,0x01,0x00,0x3B
    };
    const uint8_t gifApp[] = {
        0x47,0x49,0x46,0x38,0x39,0x61,0x01,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x02,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x21,0xFF,0xFF,0x00,0x00,0x01,0x02,0x44,0x01,
        0x00,0x3B
    };
    const uint8_t gifEoiBypass[] = {
        0x47,0x49,0x46,0x38,0x39,0x61,0x01,0x00,0x01,0x00,0x80,0x00,0x00,
        0xFF,0x00,0x00,0x00,0x00,0x00,
        0x2C,0x00,0x00,0x00,0x00,0x01,0x00,0x01,0x00,0x00,
        0x02,0x02,0xB5,0x01,0x00
    };
    const uint8_t gifSkipEof[] = {
        0x47,0x49,0x46,0x38,0x39,0x61,0x01,0x00,0x01,0x00,0x80,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,
        0x21,0x01,0x0C,0,0,0,0,0,0,0,0,0,0,0,0
    };
    const uint8_t okGif[] = {
        0x47,0x49,0x46,0x38,0x39,0x61,0x01,0x00,0x01,0x00,0x80,0x00,0x00,
        0xFF,0x00,0x00,0x00,0x00,0x00,
        0x21,0xF9,0x04,0x00,0x00,0x00,0x00,0x00,
        0x2C,0x00,0x00,0x00,0x00,0x01,0x00,0x01,0x00,0x00,
        0x02,0x02,0x44,0x01,0x00,0x3B
    };
    auto pGifLzw    = tmpDir.child("lzw.gif");
    auto pGifPlain  = tmpDir.child("skip_plain.gif");
    auto pGifApp    = tmpDir.child("skip_app.gif");
    auto pGifEoi    = tmpDir.child("eoi_bypass.gif");
    auto pGifSkip   = tmpDir.child("skip_eof.gif");
    auto pOkGif     = tmpDir.child("ok.gif");
    LAB_CHECK(ctx, writeRaw(pGifLzw,   gifLzw,       sizeof(gifLzw)),       "write lzw.gif");
    LAB_CHECK(ctx, writeRaw(pGifPlain, gifPlain,     sizeof(gifPlain)),     "write skip_plain.gif");
    LAB_CHECK(ctx, writeRaw(pGifApp,   gifApp,       sizeof(gifApp)),       "write skip_app.gif");
    LAB_CHECK(ctx, writeRaw(pGifEoi,   gifEoiBypass, sizeof(gifEoiBypass)), "write eoi_bypass.gif");
    LAB_CHECK(ctx, writeRaw(pGifSkip,  gifSkipEof,   sizeof(gifSkipEof)),   "write skip_eof.gif");
    LAB_CHECK(ctx, writeRaw(pOkGif,    okGif,        sizeof(okGif)),        "write ok.gif");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pGifLzw).c_str())   == LAZ_ERR_INVALID, "LAB-30 lzw.gif must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pGifPlain).c_str()) == LAZ_ERR_INVALID, "LAB-30 skip_plain.gif must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pGifApp).c_str())   == LAZ_ERR_INVALID, "LAB-30 skip_app.gif must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pGifEoi).c_str())   == LAZ_ERR_INVALID, "LAB-30 eoi_bypass.gif must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pGifSkip).c_str())  == LAZ_ERR_INVALID, "LAB-30 skip_eof.gif must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pOkGif).c_str())    == LAZ_OK,          "LAB-30 ok.gif must return LAZ_OK");

    // LAB-31 (v1.5.2): >100000 control/constraint dimensions return LAZ_ERR_INVALID (no RaiseGDBException SIGFPE)
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "ClientHeight", 2147483647) == LAZ_ERR_INVALID,
              "LAB-31 ClientHeight=INT32_MAX must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Width", 100001) == LAZ_ERR_INVALID,
              "LAB-31 Width=100001 must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Constraints.MinWidth", 200000) == LAZ_ERR_INVALID,
              "LAB-31 Constraints.MinWidth=200000 must return LAZ_ERR_INVALID");
    LAZ_INVOKE0(laz_clear_error);
    LAZ_INVOKE(laz_set_bounds, form->raw(), 10, 10, 200000, 100);
    LAB_CHECK(ctx, LAZ_INVOKE0(laz_last_error_code) == LAZ_ERR_INVALID,
              "LAB-31 laz_set_bounds >100000 must set LAZ_ERR_INVALID");
    LAZ_INVOKE0(laz_clear_error);
    LAZ_INVOKE(laz_set_client_size, form->raw(), 200000, 100);
    LAB_CHECK(ctx, LAZ_INVOKE0(laz_last_error_code) == LAZ_ERR_INVALID,
              "LAB-31 laz_set_client_size >100000 must set LAZ_ERR_INVALID");

    // LAB-31/LAB-32 (v1.5.3): 64 MP area limit (blocks 16384x65535 4 GiB Qt QPixmap OOM),
    // signed coords, TSizeConstraints area, TFont caps, TColor preserved, and TLabel AutoSize SIGFPE.
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Color", static_cast<int64_t>(0x8000000Fu)) == LAZ_OK,
              "LAB-29/v1.5.3 clBtnFace TColor 0x8000000F must return LAZ_OK");
    LAZ_INVOKE0(laz_clear_error);
    LAZ_INVOKE(laz_set_bounds, form->raw(), 0, 0, 16384, 65535);
    LAB_CHECK(ctx, LAZ_INVOKE0(laz_last_error_code) == LAZ_ERR_INVALID,
              "LAB-31/v1.5.3 16384x65535 >64MP must set LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Left", -2147483648LL) == LAZ_ERR_INVALID,
              "LAB-31/v1.5.3 Left=INT32_MIN must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Constraints.MinWidth", 16384) == LAZ_OK,
              "LAB-31/v1.5.3 Constraints.MinWidth=16384 must return LAZ_OK");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Constraints.MinHeight", 65535) == LAZ_ERR_INVALID,
              "LAB-31/v1.5.3 Constraints.MinWidth*MinHeight >64MP must return LAZ_ERR_INVALID");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, form->raw(), "Constraints.MinWidth", 0) == LAZ_OK,
              "LAB-31/v1.5.3 reset Constraints.MinWidth=0 must return LAZ_OK");
    {
        LazHandle lbl = LAZ_INVOKE(laz_create_control, "TLabel", form->raw(), form->raw());
        LAB_CHECK(ctx, lbl != nullptr, "LAB-32 TLabel create failed");
        const std::string longA(4096, 'A');
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl, "Font.Size", 50) == LAZ_OK,
                  "LAB-32 TLabel Font.Size=50 must return LAZ_OK");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_str, lbl, "Caption", longA.c_str()) == LAZ_ERR_INVALID,
                  "LAB-32 TLabel single-line 4096A@50pt must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl, "WordWrap", 1) == LAZ_OK,
                  "LAB-32 TLabel WordWrap=1 must return LAZ_OK");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_str, lbl, "Caption", longA.c_str()) == LAZ_ERR_INVALID,
                  "LAB-32 TLabel WordWrap unbroken 4096A@50pt must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl, "Font.Size", 4294967295LL) == LAZ_ERR_INVALID,
                  "LAB-32 TLabel Font.Size=UINT32_MAX must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl, "Font.Size", 30000) == LAZ_ERR_INVALID,
                  "LAB-32 TLabel Font.Size=30000 must return LAZ_ERR_INVALID");
        LazHandle le = LAZ_INVOKE(laz_create_control, "TLabeledEdit", form->raw(), form->raw());
        if (le) {
            LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, le, "EditLabel.Font.Size", 30000) == LAZ_ERR_INVALID,
                      "LAB-32 TLabeledEdit.EditLabel.Font.Size=30000 must return LAZ_ERR_INVALID");
        }
    }

    // LAB-33 (v1.5.4): BMP BI_RLE4/BI_RLE8 heap buffer overflow & infinite loop guard
    {
        auto writeRleBmp = [](const std::filesystem::path &path, uint32_t w, uint32_t h,
                              uint16_t bpp, uint32_t comp, const std::vector<uint8_t> &payload) {
            const uint32_t hdrSize = 14 + 40;
            const uint32_t palSize = 8;
            const uint32_t total = hdrSize + palSize + static_cast<uint32_t>(payload.size());
            std::vector<uint8_t> d(total, 0);
            auto put16 = [&](size_t off, uint16_t v) { d[off] = static_cast<uint8_t>(v & 0xFF); d[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF); };
            auto put32 = [&](size_t off, uint32_t v) {
                d[off] = static_cast<uint8_t>(v & 0xFF); d[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
                d[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFF); d[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFF);
            };
            d[0] = 'B'; d[1] = 'M';
            put32(2, total); put32(10, hdrSize + palSize);
            put32(14, 40); put32(18, w); put32(22, h);
            put16(26, 1); put16(28, bpp); put32(30, comp);
            put32(34, static_cast<uint32_t>(payload.size()));
            put32(46, 2);
            d[hdrSize + 6] = 255;
            for (size_t i = 0; i < payload.size(); ++i) d[hdrSize + palSize + i] = payload[i];
            std::ofstream f(path, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char *>(d.data()), static_cast<std::streamsize>(d.size()));
            return f.good();
        };
        const auto pR8Oob    = tmpDir.child("rle8_oob.bmp");
        const auto pR8Unterm = tmpDir.child("rle8_unterm.bmp");
        const auto pR4Oob    = tmpDir.child("rle4_oob.bmp");
        const auto pR4OddOob = tmpDir.child("rle4_odd_oob.bmp");
        const auto pR8Short  = tmpDir.child("rle8_short.bmp");
        const auto pR4Short  = tmpDir.child("rle4_short.bmp");
        const auto pR8Early  = tmpDir.child("rle8_early_eob.bmp");
        const auto pR8Delta  = tmpDir.child("rle8_delta.bmp");
        const auto pR8Ok     = tmpDir.child("rle8_ok.bmp");
        const auto pR4Ok     = tmpDir.child("rle4_ok.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR8Oob,    2, 1, 8, 1, {0xFF,0x41,0x00,0x01}), "write rle8_oob.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR8Unterm, 2, 1, 8, 1, {0xFF,0x41}), "write rle8_unterm.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR4Oob,    2, 1, 4, 2, {0xFF,0x41,0x00,0x01}), "write rle4_oob.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR4OddOob, 2, 1, 4, 2, {0x03,0x10,0x00,0x0F,0x11,0x11,0x11,0x11,0x11,0x11,0x11,0x11,0x00,0x01}), "write rle4_odd_oob.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR8Short,  4, 1, 8, 1, {0x00,0x04,0x01,0x02}), "write rle8_short.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR4Short,  8, 1, 4, 2, {0x00,0x06,0x12}), "write rle4_short.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR8Early,  4, 2, 8, 1, {0x04,0x01,0x00,0x01}), "write rle8_early_eob.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR8Delta,  4, 2, 8, 1, {0x00,0x02,0x01,0x01,0x00,0x01}), "write rle8_delta.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR8Ok,     4, 2, 8, 1, {0x04,0x01,0x00,0x00,0x00,0x03,0x01,0x00,0x01,0x00,0x01,0x00,0x00,0x01}), "write rle8_ok.bmp");
        LAB_CHECK(ctx, writeRleBmp(pR4Ok,     4, 2, 4, 2, {0x03,0x10,0x01,0x00,0x00,0x00,0x01,0x10,0x00,0x03,0x01,0x00,0x00,0x01}), "write rle4_ok.bmp");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR8Oob).c_str())    == LAZ_ERR_INVALID, "LAB-33 rle8_oob.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR8Unterm).c_str()) == LAZ_ERR_INVALID, "LAB-33 rle8_unterm.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR4Oob).c_str())    == LAZ_ERR_INVALID, "LAB-33 rle4_oob.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR4OddOob).c_str()) == LAZ_ERR_INVALID, "LAB-33 rle4_odd_oob.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR8Short).c_str())  == LAZ_ERR_INVALID, "LAB-33 rle8_short.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR4Short).c_str())  == LAZ_ERR_INVALID, "LAB-33 rle4_short.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR8Early).c_str())  == LAZ_ERR_INVALID, "LAB-33 rle8_early_eob.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR8Delta).c_str())  == LAZ_ERR_INVALID, "LAB-33 rle8_delta.bmp must return LAZ_ERR_INVALID");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR8Ok).c_str())     == LAZ_OK,          "LAB-33 rle8_ok.bmp must return LAZ_OK");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(pR4Ok).c_str())     == LAZ_OK,          "LAB-33 rle4_ok.bmp must return LAZ_OK");
    }

    ctx.noteMetric("bmpNeg=5/5 pnmNeg=4/4 pnmOk=1/1 gifNeg=5/5 gifOk=1/1 rleNeg=8/8 rleOk=2/2 endUpdate=2/2 ordBounds=ok dimGuard=ok labelGuard=ok errHook=ok");
    form->hide();
    ctx.clearForensics();
}

// G4: HiDPI scaling & Windows dynamic WM_DPICHANGED (96 -> 144 -> 192 -> 96)
LAB_TEST("graphics/hidpi_dynamic_dpi_change", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("G4DpiForm")
        .caption("G4 HiDPI")
        .setStr("Position", "poDesigned")
        .setBool("Scaled", true)
        .bounds(60, 60, 540, 360)
        .clientSize(540, 360);
    ctx.attachForm(form->raw());

    auto tb = form->add<laz::ToolBar>().name("TbDpi").align(LAZ_AL_TOP).setBool("AutoSize", true).showCaptions(true);
    tb.addButton("Action");
    auto sb = form->add<laz::StatusBar>().name("SbDpi");
    sb.addPanel("DPI Ready", 180);

    auto pages = form->add<laz::PageControl>().name("PcDpi").align(LAZ_AL_CLIENT);
    auto tab = pages.addTab("Main");
    tab.add<laz::Label>("Scale Check").name("LblDpi").autoSize(false).bounds(12, 16, 120, 22);
    tab.add<laz::Edit>("Sample Text").name("EdDpi").bounds(140, 12, 200, 26);
    tab.add<laz::Button>("OK").name("BtnDpi").bounds(356, 12, 90, 28);
    auto grid = tab.add<laz::StringGrid>(3, 4).name("GrdDpi").bounds(12, 56, 440, 160);
    grid.cell(0, 0, "ColA").cell(1, 0, "ColB").cell(0, 1, "100").cell(1, 1, "200");

    form->show();
    lab::LabDriver::yield(6, 6);

    int64_t initialPpi = form->getInt("PixelsPerInch");
    int64_t designPpi = form->getInt("DesignTimePPI");
    LAB_CHECK(ctx, initialPpi >= 72 && designPpi >= 72,
              "unexpected DPI values: ppi=" + std::to_string(initialPpi) + " design=" + std::to_string(designPpi));

#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(form->hwnd());
    LAB_CHECK(ctx, hwnd != nullptr, "form HWND must be non-null");

    RECT baseRc{};
    GetWindowRect(hwnd, &baseRc);
    const double baseW = static_cast<double>(baseRc.right - baseRc.left);
    const double baseH = static_cast<double>(baseRc.bottom - baseRc.top);
    const double baseDpi = static_cast<double>(initialPpi > 0 ? initialPpi : 96);

    // Exercise WM_DPICHANGED in both Light and Dark modes: base -> 144 -> 192 -> 144 -> base
    auto resBefore = lab::sampleResources();
    const WORD dpiSteps[4] = {144, 192, 144, static_cast<WORD>(baseDpi)};
    for (int themePass = 0; themePass < 2; ++themePass) {
        form->applyDarkTheme(themePass == 1);
        lab::LabDriver::yield(3, 4);
        for (WORD targetDpi : dpiSteps) {
            RECT rc{};
            GetWindowRect(hwnd, &rc);
            double scale = static_cast<double>(targetDpi) / baseDpi;
            RECT suggested = rc;
            suggested.right = suggested.left + static_cast<LONG>(std::lround(baseW * scale));
            suggested.bottom = suggested.top + static_cast<LONG>(std::lround(baseH * scale));
            SendMessageW(hwnd, 0x02E0 /* WM_DPICHANGED */,
                         MAKEWPARAM(targetDpi, targetDpi),
                         reinterpret_cast<LPARAM>(&suggested));
            lab::LabDriver::yield(3, 4);
        }
        auto repPass = laz::inspect::checkLayout(*form);
        LAB_CHECK(ctx, repPass.ok(), "layout broken after WM_DPICHANGED pass " +
                  std::to_string(themePass) + ":\n" + repPass.toText());
    }
    form->applyDarkTheme(false);
    form->clientSize(540, 360);
    lab::LabDriver::yield(6, 6);

    auto resAfter = lab::sampleResources();
    auto rep = laz::inspect::checkLayout(*form);
    LAB_CHECK(ctx, rep.ok(), "layout broken after WM_DPICHANGED storm:\n" + rep.toText());
    LAB_CHECK(ctx, resAfter.gdi - resBefore.gdi <= 12,
              "excessive GDI growth across WM_DPICHANGED: " + std::to_string(resBefore.gdi) +
              " -> " + std::to_string(resAfter.gdi));
    ctx.noteMetric("ppi=" + std::to_string(initialPpi) + " wm_dpichanged=8x(light+dark) gdiDelta=" +
                   std::to_string(resAfter.gdi - resBefore.gdi));
#else
    auto rep = laz::inspect::checkLayout(*form);
    LAB_CHECK(ctx, rep.ok(), "layout issues at DPI=" + std::to_string(initialPpi) + ":\n" + rep.toText());
    ctx.noteMetric("ppi=" + std::to_string(initialPpi) + " designPpi=" + std::to_string(designPpi) + " issues=0");
#endif

    form->hide();
    ctx.clearForensics();
}
