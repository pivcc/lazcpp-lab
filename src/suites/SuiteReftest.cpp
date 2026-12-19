#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"
#include "core/PixelDiff.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string fmtPct(double r) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(3) << (r * 100.0) << "%";
    return oss.str();
}

} // namespace

LAB_TEST("reftest/pixel_codec_self_test", ctx) {
    // Use 200x200 (>160 KB raw) to verify multi-block (>65535B) zlib stored-block encoding + Adler32
    constexpr int kW = 200, kH = 200;
    lab::pixel::RgbaImage img;
    img.width = kW;
    img.height = kH;
    img.rgba.resize(static_cast<size_t>(kW) * static_cast<size_t>(kH) * 4u);
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            size_t i = (static_cast<size_t>(y) * static_cast<size_t>(kW) + static_cast<size_t>(x)) * 4u;
            img.rgba[i]     = (x < kW / 2) ? 200 : 40;
            img.rgba[i + 1] = (y < kH / 2) ? 180 : 60;
            img.rgba[i + 2] = 90;
            img.rgba[i + 3] = 255;
        }
    }
    std::string p = ctx.artifactPath("codec_selftest.png");
    LAB_CHECK(ctx, lab::pixel::encodePngFile(p, img), "encodePngFile succeeded");

    lab::pixel::RgbaImage dec;
    std::string err;
    bool decOk = lab::pixel::decodePngFile(p, dec, err);
    LAB_CHECK(ctx, decOk, "decodePngFile failed: " + err);
    auto diff = lab::pixel::compareImages(img, dec, "", 0, 0);
    LAB_CHECK(ctx, diff.ok && diff.diffPixels == 0, "PNG encode/decode roundtrip exact match");

    auto q0 = lab::pixel::sampleRegionRgb(dec, 10, 10, 40, 40);
    LAB_CHECK(ctx, std::fabs(q0.r - 200.0) < 0.5 && std::fabs(q0.g - 180.0) < 0.5 && std::fabs(q0.b - 90.0) < 0.5,
              "sampleRegionRgb exact values");
}

LAB_TEST("reftest/theme_20_cycles_and_restore_diff", ctx) {
    const int cycles = std::max(4, ctx.config().cycles);
    auto form = laz::Form::createStandalone();
    form->name("ThemeReftestForm")
        .caption("Theme Reftest")
        .borderStyle("bsNone")
        .setStr("Position", "poDesigned")
        .bounds(40, 40, 760, 480)
        .clientSize(760, 480);
    ctx.attachForm(form->raw());

    auto tb = form->add<laz::ToolBar>().name("Bar").align(LAZ_AL_TOP).height(34).showCaptions(true).flat(true);
    tb.addButton("Connect");
    tb.addButton("Toggle");

    auto sb = form->add<laz::StatusBar>().name("Status");
    sb.addPanel("Status: Ready", 200);
    sb.addPanel("Cycles: " + std::to_string(cycles), 160);

    auto left = form->add<laz::Panel>().name("Left").align(LAZ_AL_LEFT).width(210).bevelOuter("bvNone");
    auto tv = left.add<laz::TreeView>().name("Tree").align(LAZ_AL_CLIENT);
    auto r0 = tv.addRoot("Devices");
    tv.addChild(r0, "Node-01");
    tv.addChild(r0, "Node-02");
    tv.fullExpand();

    form->add<laz::Splitter>(LAZ_AL_LEFT).name("Split").width(5);

    auto pages = form->add<laz::PageControl>().name("Pages").align(LAZ_AL_CLIENT);
    auto t0 = pages.addTab("Controls");
    pages.addTab("Grid");

    auto grp = t0.add<laz::GroupBox>("Settings").name("Grp").bounds(12, 12, 500, 184);
    grp.add<laz::Label>("Host:").autoSize(false).bounds(12, 20, 70, 20);
    grp.add<laz::Edit>("127.0.0.1").name("EdHost").bounds(88, 16, 180, 24);
    grp.add<laz::ComboBox>().name("CbMode").bounds(280, 16, 140, 25).style("csDropDownList").addItem("Fast").addItem("Safe").itemIndex(0);
    grp.add<laz::CheckBox>("Auto Sync").name("ChkSync").bounds(12, 56, 150, 22).checked(true);
    grp.add<laz::SpinEdit>(500).name("SpRate").bounds(180, 54, 90, 24).range(1, 5000);
    auto pb = grp.add<laz::ProgressBar>().name("PbLoad").bounds(12, 94, 460, 20).range(0, 100).position(65);
    grp.add<laz::Button>("Apply").name("BtnApply").bounds(12, 126, 100, 28);

    auto grid = t0.add<laz::StringGrid>(4, 5).name("Grid").bounds(12, 204, 500, 180);
    grid.cell(0, 0, "Ch").cell(1, 0, "Val").cell(2, 0, "Unit").cell(3, 0, "State");
    grid.cell(0, 1, "CH1").cell(1, 1, "12.4").cell(2, 1, "V").cell(3, 1, "OK");

    form->show();
    // Jump past Win32 Vista+ smooth progress bar fill animation AFTER native handle is created
    pb.position(66);
    pb.position(65);
    lab::LabDriver::yield(10, 8);

    std::string pLight = ctx.artifactPath("theme_light.png");
    std::string pDark  = ctx.artifactPath("theme_dark.png");
    std::string pRest  = ctx.artifactPath("theme_restored_light.png");
    std::string pDiff  = ctx.artifactPath("theme_restore_diff.png");

    if (!laz::inspect::capturePng(*form, pLight)) {
#ifdef __APPLE__
        form->hide();
        ctx.clearForensics();
        ctx.xfail("macOS screencapture restricted by headless TCC permission");
#else
        LAB_CHECK(ctx, false, "capture initial Light PNG");
#endif
    }

    auto resBefore = lab::sampleResources();
    for (int i = 0; i < cycles; ++i) {
        form->applyDarkTheme(true);
        lab::LabDriver::yield(2, 2);
        if (i == 0) {
            lab::LabDriver::yield(8, 6);
            LAB_CHECK(ctx, laz::inspect::capturePng(*form, pDark), "capture Dark PNG");
        }
        form->applyDarkTheme(false);
        lab::LabDriver::yield(2, 2);
    }
    lab::LabDriver::yield(10, 8);
    auto resAfter = lab::sampleResources();
    LAB_CHECK(ctx, laz::inspect::capturePng(*form, pRest), "capture restored Light PNG");

    lab::pixel::RgbaImage imgLight, imgDark, imgRest;
    std::string err;
    bool okL = lab::pixel::decodePngFile(pLight, imgLight, err);
    LAB_CHECK(ctx, okL, "decode light: " + err);
    bool okD = lab::pixel::decodePngFile(pDark, imgDark, err);
    LAB_CHECK(ctx, okD, "decode dark: " + err);
    bool okR = lab::pixel::decodePngFile(pRest, imgRest, err);
    LAB_CHECK(ctx, okR, "decode restored: " + err);

    double lumLight = lab::pixel::meanLuminance(imgLight);
    double lumDark  = lab::pixel::meanLuminance(imgDark);
    double lumRest  = lab::pixel::meanLuminance(imgRest);

    auto diff = lab::pixel::compareImages(imgLight, imgRest, pDiff, 10, 4);
    LAB_CHECK(ctx, diff.ok, "compareImages failed: " + diff.error);

    std::ostringstream met;
    met << std::fixed << std::setprecision(1)
        << "cycles=" << cycles
        << " lum(L=" << lumLight << ",D=" << lumDark << ",R=" << lumRest << ")"
        << " restoreDiff=" << fmtPct(diff.diffRatio);
    ctx.noteMetric(met.str());

    // 1. Dark theme must be visibly darker than light theme (catches silent dark-mode failure)
    LAB_CHECK(ctx, lumDark < lumLight - 40.0,
              "Dark theme not visibly darker than Light (lumLight=" + std::to_string(lumLight) +
              ", lumDark=" + std::to_string(lumDark) + ")");

    // 2. Restored Light must visually match initial Light (catches Win32 subclass / GTK3 CSS / Qt palette residue!)
#ifdef _WIN32
    constexpr double kMaxRestoreDiff = 0.03;
#else
    constexpr double kMaxRestoreDiff = 0.01;
#endif
    LAB_CHECK(ctx, diff.diffRatio < kMaxRestoreDiff,
              "Restored Light diverged from initial Light by " + fmtPct(diff.diffRatio) +
              " (limit " + fmtPct(kMaxRestoreDiff) + ", see " + pDiff + ")");

    // 3. No handle leak across repeated theme toggles
    if (resBefore.gdi >= 0 && resAfter.gdi >= 0) {
        LAB_CHECK(ctx, (resAfter.gdi - resBefore.gdi) <= 24,
                  "GDI handle growth across theme cycles: " + std::to_string(resBefore.gdi) +
                  " -> " + std::to_string(resAfter.gdi));
    }
    if (resBefore.fd >= 0 && resAfter.fd >= 0) {
        LAB_CHECK(ctx, (resAfter.fd - resBefore.fd) <= 4,
                  "FD growth across theme cycles: " + std::to_string(resBefore.fd) +
                  " -> " + std::to_string(resAfter.fd));
    }
    form->hide();
    ctx.clearForensics();
}

LAB_TEST("reftest/cpp_vs_lfm_pixel_parity", ctx) {
    // Form A: Pure C++17 matching forms/EquivRef.lfm property-for-property
    std::string pCpp = ctx.artifactPath("equiv_cpp.png");
    std::string pLfm = ctx.artifactPath("equiv_lfm.png");
    std::string pDiff = ctx.artifactPath("equiv_diff.png");

    {
        auto fCpp = laz::Form::createStandalone();
        fCpp->name("EquivRefForm").caption("Equiv Reftest Form")
            .borderStyle("bsNone").setStr("Position", "poDesigned")
            .bounds(60, 60, 460, 260).clientSize(460, 260);
        auto top = fCpp->add<laz::Panel>().name("TopPanel").caption("").align(LAZ_AL_TOP).height(44).bevelOuter("bvNone");
        top.add<laz::Label>("Reftest Equivalence Banner").name("LblBanner").autoSize(false).bounds(14, 12, 240, 20);
        top.add<laz::Button>("Apply").name("BtnGo").bounds(340, 8, 104, 28);

        auto body = fCpp->add<laz::Panel>().name("BodyPanel").caption("").bounds(12, 52, 436, 196).bevelOuter("bvLowered");
        body.add<laz::Label>("Endpoint:").name("LblKey").autoSize(false).bounds(14, 18, 90, 20);
        body.add<laz::Edit>("127.0.0.1:9000").name("EdVal").bounds(112, 14, 290, 24);
        body.add<laz::CheckBox>("Verify Pixel Parity").name("ChkOpt").bounds(14, 56, 220, 22).checked(true);
        body.add<laz::ProgressBar>().name("PbBar").bounds(14, 94, 388, 22).range(0, 100).position(56).position(55);

        fCpp->show();
        lab::LabDriver::yield(10, 8);
        if (!laz::inspect::capturePng(*fCpp, pCpp)) {
#ifdef __APPLE__
            fCpp->hide();
            ctx.xfail("macOS screencapture restricted by headless TCC permission");
#else
            LAB_CHECK(ctx, false, "capture equiv_cpp.png");
#endif
        }
        fCpp->hide();
    }

    {
        auto fLfm = laz::Form::createStandalone();
        LAB_CHECK(ctx, fLfm->loadFromFile(ctx.formFixturePath("EquivRef.lfm")),
                  "load EquivRef.lfm failed: " + ctx.runtime().lastErrorMessage());
        if (auto pb = fLfm->find<laz::ProgressBar>("PbBar"); pb.valid()) {
            pb.position(56).position(55);
        }
        fLfm->show();
        lab::LabDriver::yield(10, 8);
        LAB_CHECK(ctx, laz::inspect::capturePng(*fLfm, pLfm), "capture equiv_lfm.png");
        fLfm->hide();
    }

    lab::pixel::RgbaImage imgCpp, imgLfm;
    std::string err;
    bool okC = lab::pixel::decodePngFile(pCpp, imgCpp, err);
    LAB_CHECK(ctx, okC, "decode equiv_cpp: " + err);
    bool okL = lab::pixel::decodePngFile(pLfm, imgLfm, err);
    LAB_CHECK(ctx, okL, "decode equiv_lfm: " + err);
    auto diff = lab::pixel::compareImages(imgCpp, imgLfm, pDiff, 8, 2);
    LAB_CHECK(ctx, diff.ok, "compareImages equiv failed: " + diff.error);

    ctx.noteMetric("parityDiff=" + fmtPct(diff.diffRatio));
    LAB_CHECK(ctx, diff.diffRatio < 0.02,
              "Pure C++ vs .lfm rendered diff exceeded 2%: " + fmtPct(diff.diffRatio) + " (see " + pDiff + ")");
}

LAB_TEST("reftest/canvas_blit_rgba_readback", ctx) {
    // Borderless form so client coordinates map 1:1 to capturePng coordinates on Win/Linux/macOS!
    auto form = laz::Form::createStandalone();
    form->name("BlitReadbackForm").borderStyle("bsNone")
        .setStr("Position", "poDesigned").bounds(60, 60, 280, 280).clientSize(280, 280);
    ctx.attachForm(form->raw());

    constexpr int kW = 240, kH = 240;
    std::vector<uint8_t> rgba(static_cast<size_t>(kW) * static_cast<size_t>(kH) * 4u, 255);
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            size_t i = (static_cast<size_t>(y) * static_cast<size_t>(kW) + static_cast<size_t>(x)) * 4u;
            bool left = (x < kW / 2);
            bool top  = (y < kH / 2);
            if (left && top) {
                rgba[i] = 220; rgba[i + 1] = 30;  rgba[i + 2] = 30;  // Red
            } else if (!left && top) {
                rgba[i] = 30;  rgba[i + 1] = 200; rgba[i + 2] = 40;  // Green
            } else if (left && !top) {
                rgba[i] = 30;  rgba[i + 1] = 80;  rgba[i + 2] = 230; // Blue
            } else {
                rgba[i] = 235; rgba[i + 1] = 210; rgba[i + 2] = 30;  // Yellow
            }
            rgba[i + 3] = 255;
        }
    }

    auto pb = form->add<laz::PaintBox>().name("BlitBox").bounds(20, 20, kW, kH);
    pb.onPaint([&]() {
        pb.canvas().blitRgba(0, 0, kW, kH, rgba.data(), kW * 4);
    });

    form->show();
    pb.invalidate();
    lab::LabDriver::yield(10, 8);

    std::string pBlit = ctx.artifactPath("reftest_blit.png");
    if (!laz::inspect::capturePng(*form, pBlit)) {
#ifdef __APPLE__
        form->hide();
        ctx.clearForensics();
        ctx.xfail("macOS screencapture restricted by headless TCC permission");
#else
        LAB_CHECK(ctx, false, "capture reftest_blit.png");
#endif
    }

    lab::pixel::RgbaImage img;
    std::string err;
    bool okB = lab::pixel::decodePngFile(pBlit, img, err);
    LAB_CHECK(ctx, okB, "decode reftest_blit: " + err);

    // Account for HiDPI scaling factor if OS scaled capture larger than 280x280
    double sx = static_cast<double>(img.width) / 280.0;
    double sy = static_cast<double>(img.height) / 280.0;
#ifdef __APPLE__
    if (std::fabs(sx - sy) > 0.15) {
        form->hide();
        ctx.clearForensics();
        ctx.xfail("macOS screencapture fell back to full-screen capture (" +
                  std::to_string(img.width) + "x" + std::to_string(img.height) + ")");
    }
#endif
    auto sampleQ = [&](int cx, int cy) {
        return lab::pixel::sampleRegionRgb(
            img,
            static_cast<int>((20 + cx - 20) * sx),
            static_cast<int>((20 + cy - 20) * sy),
            std::max(4, static_cast<int>(40 * sx)),
            std::max(4, static_cast<int>(40 * sy)));
    };

    auto qRed    = sampleQ(60, 60);
    auto qGreen  = sampleQ(180, 60);
    auto qBlue   = sampleQ(60, 180);
    auto qYellow = sampleQ(180, 180);

    auto nearRgb = [](const lab::pixel::RgbMean &m, double r, double g, double b) {
        return std::fabs(m.r - r) < 25.0 && std::fabs(m.g - g) < 25.0 && std::fabs(m.b - b) < 25.0;
    };

    std::ostringstream met;
    met << std::fixed << std::setprecision(0)
        << "R(" << qRed.r << "," << qRed.g << "," << qRed.b << ") "
        << "G(" << qGreen.r << "," << qGreen.g << "," << qGreen.b << ") "
        << "B(" << qBlue.r << "," << qBlue.g << "," << qBlue.b << ") "
        << "Y(" << qYellow.r << "," << qYellow.g << "," << qYellow.b << ")";
    ctx.noteMetric(met.str());

    LAB_CHECK(ctx, nearRgb(qRed, 220, 30, 30),       "Top-left Red quadrant mismatch: " + met.str());
    LAB_CHECK(ctx, nearRgb(qGreen, 30, 200, 40),     "Top-right Green quadrant mismatch: " + met.str());
    LAB_CHECK(ctx, nearRgb(qBlue, 30, 80, 230),      "Bottom-left Blue quadrant mismatch: " + met.str());
    LAB_CHECK(ctx, nearRgb(qYellow, 235, 210, 30),   "Bottom-right Yellow quadrant mismatch: " + met.str());
    form->hide();
    ctx.clearForensics();
}

LAB_TEST("reftest/i18n_4_languages_layout", ctx) {
    struct LangPack {
        const char *code;
        const char *title;
        const char *connect;
        const char *disconnect;
        const char *endpoint;
        const char *autoSync;
        const char *tab0;
        const char *tab1;
    };
    const LangPack packs[] = {
        {"en", "Settings", "Connect", "Disconnect", "Endpoint:", "Auto Reconnect", "Overview", "Diagnostics"},
        {"zh", "\xE7\xB3\xBB\xE7\xBB\x9F\xE8\xAE\xBE\xE7\xBD\xAE", "\xE8\xBF\x9E\xE6\x8E\xA5", "\xE6\x96\xAD\xE5\xBC\x80",
               "\xE7\xAB\xAF\xE7\x82\xB9\xE5\x9C\xB0\xE5\x9D\x80:", "\xE8\x87\xAA\xE5\x8A\xA8\xE9\x87\x8D\xE8\xBF\x9E",
               "\xE6\xA6\x82\xE8\xA7\x88", "\xE8\xAF\x8A\xE6\x96\xAD"},
        {"de", "Verbindungseinstellungen", "Verbinden", "Trennen", "Endpunktadresse:", "Autom. Neuverbindung",
               "Uebersicht", "Systemdiagnose"},
        {"ru", "\xD0\x9D\xD0\xB0\xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xB9\xD0\xBA\xD0\xB8",
               "\xD0\x9F\xD0\xBE\xD0\xB4\xD0\xBA\xD0\xBB\xD1\x8E\xD1\x87\xD0\xB8\xD1\x82\xD1\x8C",
               "\xD0\x9E\xD1\x82\xD0\xBA\xD0\xBB\xD1\x8E\xD1\x87\xD0\xB8\xD1\x82\xD1\x8C",
               "\xD0\x90\xD0\xB4\xD1\x80\xD0\xB5\xD1\x81:",
               "\xD0\x90\xD0\xB2\xD1\x82\xD0\xBE\xD0\xBF\xD0\xBE\xD0\xB2\xD1\x82\xD0\xBE\xD1\x80",
               "\xD0\x9E\xD0\xB1\xD0\xB7\xD0\xBE\xD1\x80",
               "\xD0\x94\xD0\xB8\xD0\xB0\xD0\xB3\xD0\xBD\xD0\xBE\xD1\x81\xD1\x82\xD0\xB8\xD0\xBA\xD0\xB0"}
    };

    auto form = laz::Form::createStandalone();
    form->name("I18nLabForm").setStr("Position", "poDesigned").bounds(40, 40, 680, 320).clientSize(680, 320);
    ctx.attachForm(form->raw());

    auto bar = form->add<laz::Panel>().align(LAZ_AL_TOP).height(42).bevelOuter("bvNone");
    auto bConn = bar.add<laz::Button>("").name("BtnConn").bounds(10, 7, 130, 28);
    auto bDisc = bar.add<laz::Button>("").name("BtnDisc").bounds(152, 7, 130, 28);
    auto chk   = bar.add<laz::CheckBox>("").name("ChkAuto").bounds(296, 10, 220, 22);

    auto pages = form->add<laz::PageControl>().align(LAZ_AL_CLIENT);
    auto t0 = pages.addTab("T0");
    auto t1 = pages.addTab("T1");
    auto lbl = t0.add<laz::Label>("").autoSize(false).bounds(16, 20, 160, 22);
    t0.add<laz::Edit>("192.168.0.1:8080").bounds(186, 16, 280, 26);

    form->show();
    for (const auto &p : packs) {
        form->caption(p.title);
        bConn.caption(p.connect);
        bDisc.caption(p.disconnect);
        chk.caption(p.autoSync);
        lbl.caption(p.endpoint);
        t0.caption(p.tab0);
        t1.caption(p.tab1);
        lab::LabDriver::yield(4, 3);
        auto rep = laz::inspect::checkLayout(*form);
        LAB_CHECK(ctx, rep.ok(), std::string("i18n layout failed for lang=") + p.code + ":\n" + rep.toText());
    }
    form->hide();
    ctx.noteMetric("langs=4(en,zh,de,ru)");
    ctx.clearForensics();
}
