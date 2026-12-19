#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"
#include "MalformedSamples.hpp"

#include <fstream>
#include <string>

LAB_TEST("lfm/complex_layout_fixture", ctx) {
    auto form = laz::Form::createStandalone();
    ctx.attachForm(form->raw());

    std::string lfmPath = ctx.formFixturePath("ComplexLayout.lfm");
    LAB_CHECK(ctx, form->loadFromFile(lfmPath),
              "loadFromFile(ComplexLayout.lfm) failed: " + ctx.runtime().lastErrorMessage());

    LAB_CHECK(ctx, form->caption().find("lazcpp-lab") != std::string::npos, "UTF-8 root Caption loaded");
    auto edHost = form->find<laz::Edit>("EdHost");
    auto spPort = form->find<laz::SpinEdit>("SpPort");
    auto chkTls = form->find<laz::CheckBox>("ChkTls");
    auto cbMode = form->find<laz::ComboBox>("CbMode");
    auto notes  = form->find<laz::Memo>("NotesMemo");
    auto pages  = form->find<laz::PageControl>("CenterPages");

    LAB_CHECK(ctx, edHost.valid() && edHost.text() == "192.168.1.10", "EdHost text");
    LAB_CHECK(ctx, spPort.valid() && spPort.value() == 502, "SpPort value == 502");
    LAB_CHECK(ctx, chkTls.valid() && chkTls.checked(), "ChkTls checked == true");
    LAB_CHECK(ctx, cbMode.valid() && cbMode.items().count() == 3 && cbMode.itemIndex() == 1, "CbMode items & index");
    LAB_CHECK(ctx, notes.valid() && notes.lines().count() == 3, "NotesMemo 3 UTF-8 lines");
    LAB_CHECK(ctx, pages.valid() && pages.pageCount() == 2, "CenterPages has 2 tabs");

    form->show();
    for (int t = 0; t < pages.pageCount(); ++t) {
        pages.tabIndex(t);
        lab::LabDriver::yield(5, 4);
        auto rep = laz::inspect::checkLayout(*form);
        LAB_CHECK(ctx, rep.ok(), "ComplexLayout.lfm tab " + std::to_string(t) + " layout failed:\n" + rep.toText());
        if (t == 0 && !ctx.config().artifactsDir.empty()) {
            laz::inspect::capturePng(*form, ctx.artifactPath("lfm_complex.png"));
        }
    }
    form->hide();
    ctx.noteMetric("tabs=2 issues=0");
    ctx.clearForensics();
}

LAB_TEST("lfm/malformed_fuzz_and_recovery", ctx) {
    auto samples = lab::getMalformedLfmSamples();
    int rejected = 0;
    for (const auto &s : samples) {
        auto f = laz::Form::createStandalone();
        ctx.runtime().clearError();
        bool ok = f->loadFromMemory(s.data.data(), static_cast<int32_t>(s.data.size()));
        LAB_CHECK(ctx, !ok, std::string("malformed sample unexpectedly succeeded: ") + s.name);
        LAB_CHECK(ctx, ctx.runtime().lastErrorCode() != LAZ_OK || !ctx.runtime().lastErrorMessage().empty(),
                  std::string("malformed sample did not report error: ") + s.name);
        ++rejected;
    }

    // Verify clean recovery after malformed barrage
    ctx.runtime().clearError();
    auto good = laz::Form::createStandalone();
    LAB_CHECK(ctx, good->loadFromFile(ctx.formFixturePath("EquivRef.lfm")),
              "recovery load of EquivRef.lfm failed after malformed fuzz");
    ctx.noteMetric("rejected=" + std::to_string(rejected) + "/" + std::to_string(samples.size()));
}
