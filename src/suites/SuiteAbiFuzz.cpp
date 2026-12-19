#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <atomic>
#include <climits>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

LAB_TEST("abi/null_and_wrong_class_handles", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("AbiFuzzForm").setStr("Position", "poDesigned").bounds(40, 40, 320, 180);
    auto btn = form->add<laz::Button>("WrongType").bounds(10, 10, 100, 28);
    LazHandle bad = btn.raw(); // TButton passed where other classes are expected

    // 1. Null handles across major C ABI families (must never crash)
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_exists, nullptr, "Caption") == 0, "prop_exists(null)");
    int64_t iv = 0;
    double dv = 0.0;
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_int, nullptr, "Width", &iv) != LAZ_OK, "prop_get_int(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, nullptr, "Width", 10) != LAZ_OK, "prop_set_int(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_float, nullptr, "Value", &dv) != LAZ_OK, "prop_get_float(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_float, nullptr, "Value", 1.0) != LAZ_OK, "prop_set_float(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_str, nullptr, "Caption", "x") != LAZ_OK, "prop_set_str(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_obj, nullptr, "Font") == nullptr, "prop_get_obj(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_obj, nullptr, "Font", nullptr) != LAZ_OK, "prop_set_obj(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_file, nullptr, "nope.lfm") != LAZ_OK, "load_lfm_file(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_memory, nullptr, nullptr, 0) != LAZ_OK, "load_lfm_memory(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_dialog_execute, nullptr) == 0, "dialog_execute(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_form_show_modal, nullptr) == 0, "form_show_modal(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_count, nullptr) == 0, "strings_count(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_tree_count, nullptr) == 0, "tree_count(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_lv_count, nullptr) == 0, "lv_count(null)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_pc_page_count, nullptr) == 0, "pc_page_count(null)");
    LAZ_INVOKE(laz_free, nullptr);

    // 2. Wrong-class handle passed into specialized widget C APIs
    LAB_CHECK(ctx, LAZ_INVOKE(laz_form_show_modal, bad) == 0, "form_show_modal(TButton)");
    LAZ_INVOKE(laz_form_close, bad);
    LAB_CHECK(ctx, LAZ_INVOKE(laz_dialog_execute, bad) == 0, "dialog_execute(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_count, bad) == 0, "strings_count(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_add, bad, "x") < 0, "strings_add(TButton)");
    LAZ_INVOKE(laz_grid_set_cell, bad, 0, 0, "x");
    LAB_CHECK(ctx, laz::detail::copyStr(LAZ_INVOKE(laz_grid_get_cell, bad, 0, 0)).empty(), "grid_get_cell(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_tree_add_root, bad, "r") == nullptr, "tree_add_root(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_tree_count, bad) == 0, "tree_count(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_lv_add_column, bad, "c", 80) == nullptr, "lv_add_column(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_lv_add_item, bad, "i") == nullptr, "lv_add_item(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_pc_add_tab, bad, "t") == nullptr, "pc_add_tab(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_statusbar_add_panel, bad, "p", 80) == nullptr, "statusbar_add_panel(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_menu_add_item, bad, "m") == nullptr, "menu_add_item(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_dtp_get_unix, bad) == 0, "dtp_get_unix(TButton)");
    LAZ_INVOKE(laz_dtp_set_unix, bad, 1700000000LL);
    LAB_CHECK(ctx, LAZ_INVOKE(laz_canvas_blit_rgba, bad, 0, 0, 4, 4, nullptr, 16) != LAZ_OK, "canvas_blit_rgba(TButton)");

    // 3. Wrong-class event bindings must reject with LAZ_ERR_INVALID and invoke Dtor safely
    int dtorHits = 0;
    struct DtorCounter {
        static void LAZ_CALL run(void *ud) { ++(*static_cast<int *>(ud)); }
    };
    LazDtorCb countDtor = &DtorCounter::run;
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_close, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_close(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_close_query, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_close_query(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_select_cell, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_select_cell(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_draw_cell, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_draw_cell(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_tree_change, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_tree_change(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_list_select, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_list_select(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_list_data, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_list_data(TButton)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_on_drop_files, bad, nullptr, &dtorHits, countDtor) == LAZ_ERR_INVALID, "on_drop_files(TButton)");
    LAB_CHECK(ctx, dtorHits == 8, "all 8 rejected event bindings called Dtor exactly once (" + std::to_string(dtorHits) + ")");

    ctx.runtime().clearError();
}

LAB_TEST("abi/out_of_range_null_out_and_readonly", ctx) {
    auto form = laz::Form::createStandalone();
    auto btn = form->add<laz::Button>("Guard").bounds(10, 10, 120, 28);

    // NULL out-pointers
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_int, btn.raw(), "Width", nullptr) == LAZ_ERR_INVALID, "prop_get_int(null out)");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_float, btn.raw(), "Width", nullptr) == LAZ_ERR_INVALID, "prop_get_float(null out)");
    LAZ_INVOKE(laz_get_bounds, btn.raw(), nullptr, nullptr, nullptr, nullptr);
    LAZ_INVOKE(laz_get_client_size, btn.raw(), nullptr, nullptr);

    // Unknown property & unknown method
    int64_t tmp = 0;
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_int, btn.raw(), "DefinitelyNoSuchProp", &tmp) == LAZ_ERR_NOT_FOUND, "unknown prop");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, btn.raw(), "DefinitelyNoSuchMethod", nullptr, 0, nullptr) == LAZ_ERR_NOT_FOUND,
              "unknown method");

    // Incompatible class assigned to object property
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_obj, btn.raw(), "Font", form->raw()) == LAZ_ERR_TYPE,
              "prop_set_obj rejects TForm -> TFont");

    // Out-of-range string list & grid indices
    laz::StringList sl;
    sl.add("only");
    sl.insert(-5, "bad");
    sl.insert(INT_MAX, "bad");
    LAB_CHECK(ctx, sl.count() == 1, "StringList::insert ignores out-of-range");
    LAB_CHECK(ctx, laz::detail::copyStr(LAZ_INVOKE(laz_strings_get, sl.raw(), -1)).empty(), "strings_get(-1)");
    LAB_CHECK(ctx, laz::detail::copyStr(LAZ_INVOKE(laz_strings_get, sl.raw(), 999999)).empty(), "strings_get(999999)");

    auto grid = form->add<laz::StringGrid>(2, 2).bounds(10, 50, 100, 80);
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), -1, -1, "bad");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 999, 999, "bad");
    LAB_CHECK(ctx, laz::detail::copyStr(LAZ_INVOKE(laz_grid_get_cell, grid.raw(), 999, 999)).empty(), "grid_get_cell(oob)");

    ctx.runtime().clearError();
}

LAB_TEST("abi/multithread_async_alivetoken_and_exception_storm", ctx) {
    auto liveForm = laz::Form::createStandalone();
    auto doomedForm = laz::Form::createStandalone();
    auto liveTok = liveForm->aliveToken();
    auto doomedTok = doomedForm->aliveToken();

    std::atomic<int> liveAsync{0};
    std::atomic<int> doomedBefore{0};
    std::atomic<int> doomedAfter{0};
    std::atomic<int> wrongThread{0};
    std::atomic<int> exCaught{0};
    std::atomic<bool> destroyed{false};
    std::atomic<int> workersDone{0};

    laz::Runtime::setExceptionHandler([&](const std::exception &) {
        exCaught.fetch_add(1, std::memory_order_relaxed);
    });

    // Launch 4 concurrent C++ worker threads blasting postToUI(AliveToken) + mid-flight form destroy
    std::vector<std::thread> workers;
    for (int t = 0; t < 4; ++t) {
        workers.emplace_back([&, t]() {
            for (int i = 0; i < 150; ++i) {
                laz::Runtime::postToUI(liveTok, [&]() {
                    if (!laz::Runtime::isUIThread()) wrongThread.fetch_add(1);
                    liveAsync.fetch_add(1);
                    if ((liveAsync.load() % 50) == 0) throw std::runtime_error("async_std_err");
                });
                laz::Runtime::postToUI(doomedTok, [&]() {
                    if (!laz::Runtime::isUIThread()) wrongThread.fetch_add(1);
                    if (destroyed.load(std::memory_order_acquire)) doomedAfter.fetch_add(1);
                    else doomedBefore.fetch_add(1);
                });
                if (t == 0 && i == 60) {
                    laz::Runtime::postToUI(liveTok, [&]() {
                        doomedForm.reset();
                        destroyed.store(true, std::memory_order_release);
                    });
                }
            }
            workersDone.fetch_add(1, std::memory_order_release);
        });
    }

    const int totalWorkers = static_cast<int>(workers.size());
    bool allDone = lab::LabDriver::waitUntil([&]() {
        return workersDone.load(std::memory_order_acquire) == totalWorkers &&
               destroyed.load(std::memory_order_acquire) &&
               liveAsync.load() == 600;
    }, 8000, 2);
    for (auto &th : workers) th.join();
    lab::LabDriver::yield(5, 2);

    // Verify UI-thread runOnUI return value & exception propagation
    int syncVal = laz::Runtime::runOnUI([]() { return 42; });
    bool caughtSyncEx = false;
    try {
        laz::Runtime::runOnUI([]() -> int { throw std::runtime_error("sync_err"); });
    } catch (const std::runtime_error &e) {
        caughtSyncEx = (std::string(e.what()) == "sync_err");
    }

    // Verify non-std exception (throw 42) inside Button::onClick is isolated
    auto btn = liveForm->add<laz::Button>("Throw42").bounds(10, 10, 80, 28);
    btn.onClick([]() { throw 42; });
    int beforeUnknown = exCaught.load();
    btn.click();

    ctx.noteMetric("liveAsync=" + std::to_string(liveAsync.load()) +
                   " doomedAfter=" + std::to_string(doomedAfter.load()) +
                   " exCaught=" + std::to_string(exCaught.load()));

    LAB_CHECK(ctx, allDone, "concurrent postToUI(AliveToken) timed out");
    LAB_CHECK(ctx, syncVal == 42 && caughtSyncEx, "UI-thread runOnUI value + exception propagation");
    LAB_CHECK(ctx, wrongThread.load() == 0, "wrongThread != 0");
    LAB_CHECK(ctx, doomedAfter.load() == 0, "AliveToken executed callback AFTER form destruction!");
    LAB_CHECK(ctx, exCaught.load() > beforeUnknown, "non-std exception (throw 42) was isolated by exception handler");
}

LAB_TEST("abi/worker_thread_run_on_ui", ctx) {
    // Verify synchronous laz::Runtime::runOnUI from foreign C++ std::threads
    // (fixed in lazcpp v1.2.0 via QueueAsyncCall + TEventObject + CheckSynchronize(0)).
    auto form = laz::Form::createStandalone();
    form->name("WorkerSyncForm").caption("Initial").setStr("Position", "poDesigned").bounds(40, 40, 260, 120);
    auto lbl = form->add<laz::Label>("0").bounds(10, 10, 200, 24);

    std::atomic<int> sum{0};
    std::atomic<int> exCaught{0};
    std::atomic<int> wrongThread{0};
    std::atomic<int> workersDone{0};

    std::vector<std::thread> workers;
    constexpr int kWorkers = 2;
    constexpr int kIters = 10;
    for (int w = 0; w < kWorkers; ++w) {
        workers.emplace_back([&, w]() {
            for (int i = 1; i <= kIters; ++i) {
                int v = laz::Runtime::runOnUI([&, w, i]() -> int {
                    if (!laz::Runtime::isUIThread()) wrongThread.fetch_add(1);
                    lbl.caption("w" + std::to_string(w) + ":" + std::to_string(i));
                    return (w + 1) * 100 + i;
                });
                sum.fetch_add(v);
            }
            try {
                laz::Runtime::runOnUI([]() -> int {
                    throw std::runtime_error("worker_run_on_ui_err");
                });
            } catch (const std::runtime_error &e) {
                if (std::string(e.what()) == "worker_run_on_ui_err") {
                    exCaught.fetch_add(1);
                }
            }
            workersDone.fetch_add(1, std::memory_order_release);
        });
    }

    bool finished = lab::LabDriver::waitUntil([&]() {
        return workersDone.load(std::memory_order_acquire) == kWorkers;
    }, 8000, 1);
    for (auto &th : workers) th.join();

    // w=0: 10*100 + 55 = 1055; w=1: 10*200 + 55 = 2055 => 3110
    ctx.noteMetric("sum=" + std::to_string(sum.load()) +
                   " exCaught=" + std::to_string(exCaught.load()) +
                   " wrongThread=" + std::to_string(wrongThread.load()));

    LAB_CHECK(ctx, finished, "worker-thread runOnUI deadlocked / timed out");
    LAB_CHECK(ctx, sum.load() == 3110, "worker-thread runOnUI return value mismatch: " + std::to_string(sum.load()));
    LAB_CHECK(ctx, exCaught.load() == kWorkers, "worker-thread runOnUI exception propagation failed");
    LAB_CHECK(ctx, wrongThread.load() == 0, "runOnUI callback executed off UI thread");
}
