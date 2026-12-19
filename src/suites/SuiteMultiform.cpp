#include "core/LabHarness.hpp"
#include "core/EventSpy.hpp"
#include "core/LabDriver.hpp"
#include "lazcpp/widgets/dialogs.hpp"

#include <string>

LAB_TEST("multiform/modeless_out_of_order", ctx) {
    auto mainF = laz::Form::createStandalone();
    mainF->name("MainMultiForm").setStr("Position", "poDesigned").bounds(40, 40, 360, 220);
    mainF->show();

    auto sub1 = laz::Form::createStandalone();
    auto sub2 = laz::Form::createStandalone();
    auto sub3 = laz::Form::createStandalone();
    sub1->name("Sub1").setStr("Position", "poDesigned").bounds(100, 100, 240, 140);
    sub2->name("Sub2").setStr("Position", "poDesigned").bounds(140, 140, 240, 140);
    sub3->name("Sub3").setStr("Position", "poDesigned").bounds(180, 180, 240, 140);

    int c1 = 0, c2 = 0, c3 = 0;
    sub1->add<laz::Button>("B1").bounds(12, 12, 80, 28).onClick([&]() { ++c1; });
    sub2->add<laz::Button>("B2").bounds(12, 12, 80, 28).onClick([&]() { ++c2; });
    sub3->add<laz::Button>("B3").bounds(12, 12, 80, 28).onClick([&]() { ++c3; });

    sub1->show(); sub2->show(); sub3->show();
    sub2->bringToFront();
    lab::LabDriver::yield(5, 3);

    // Destroy middle form first, then 3rd, then 1st
    sub2.reset();
    lab::LabDriver::yield(3, 2);
    sub3.reset();
    lab::LabDriver::yield(3, 2);
    sub1.reset();
    lab::LabDriver::yield(3, 2);
    mainF->hide();
    LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 0, "all modeless child callbacks freed");
    (void)c1; (void)c2; (void)c3;
}

LAB_TEST("multiform/close_query_block_and_spy_sequence", ctx) {
    lab::EventSpy spy;
    ctx.attachSpy(&spy);

    auto form = laz::Form::createStandalone();
    form->name("CloseSeqForm").setStr("Position", "poDesigned").bounds(60, 60, 340, 200);
    ctx.attachForm(form->raw());

    int queryAttempt = 0;
    form->onShow([&]() { spy.record("OnShow"); });
    form->onCloseQuery([&](LazHandle, bool &canClose) {
        ++queryAttempt;
        if (queryAttempt == 1) {
            spy.record("OnCloseQuery:block");
            canClose = false;
        } else {
            spy.record("OnCloseQuery:allow");
            canClose = true;
        }
    });
    form->onClose([&](LazHandle, int32_t &action) {
        spy.record("OnClose:caHide");
        action = 1; // caHide
    });

    form->show();
    lab::LabDriver::yield(5, 4);

    // First close attempt blocked by OnCloseQuery
    form->close();
    lab::LabDriver::yield(5, 4);
    LAB_CHECK(ctx, form->visible(), "form remained visible after OnCloseQuery blocked close");

    // Second close attempt allowed
    form->close();
    lab::LabDriver::yield(5, 4);
    LAB_CHECK(ctx, !form->visible(), "form hidden after OnCloseQuery allowed close");

    LAB_CHECK(ctx, spy.hasSubsequence({"OnShow", "OnCloseQuery:block", "OnCloseQuery:allow", "OnClose:caHide"}),
              "expected OnShow -> OnCloseQuery:block -> OnCloseQuery:allow -> OnClose:caHide, got:\n" + spy.dump());
    LAB_CHECK(ctx, spy.count("OnClose:caHide") == 1, "OnClose fired exactly once");

    ctx.clearForensics();
}

LAB_TEST("multiform/nested_show_modal_automated", ctx) {
    lab::EventSpy spy;
    ctx.attachSpy(&spy);

    auto outer = laz::Form::createStandalone();
    outer->name("OuterModal").caption("Outer Modal").setStr("Position", "poDesigned").bounds(80, 80, 320, 180);
    auto btnCancelOuter = outer->add<laz::Button>("Cancel").bounds(16, 16, 90, 28).modalResult(2 /* mrCancel */);

    int32_t innerResult = -1;
    auto tOuter = laz::Timer::create(outer->raw(), 35, false);
    tOuter.onTimer([&]() {
        tOuter.enabled(false);
        spy.record("OuterTimer:openInner");

        auto inner = laz::Form::createStandalone();
        inner->name("InnerModal").caption("Inner Modal").setStr("Position", "poDesigned").bounds(120, 120, 260, 140);
        auto btnOkInner = inner->add<laz::Button>("OK").bounds(16, 16, 90, 28).modalResult(1 /* mrOK */);
        auto tInner = laz::Timer::create(inner->raw(), 35, false);
        tInner.onTimer([&]() {
            tInner.enabled(false);
            spy.record("InnerTimer:clickOK");
            btnOkInner.click();
        });
        tInner.enabled(true);
        innerResult = inner->showModal();
        spy.record("InnerModal:done=" + std::to_string(innerResult));
        btnCancelOuter.click();
    });
    tOuter.enabled(true);

    int32_t outerResult = outer->showModal();
    spy.record("OuterModal:done=" + std::to_string(outerResult));

    LAB_CHECK(ctx, innerResult == 1, "inner nested showModal returned mrOK (1), got " + std::to_string(innerResult));
    LAB_CHECK(ctx, outerResult == 2, "outer showModal returned mrCancel (2), got " + std::to_string(outerResult));
    LAB_CHECK(ctx, spy.equals({"OuterTimer:openInner", "InnerTimer:clickOK", "InnerModal:done=1", "OuterModal:done=2"}),
              "unexpected nested modal event sequence:\n" + spy.dump());
    ctx.clearForensics();
}

LAB_TEST("multiform/system_dialog_wrappers", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("DlgHostForm").setStr("Position", "poDesigned").bounds(40, 40, 320, 160);

    // Owner-managed dialogs
    auto openOwned = laz::OpenDialog::create(form->raw())
                         .title("Select Input")
                         .filter("CSV|*.csv|All|*.*")
                         .defaultExt("csv")
                         .fileName("in.csv");
    LAB_CHECK(ctx, openOwned.title() == "Select Input" && openOwned.fileName() == "in.csv",
              "owner-managed OpenDialog roundtrip");

    auto saveOwned = laz::SaveDialog::create(form->raw())
                         .title("Save Output")
                         .filter("JSON|*.json")
                         .defaultExt("json")
                         .fileName("out.json");
    std::string ext = saveOwned.defaultExt();
    LAB_CHECK(ctx, saveOwned.title() == "Save Output" && (ext == "json" || ext == ".json"),
              "owner-managed SaveDialog roundtrip (title='" + saveOwned.title() + "', defaultExt='" + ext + "')");

    // Standalone RAII dialogs
    {
        auto openSolo = laz::OpenDialog::createStandalone();
        openSolo->title("Solo Open").fileName("solo.txt");
        LAB_CHECK(ctx, openSolo->title() == "Solo Open" && openSolo->fileName() == "solo.txt",
                  "standalone Owned<OpenDialog> roundtrip");

        auto saveSolo = laz::SaveDialog::createStandalone();
        saveSolo->title("Solo Save").fileName("solo_out.txt");
        LAB_CHECK(ctx, saveSolo->title() == "Solo Save" && saveSolo->fileName() == "solo_out.txt",
                  "standalone Owned<SaveDialog> roundtrip");
    }

    auto colDlg = laz::widgets::ColorDialog::create(form->raw()).title("Accent Color").color(0x004C9A);
    LAB_CHECK(ctx, colDlg.title() == "Accent Color" && colDlg.color() == 0x004C9A,
              "ColorDialog::color() roundtrip via split header lazcpp/widgets/dialogs.hpp");
}
