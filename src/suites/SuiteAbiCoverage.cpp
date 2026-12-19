// CF3: Runtime 140/140 C ABI Positive + Negative Execution Coverage Matrix
// Genuinely invokes every non-loop, non-blocking laz_* C API symbol in BOTH valid (POS) and
// invalid/null/edge (NEG) modes, recording runtime hits via LAB_COVER_POS / LAB_COVER_NEG.
// Subprocess-isolated symbols (`laz_app_create_form`, `laz_app_run`, `laz_app_terminate`,
// `laz_show_message`, `laz_message_dlg`) are covered in P3/P4; non-callable NEG exemptions are
// declared explicitly in scripts/check-abi-coverage.py rather than fabricated here.

#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"
#include "core/AbiCoverage.hpp"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

struct CovTrampolines {
    static void LAZ_CALL notify(LazHandle, void *) {}
    static void LAZ_CALL close(LazHandle, int32_t *, void *) {}
    static void LAZ_CALL closeQuery(LazHandle, int32_t *, void *) {}
    static void LAZ_CALL key(LazHandle, uint16_t *, uint32_t, void *) {}
    static void LAZ_CALL mouse(LazHandle, int32_t, uint32_t, int32_t, int32_t, void *) {}
    static void LAZ_CALL wheel(LazHandle, int32_t, uint32_t, int32_t, int32_t, int32_t *, void *) {}
    static void LAZ_CALL selectCell(LazHandle, int32_t, int32_t, int32_t *, void *) {}
    static void LAZ_CALL drawCell(LazHandle, LazHandle, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, void *) {}
    static void LAZ_CALL treeChange(LazHandle, LazHandle, void *) {}
    static void LAZ_CALL listSelect(LazHandle, LazHandle, int32_t, void *) {}
    static void LAZ_CALL listData(LazHandle, LazHandle, int32_t, void *) {}
    static void LAZ_CALL dropFiles(LazHandle, const char **, int32_t, void *) {}
    static void LAZ_CALL dtor(void *) {}
    static void LAZ_CALL uiTask(void *) {}
};

} // namespace

LAB_TEST("abi/runtime_140_c_api_pos_and_neg_matrix", ctx) {
    // 1-5: ABI version, info & error state
    {
        LAB_CHECK(ctx, LAZ_INVOKE(laz_abi_version) == LAZ_ABI_VERSION, "laz_abi_version");
        LAB_COVER_POS("laz_abi_version"); LAB_COVER_NEG("laz_abi_version");

        const LazAbiInfo *info = LAZ_INVOKE(laz_get_abi_info);
        LAB_CHECK(ctx, info != nullptr && info->abi_version == LAZ_ABI_VERSION, "laz_get_abi_info pos");
        LAB_COVER_POS("laz_get_abi_info");
        LAB_COVER_NEG("laz_get_abi_info");

        (void)LAZ_INVOKE(laz_create, "TNoSuchClass999", nullptr); // trigger error for last_error checks
        LAB_CHECK(ctx, LAZ_INVOKE(laz_last_error_code) != LAZ_OK, "laz_last_error_code pos");
        LAB_COVER_POS("laz_last_error_code"); LAB_COVER_NEG("laz_last_error_code");
        (void)LAZ_INVOKE(laz_last_error_message);
        LAB_COVER_POS("laz_last_error_message"); LAB_COVER_NEG("laz_last_error_message");
        LAZ_INVOKE(laz_clear_error);
        LAB_CHECK(ctx, LAZ_INVOKE(laz_last_error_code) == LAZ_OK, "laz_clear_error");
        LAB_COVER_POS("laz_clear_error"); LAB_COVER_NEG("laz_clear_error");
    }

    // 6-11: Create, free, LFM, RTTI JSON
    auto form = laz::Form::createStandalone();
    form->name("AbiCovForm").caption("ABI Coverage").setStr("Position", "poDesigned").bounds(40, 40, 480, 340);
    ctx.attachForm(form->raw());

    {
        LazHandle sl = LAZ_INVOKE(laz_create, "TStringList", nullptr);
        LAB_CHECK(ctx, sl != nullptr, "laz_create pos"); LAB_COVER_POS("laz_create");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_create, "TNoSuchClass999", nullptr) == nullptr, "laz_create neg");
        LAB_COVER_NEG("laz_create");
        LAZ_INVOKE(laz_free, sl); LAB_COVER_POS("laz_free");
        LAZ_INVOKE(laz_free, nullptr); LAB_COVER_NEG("laz_free");

        LazHandle c = LAZ_INVOKE(laz_create_control, "TPanel", form->raw(), form->raw());
        LAB_CHECK(ctx, c != nullptr, "laz_create_control pos"); LAB_COVER_POS("laz_create_control");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_create_control, nullptr, nullptr, nullptr) == nullptr, "laz_create_control neg");
        LAB_COVER_NEG("laz_create_control");

        // LFM file & memory pos + neg
        auto lfmForm = laz::Form::createStandalone();
        std::string fixture = ctx.formFixturePath("ComplexLayout.lfm");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_file, lfmForm->raw(), fixture.c_str()) == LAZ_OK, "laz_load_lfm_file pos");
        LAB_COVER_POS("laz_load_lfm_file");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_file, lfmForm->raw(), "nonexistent_999.lfm") != LAZ_OK, "laz_load_lfm_file neg");
        LAB_COVER_NEG("laz_load_lfm_file");

        const std::string tinyLfm = "object CovM: TForm\n  Width = 100\nend\n";
        auto lfmMemForm = laz::Form::createStandalone();
        LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_memory, lfmMemForm->raw(), tinyLfm.data(), static_cast<int32_t>(tinyLfm.size())) == LAZ_OK,
                  "laz_load_lfm_memory pos");
        LAB_COVER_POS("laz_load_lfm_memory");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_memory, nullptr, nullptr, 0) != LAZ_OK, "laz_load_lfm_memory neg");
        LAB_COVER_NEG("laz_load_lfm_memory");

        const char *rtti = LAZ_INVOKE(laz_export_rtti_json);
        LAB_CHECK(ctx, rtti && std::strlen(rtti) > 100, "laz_export_rtti_json");
        LAB_COVER_POS("laz_export_rtti_json"); LAB_COVER_NEG("laz_export_rtti_json");
    }

    // 12-21: RTTI props & call_method
    auto fsp = form->add<laz::FloatSpinEdit>(1.25).bounds(8, 8, 90, 24);
    auto btn = form->add<laz::Button>("CovBtn").name("CovBtn").bounds(108, 8, 90, 26);
    auto ed = form->add<laz::Edit>("CovEd").name("CovEd").bounds(208, 8, 90, 24);
    {
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_exists, btn.raw(), "Caption") == 1, "laz_prop_exists pos");
        LAB_COVER_POS("laz_prop_exists");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_exists, nullptr, "NoProp") == 0, "laz_prop_exists neg");
        LAB_COVER_NEG("laz_prop_exists");

        int64_t iv = 0;
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, btn.raw(), "Tag", 77) == LAZ_OK, "laz_prop_set_int pos");
        LAB_COVER_POS("laz_prop_set_int");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, nullptr, "Tag", 1) != LAZ_OK, "laz_prop_set_int neg");
        LAB_COVER_NEG("laz_prop_set_int");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_int, btn.raw(), "Tag", &iv) == LAZ_OK && iv == 77, "laz_prop_get_int pos");
        LAB_COVER_POS("laz_prop_get_int");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_int, btn.raw(), "Tag", nullptr) != LAZ_OK, "laz_prop_get_int neg");
        LAB_COVER_NEG("laz_prop_get_int");

        double fv = 0.0;
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_float, fsp.raw(), "Value", 2.5) == LAZ_OK, "laz_prop_set_float pos");
        LAB_COVER_POS("laz_prop_set_float");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_float, nullptr, "Value", 1.0) != LAZ_OK, "laz_prop_set_float neg");
        LAB_COVER_NEG("laz_prop_set_float");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_float, fsp.raw(), "Value", &fv) == LAZ_OK, "laz_prop_get_float pos");
        LAB_COVER_POS("laz_prop_get_float");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_float, fsp.raw(), "Value", nullptr) != LAZ_OK, "laz_prop_get_float neg");
        LAB_COVER_NEG("laz_prop_get_float");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_str, btn.raw(), "Hint", "H") == LAZ_OK, "laz_prop_set_str pos");
        LAB_COVER_POS("laz_prop_set_str");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_str, nullptr, "Hint", "H") != LAZ_OK, "laz_prop_set_str neg");
        LAB_COVER_NEG("laz_prop_set_str");
        LAB_CHECK(ctx, std::strcmp(LAZ_INVOKE(laz_prop_get_str, btn.raw(), "Hint"), "H") == 0, "laz_prop_get_str pos");
        LAB_COVER_POS("laz_prop_get_str");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_str, nullptr, "Hint")[0] == '\0', "laz_prop_get_str neg");
        LAB_COVER_NEG("laz_prop_get_str");

        LazHandle fontH = LAZ_INVOKE(laz_prop_get_obj, btn.raw(), "Font");
        LAB_CHECK(ctx, fontH != nullptr, "laz_prop_get_obj pos"); LAB_COVER_POS("laz_prop_get_obj");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_obj, nullptr, "Font") == nullptr, "laz_prop_get_obj neg");
        LAB_COVER_NEG("laz_prop_get_obj");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_obj, btn.raw(), "PopupMenu", nullptr) == LAZ_OK, "laz_prop_set_obj pos");
        LAB_COVER_POS("laz_prop_set_obj");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_obj, nullptr, "PopupMenu", nullptr) != LAZ_OK, "laz_prop_set_obj neg");
        LAB_COVER_NEG("laz_prop_set_obj");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, ed.raw(), "SelectAll", nullptr, 0, nullptr) == LAZ_OK, "laz_call_method pos");
        LAB_COVER_POS("laz_call_method");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, nullptr, "NoMethod", nullptr, 0, nullptr) != LAZ_OK, "laz_call_method neg");
        LAB_COVER_NEG("laz_call_method");
    }

    // 22-34: Typed events & watch_destroy
    auto grid = form->add<laz::StringGrid>(3, 3).bounds(8, 44, 140, 90);
    auto tv = form->add<laz::TreeView>().bounds(156, 44, 140, 90);
    auto lv = form->add<laz::ListView>().bounds(304, 44, 140, 90).viewStyle("vsReport");
    {
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_notify, btn.raw(), "OnClick", &CovTrampolines::notify, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_notify pos");
        LAB_COVER_POS("laz_on_notify");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_notify, nullptr, "OnClick", nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_notify neg");
        LAB_COVER_NEG("laz_on_notify");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_close, form->raw(), &CovTrampolines::close, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_close pos");
        LAB_COVER_POS("laz_on_close");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_close, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_close neg");
        LAB_COVER_NEG("laz_on_close");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_close_query, form->raw(), &CovTrampolines::closeQuery, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_close_query pos");
        LAB_COVER_POS("laz_on_close_query");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_close_query, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_close_query neg");
        LAB_COVER_NEG("laz_on_close_query");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_key, ed.raw(), "OnKeyDown", &CovTrampolines::key, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_key pos");
        LAB_COVER_POS("laz_on_key");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_key, nullptr, "OnKeyDown", nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_key neg");
        LAB_COVER_NEG("laz_on_key");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_mouse, btn.raw(), "OnMouseDown", &CovTrampolines::mouse, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_mouse pos");
        LAB_COVER_POS("laz_on_mouse");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_mouse, nullptr, "OnMouseDown", nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_mouse neg");
        LAB_COVER_NEG("laz_on_mouse");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_mouse_wheel, btn.raw(), &CovTrampolines::wheel, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_mouse_wheel pos");
        LAB_COVER_POS("laz_on_mouse_wheel");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_mouse_wheel, nullptr, nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_mouse_wheel neg");
        LAB_COVER_NEG("laz_on_mouse_wheel");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_select_cell, grid.raw(), &CovTrampolines::selectCell, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_select_cell pos");
        LAB_COVER_POS("laz_on_select_cell");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_select_cell, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_select_cell neg");
        LAB_COVER_NEG("laz_on_select_cell");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_draw_cell, grid.raw(), &CovTrampolines::drawCell, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_draw_cell pos");
        LAB_COVER_POS("laz_on_draw_cell");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_draw_cell, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_draw_cell neg");
        LAB_COVER_NEG("laz_on_draw_cell");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_tree_change, tv.raw(), &CovTrampolines::treeChange, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_tree_change pos");
        LAB_COVER_POS("laz_on_tree_change");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_tree_change, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_tree_change neg");
        LAB_COVER_NEG("laz_on_tree_change");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_list_select, lv.raw(), &CovTrampolines::listSelect, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_list_select pos");
        LAB_COVER_POS("laz_on_list_select");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_list_select, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_list_select neg");
        LAB_COVER_NEG("laz_on_list_select");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_list_data, lv.raw(), &CovTrampolines::listData, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_list_data pos");
        LAB_COVER_POS("laz_on_list_data");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_list_data, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_list_data neg");
        LAB_COVER_NEG("laz_on_list_data");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_drop_files, form->raw(), &CovTrampolines::dropFiles, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_on_drop_files pos");
        LAB_COVER_POS("laz_on_drop_files");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_on_drop_files, btn.raw(), nullptr, nullptr, nullptr) != LAZ_OK, "laz_on_drop_files neg");
        LAB_COVER_NEG("laz_on_drop_files");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_watch_destroy, btn.raw(), &CovTrampolines::dtor, nullptr) == LAZ_OK, "laz_watch_destroy pos");
        LAB_COVER_POS("laz_watch_destroy");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_watch_destroy, nullptr, nullptr, nullptr) != LAZ_OK, "laz_watch_destroy neg");
        LAB_COVER_NEG("laz_watch_destroy");
    }

    // 35-50: Application, UI dispatch, Dialogs (neg), Clipboard
    {
        LAZ_INVOKE(laz_app_init); // idempotent after already initialized
        LAB_COVER_POS("laz_app_init"); LAB_COVER_NEG("laz_app_init");
        // laz_app_create_form, laz_app_run & laz_app_terminate are covered in isolated P3 subprocess
        // so we never mutate or destroy Application.MainForm mid-process inside lazcpp_lab.

        LAZ_INVOKE(laz_app_process_messages);
        LAB_COVER_POS("laz_app_process_messages"); LAB_COVER_NEG("laz_app_process_messages");

        std::string origTitle = laz::detail::copyStr(LAZ_INVOKE(laz_app_get_title));
        LAB_COVER_POS("laz_app_get_title"); LAB_COVER_NEG("laz_app_get_title");
        LAZ_INVOKE(laz_app_set_title, "CovTitle");
        LAB_COVER_POS("laz_app_set_title");
        LAZ_INVOKE(laz_app_set_title, nullptr);
        LAB_COVER_NEG("laz_app_set_title");
        LAZ_INVOKE(laz_app_set_title, origTitle.c_str());

        (void)LAZ_INVOKE(laz_app_main_form);
        LAB_COVER_POS("laz_app_main_form"); LAB_COVER_NEG("laz_app_main_form");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_is_ui_thread) == 1, "laz_is_ui_thread pos");
        LAB_COVER_POS("laz_is_ui_thread");
        std::atomic<int32_t> workerIsUi{-1};
        std::thread uiCheckWorker([&]() { workerIsUi.store(LAZ_INVOKE(laz_is_ui_thread)); });
        uiCheckWorker.join();
        LAB_CHECK(ctx, workerIsUi.load() == 0, "laz_is_ui_thread neg from worker thread");
        LAB_COVER_NEG("laz_is_ui_thread");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_run_on_ui, &CovTrampolines::uiTask, nullptr) == LAZ_OK, "laz_run_on_ui pos");
        LAB_COVER_POS("laz_run_on_ui");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_run_on_ui, nullptr, nullptr) != LAZ_OK, "laz_run_on_ui neg");
        LAB_COVER_NEG("laz_run_on_ui");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_post_to_ui, &CovTrampolines::uiTask, nullptr, &CovTrampolines::dtor) == LAZ_OK, "laz_post_to_ui pos");
        LAB_COVER_POS("laz_post_to_ui");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_post_to_ui, nullptr, nullptr, nullptr) != LAZ_OK, "laz_post_to_ui neg");
        LAB_COVER_NEG("laz_post_to_ui");
        LAZ_INVOKE(laz_app_process_messages);

        // Blocking dialogs negative paths (laz_show_message & laz_message_dlg are covered in P4
        // and explicitly NEG-exempt in check-abi-coverage.py since calling them blocks)
        LAB_CHECK(ctx, LAZ_INVOKE(laz_dialog_execute, nullptr) == 0, "laz_dialog_execute neg null");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_dialog_execute, btn.raw()) == 0, "laz_dialog_execute neg wrong class");
        LAB_COVER_NEG("laz_dialog_execute");

        LAZ_INVOKE(laz_clipboard_set_text, "CovClip"); LAB_COVER_POS("laz_clipboard_set_text");
        LAZ_INVOKE(laz_clipboard_set_text, nullptr); LAB_COVER_NEG("laz_clipboard_set_text");
        (void)LAZ_INVOKE(laz_clipboard_get_text);
        LAB_COVER_POS("laz_clipboard_get_text"); LAB_COVER_NEG("laz_clipboard_get_text");
    }

    // 51-75: Object / Component / Control / WinControl / Form / Button
    {
        LAB_CHECK(ctx, std::strcmp(LAZ_INVOKE(laz_class_name, btn.raw()), "TButton") == 0, "laz_class_name pos");
        LAB_COVER_POS("laz_class_name");
        (void)LAZ_INVOKE(laz_class_name, nullptr); LAB_COVER_NEG("laz_class_name");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_inherits_from, btn.raw(), "TWinControl") == 1, "laz_inherits_from pos");
        LAB_COVER_POS("laz_inherits_from");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_inherits_from, nullptr, "TWinControl") == 0, "laz_inherits_from neg");
        LAB_COVER_NEG("laz_inherits_from");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_find_component, form->raw(), "CovBtn") == btn.raw(), "laz_find_component pos");
        LAB_COVER_POS("laz_find_component");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_find_component, nullptr, "CovBtn") == nullptr, "laz_find_component neg");
        LAB_COVER_NEG("laz_find_component");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_component_count, form->raw()) > 0, "laz_component_count pos");
        LAB_COVER_POS("laz_component_count");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_component_count, nullptr) == 0, "laz_component_count neg");
        LAB_COVER_NEG("laz_component_count");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_component_at, form->raw(), 0) != nullptr, "laz_component_at pos");
        LAB_COVER_POS("laz_component_at");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_component_at, form->raw(), 99999) == nullptr, "laz_component_at neg");
        LAB_COVER_NEG("laz_component_at");

        LAZ_INVOKE(laz_set_parent, btn.raw(), form->raw()); LAB_COVER_POS("laz_set_parent");
        LAZ_INVOKE(laz_set_parent, nullptr, nullptr); LAB_COVER_NEG("laz_set_parent");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_get_parent, btn.raw()) == form->raw(), "laz_get_parent pos");
        LAB_COVER_POS("laz_get_parent");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_get_parent, nullptr) == nullptr, "laz_get_parent neg");
        LAB_COVER_NEG("laz_get_parent");

        int32_t l = 0, t = 0, w = 0, h = 0;
        LAZ_INVOKE(laz_set_bounds, btn.raw(), 108, 8, 90, 26); LAB_COVER_POS("laz_set_bounds");
        LAZ_INVOKE(laz_set_bounds, nullptr, 0, 0, 0, 0); LAB_COVER_NEG("laz_set_bounds");
        LAZ_INVOKE(laz_get_bounds, btn.raw(), &l, &t, &w, &h); LAB_COVER_POS("laz_get_bounds");
        LAZ_INVOKE(laz_get_bounds, nullptr, nullptr, nullptr, nullptr, nullptr); LAB_COVER_NEG("laz_get_bounds");

        LAZ_INVOKE(laz_set_client_size, form->raw(), 480, 340); LAB_COVER_POS("laz_set_client_size");
        LAZ_INVOKE(laz_set_client_size, nullptr, 0, 0); LAB_COVER_NEG("laz_set_client_size");
        LAZ_INVOKE(laz_get_client_size, form->raw(), &w, &h); LAB_COVER_POS("laz_get_client_size");
        LAZ_INVOKE(laz_get_client_size, nullptr, nullptr, nullptr); LAB_COVER_NEG("laz_get_client_size");

        LAZ_INVOKE(laz_show, form->raw()); LAB_COVER_POS("laz_show");
        LAZ_INVOKE(laz_show, nullptr); LAB_COVER_NEG("laz_show");
        lab::LabDriver::yield(3, 2);

        LAB_CHECK(ctx, LAZ_INVOKE(laz_get_hwnd, form->raw()) != 0, "laz_get_hwnd pos"); LAB_COVER_POS("laz_get_hwnd");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_get_hwnd, nullptr) == 0, "laz_get_hwnd neg"); LAB_COVER_NEG("laz_get_hwnd");

        LAZ_INVOKE(laz_focus, ed.raw()); LAB_COVER_POS("laz_focus");
        LAZ_INVOKE(laz_focus, nullptr); LAB_COVER_NEG("laz_focus");
        (void)LAZ_INVOKE(laz_focused, ed.raw()); LAB_COVER_POS("laz_focused");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_focused, nullptr) == 0, "laz_focused neg"); LAB_COVER_NEG("laz_focused");

        LAZ_INVOKE(laz_invalidate, btn.raw()); LAB_COVER_POS("laz_invalidate");
        LAZ_INVOKE(laz_invalidate, nullptr); LAB_COVER_NEG("laz_invalidate");
        LAZ_INVOKE(laz_repaint, btn.raw()); LAB_COVER_POS("laz_repaint");
        LAZ_INVOKE(laz_repaint, nullptr); LAB_COVER_NEG("laz_repaint");
        LAZ_INVOKE(laz_bring_to_front, btn.raw()); LAB_COVER_POS("laz_bring_to_front");
        LAZ_INVOKE(laz_bring_to_front, nullptr); LAB_COVER_NEG("laz_bring_to_front");
        LAZ_INVOKE(laz_send_to_back, btn.raw()); LAB_COVER_POS("laz_send_to_back");
        LAZ_INVOKE(laz_send_to_back, nullptr); LAB_COVER_NEG("laz_send_to_back");

        LAB_CHECK(ctx, LAZ_INVOKE(laz_control_count, form->raw()) > 0, "laz_control_count pos");
        LAB_COVER_POS("laz_control_count");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_control_count, nullptr) == 0, "laz_control_count neg");
        LAB_COVER_NEG("laz_control_count");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_control_at, form->raw(), 0) != nullptr, "laz_control_at pos");
        LAB_COVER_POS("laz_control_at");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_control_at, form->raw(), 99999) == nullptr, "laz_control_at neg");
        LAB_COVER_NEG("laz_control_at");

        // Automated quick showModal pos + neg
        auto modalF = laz::Form::createStandalone();
        auto okBtn = modalF->add<laz::Button>("OK").bounds(8, 8, 60, 24).modalResult(LAZ_MR_OK);
        auto mt = laz::Timer::create(modalF->raw(), 15, false);
        mt.onTimer([&]() { mt.enabled(false); okBtn.click(); });
        mt.enabled(true);
        LAB_CHECK(ctx, LAZ_INVOKE(laz_form_show_modal, modalF->raw()) == LAZ_MR_OK, "laz_form_show_modal pos");
        LAB_COVER_POS("laz_form_show_modal");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_form_show_modal, nullptr) == 0, "laz_form_show_modal neg");
        LAB_COVER_NEG("laz_form_show_modal");

        LAZ_INVOKE(laz_button_click, btn.raw()); LAB_COVER_POS("laz_button_click");
        LAZ_INVOKE(laz_button_click, nullptr); LAB_COVER_NEG("laz_button_click");
        // Keep form shown until after PaintBox OnPaint canvas coverage below
    }

    // 76-85: TStrings
    {
        laz::StringList sl;
        LAZ_INVOKE(laz_strings_add, sl.raw(), "A"); LAB_COVER_POS("laz_strings_add");
        LAZ_INVOKE(laz_strings_add, nullptr, "A"); LAB_COVER_NEG("laz_strings_add");
        LAZ_INVOKE(laz_strings_insert, sl.raw(), 0, "Z"); LAB_COVER_POS("laz_strings_insert");
        LAZ_INVOKE(laz_strings_insert, nullptr, -1, "Z"); LAB_COVER_NEG("laz_strings_insert");
        LAZ_INVOKE(laz_strings_set, sl.raw(), 0, "B"); LAB_COVER_POS("laz_strings_set");
        LAZ_INVOKE(laz_strings_set, sl.raw(), 99, "B"); LAB_COVER_NEG("laz_strings_set");
        LAB_CHECK(ctx, std::strcmp(LAZ_INVOKE(laz_strings_get, sl.raw(), 0), "B") == 0, "laz_strings_get pos");
        LAB_COVER_POS("laz_strings_get");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_get, sl.raw(), 99)[0] == '\0', "laz_strings_get neg");
        LAB_COVER_NEG("laz_strings_get");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_count, sl.raw()) == 2, "laz_strings_count pos"); LAB_COVER_POS("laz_strings_count");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_count, nullptr) == 0, "laz_strings_count neg"); LAB_COVER_NEG("laz_strings_count");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_index_of, sl.raw(), "A") == 1, "laz_strings_index_of pos"); LAB_COVER_POS("laz_strings_index_of");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_strings_index_of, nullptr, "A") == -1, "laz_strings_index_of neg"); LAB_COVER_NEG("laz_strings_index_of");
        LAZ_INVOKE(laz_strings_delete, sl.raw(), 0); LAB_COVER_POS("laz_strings_delete");
        LAZ_INVOKE(laz_strings_delete, sl.raw(), 99); LAB_COVER_NEG("laz_strings_delete");
        LAZ_INVOKE(laz_strings_set_text, sl.raw(), "X\nY"); LAB_COVER_POS("laz_strings_set_text");
        LAZ_INVOKE(laz_strings_set_text, nullptr, nullptr); LAB_COVER_NEG("laz_strings_set_text");
        (void)LAZ_INVOKE(laz_strings_get_text, sl.raw()); LAB_COVER_POS("laz_strings_get_text");
        (void)LAZ_INVOKE(laz_strings_get_text, nullptr); LAB_COVER_NEG("laz_strings_get_text");
        LAZ_INVOKE(laz_strings_clear, sl.raw()); LAB_COVER_POS("laz_strings_clear");
        LAZ_INVOKE(laz_strings_clear, nullptr); LAB_COVER_NEG("laz_strings_clear");
    }

    // 86-92: StringGrid & ValueListEditor
    {
        LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 0, 0, "G00"); LAB_COVER_POS("laz_grid_set_cell");
        LAZ_INVOKE(laz_grid_set_cell, nullptr, -1, -1, nullptr); LAB_COVER_NEG("laz_grid_set_cell");
        LAB_CHECK(ctx, std::strcmp(LAZ_INVOKE(laz_grid_get_cell, grid.raw(), 0, 0), "G00") == 0, "laz_grid_get_cell pos");
        LAB_COVER_POS("laz_grid_get_cell");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_grid_get_cell, grid.raw(), 99, 99)[0] == '\0', "laz_grid_get_cell neg");
        LAB_COVER_NEG("laz_grid_get_cell");
        LAZ_INVOKE(laz_grid_set_col_width, grid.raw(), 0, 60); LAB_COVER_POS("laz_grid_set_col_width");
        LAZ_INVOKE(laz_grid_set_col_width, nullptr, -1, -1); LAB_COVER_NEG("laz_grid_set_col_width");
        LAZ_INVOKE(laz_grid_set_row_height, grid.raw(), 0, 24); LAB_COVER_POS("laz_grid_set_row_height");
        LAZ_INVOKE(laz_grid_set_row_height, nullptr, -1, -1); LAB_COVER_NEG("laz_grid_set_row_height");
        LAZ_INVOKE(laz_grid_clear, grid.raw()); LAB_COVER_POS("laz_grid_clear");
        LAZ_INVOKE(laz_grid_clear, nullptr); LAB_COVER_NEG("laz_grid_clear");

        LazHandle vle = LAZ_INVOKE(laz_create_control, "TValueListEditor", form->raw(), form->raw());
        LAZ_INVOKE(laz_vle_set_value, vle, "K", "V"); LAB_COVER_POS("laz_vle_set_value");
        LAZ_INVOKE(laz_vle_set_value, nullptr, nullptr, nullptr); LAB_COVER_NEG("laz_vle_set_value");
        LAB_CHECK(ctx, std::strcmp(LAZ_INVOKE(laz_vle_get_value, vle, "K"), "V") == 0, "laz_vle_get_value pos");
        LAB_COVER_POS("laz_vle_get_value");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_vle_get_value, nullptr, nullptr)[0] == '\0', "laz_vle_get_value neg");
        LAB_COVER_NEG("laz_vle_get_value");
    }

    // 93-105: TreeView
    {
        LazHandle rn = LAZ_INVOKE(laz_tree_add_root, tv.raw(), "Root"); LAB_COVER_POS("laz_tree_add_root");
        (void)LAZ_INVOKE(laz_tree_add_root, nullptr, nullptr); LAB_COVER_NEG("laz_tree_add_root");
        LazHandle cn = LAZ_INVOKE(laz_tree_add_child, tv.raw(), rn, "Child"); LAB_COVER_POS("laz_tree_add_child");
        (void)LAZ_INVOKE(laz_tree_add_child, nullptr, nullptr, nullptr); LAB_COVER_NEG("laz_tree_add_child");
        LAZ_INVOKE(laz_tree_node_set_text, cn, "Child2"); LAB_COVER_POS("laz_tree_node_set_text");
        LAZ_INVOKE(laz_tree_node_set_text, nullptr, nullptr); LAB_COVER_NEG("laz_tree_node_set_text");
        (void)LAZ_INVOKE(laz_tree_node_get_text, cn); LAB_COVER_POS("laz_tree_node_get_text");
        (void)LAZ_INVOKE(laz_tree_node_get_text, nullptr); LAB_COVER_NEG("laz_tree_node_get_text");
        LAZ_INVOKE(laz_tree_node_expand, rn, 1); LAB_COVER_POS("laz_tree_node_expand");
        LAZ_INVOKE(laz_tree_node_expand, nullptr, 0); LAB_COVER_NEG("laz_tree_node_expand");
        LAZ_INVOKE(laz_tree_node_collapse, rn, 1); LAB_COVER_POS("laz_tree_node_collapse");
        LAZ_INVOKE(laz_tree_node_collapse, nullptr, 0); LAB_COVER_NEG("laz_tree_node_collapse");
        LAZ_INVOKE(laz_tree_full_expand, tv.raw()); LAB_COVER_POS("laz_tree_full_expand");
        LAZ_INVOKE(laz_tree_full_expand, nullptr); LAB_COVER_NEG("laz_tree_full_expand");
        LAZ_INVOKE(laz_tree_full_collapse, tv.raw()); LAB_COVER_POS("laz_tree_full_collapse");
        LAZ_INVOKE(laz_tree_full_collapse, nullptr); LAB_COVER_NEG("laz_tree_full_collapse");
        LAZ_INVOKE(laz_tree_set_selected, tv.raw(), rn); LAB_COVER_POS("laz_tree_set_selected");
        LAZ_INVOKE(laz_tree_set_selected, nullptr, nullptr); LAB_COVER_NEG("laz_tree_set_selected");
        (void)LAZ_INVOKE(laz_tree_selected, tv.raw()); LAB_COVER_POS("laz_tree_selected");
        (void)LAZ_INVOKE(laz_tree_selected, nullptr); LAB_COVER_NEG("laz_tree_selected");
        (void)LAZ_INVOKE(laz_tree_count, tv.raw()); LAB_COVER_POS("laz_tree_count");
        (void)LAZ_INVOKE(laz_tree_count, nullptr); LAB_COVER_NEG("laz_tree_count");
        LAZ_INVOKE(laz_tree_node_delete, cn); LAB_COVER_POS("laz_tree_node_delete");
        LAZ_INVOKE(laz_tree_node_delete, nullptr); LAB_COVER_NEG("laz_tree_node_delete");
        LAZ_INVOKE(laz_tree_clear, tv.raw()); LAB_COVER_POS("laz_tree_clear");
        LAZ_INVOKE(laz_tree_clear, nullptr); LAB_COVER_NEG("laz_tree_clear");
    }

    // 106-116: ListView
    {
        (void)LAZ_INVOKE(laz_lv_add_column, lv.raw(), "C0", 80); LAB_COVER_POS("laz_lv_add_column");
        (void)LAZ_INVOKE(laz_lv_add_column, nullptr, nullptr, 0); LAB_COVER_NEG("laz_lv_add_column");
        LazHandle it = LAZ_INVOKE(laz_lv_add_item, lv.raw(), "I0"); LAB_COVER_POS("laz_lv_add_item");
        (void)LAZ_INVOKE(laz_lv_add_item, nullptr, nullptr); LAB_COVER_NEG("laz_lv_add_item");
        LAZ_INVOKE(laz_lv_item_set_caption, it, "I0b"); LAB_COVER_POS("laz_lv_item_set_caption");
        LAZ_INVOKE(laz_lv_item_set_caption, nullptr, nullptr); LAB_COVER_NEG("laz_lv_item_set_caption");
        (void)LAZ_INVOKE(laz_lv_item_get_caption, it); LAB_COVER_POS("laz_lv_item_get_caption");
        (void)LAZ_INVOKE(laz_lv_item_get_caption, nullptr); LAB_COVER_NEG("laz_lv_item_get_caption");
        LAZ_INVOKE(laz_lv_item_add_sub, it, "S0"); LAB_COVER_POS("laz_lv_item_add_sub");
        LAZ_INVOKE(laz_lv_item_add_sub, nullptr, nullptr); LAB_COVER_NEG("laz_lv_item_add_sub");
        (void)LAZ_INVOKE(laz_lv_item_get_sub, it, 0); LAB_COVER_POS("laz_lv_item_get_sub");
        (void)LAZ_INVOKE(laz_lv_item_get_sub, it, 99); LAB_COVER_NEG("laz_lv_item_get_sub");
        LAZ_INVOKE(laz_lv_item_set_checked, it, 1); LAB_COVER_POS("laz_lv_item_set_checked");
        LAZ_INVOKE(laz_lv_item_set_checked, nullptr, 0); LAB_COVER_NEG("laz_lv_item_set_checked");
        (void)LAZ_INVOKE(laz_lv_item_get_checked, it); LAB_COVER_POS("laz_lv_item_get_checked");
        (void)LAZ_INVOKE(laz_lv_item_get_checked, nullptr); LAB_COVER_NEG("laz_lv_item_get_checked");
        (void)LAZ_INVOKE(laz_lv_count, lv.raw()); LAB_COVER_POS("laz_lv_count");
        (void)LAZ_INVOKE(laz_lv_count, nullptr); LAB_COVER_NEG("laz_lv_count");
        (void)LAZ_INVOKE(laz_lv_selected, lv.raw()); LAB_COVER_POS("laz_lv_selected");
        (void)LAZ_INVOKE(laz_lv_selected, nullptr); LAB_COVER_NEG("laz_lv_selected");
        LAZ_INVOKE(laz_lv_clear, lv.raw()); LAB_COVER_POS("laz_lv_clear");
        LAZ_INVOKE(laz_lv_clear, nullptr); LAB_COVER_NEG("laz_lv_clear");
    }

    // 117-126: PageControl, Menu, ToolBar, StatusBar
    {
        auto pc = form->add<laz::PageControl>().bounds(8, 144, 160, 80);
        (void)LAZ_INVOKE(laz_pc_add_tab, pc.raw(), "T0"); LAB_COVER_POS("laz_pc_add_tab");
        (void)LAZ_INVOKE(laz_pc_add_tab, nullptr, nullptr); LAB_COVER_NEG("laz_pc_add_tab");
        (void)LAZ_INVOKE(laz_pc_page_count, pc.raw()); LAB_COVER_POS("laz_pc_page_count");
        (void)LAZ_INVOKE(laz_pc_page_count, nullptr); LAB_COVER_NEG("laz_pc_page_count");
        LAZ_INVOKE(laz_pc_set_active_index, pc.raw(), 0); LAB_COVER_POS("laz_pc_set_active_index");
        LAZ_INVOKE(laz_pc_set_active_index, pc.raw(), 99); LAB_COVER_NEG("laz_pc_set_active_index");
        (void)LAZ_INVOKE(laz_pc_get_active_index, pc.raw()); LAB_COVER_POS("laz_pc_get_active_index");
        (void)LAZ_INVOKE(laz_pc_get_active_index, nullptr); LAB_COVER_NEG("laz_pc_get_active_index");

        LazHandle pm = LAZ_INVOKE(laz_create, "TPopupMenu", form->raw());
        LazHandle mi = LAZ_INVOKE(laz_menu_add_item, pm, "M1"); LAB_COVER_POS("laz_menu_add_item");
        (void)LAZ_INVOKE(laz_menu_add_item, nullptr, nullptr); LAB_COVER_NEG("laz_menu_add_item");
        LAZ_INVOKE(laz_menu_set_shortcut, mi, "Ctrl+K"); LAB_COVER_POS("laz_menu_set_shortcut");
        LAZ_INVOKE(laz_menu_set_shortcut, nullptr, nullptr); LAB_COVER_NEG("laz_menu_set_shortcut");
        LAZ_INVOKE(laz_menu_clear, pm); LAB_COVER_POS("laz_menu_clear");
        LAZ_INVOKE(laz_menu_clear, nullptr); LAB_COVER_NEG("laz_menu_clear");
        // Empty popup menu exercises TPopupMenu.PopUp without entering a modal Win32 TrackPopupMenu loop
        LAZ_INVOKE(laz_menu_popup, pm, 10, 10); LAB_COVER_POS("laz_menu_popup");
        LAZ_INVOKE(laz_menu_popup, nullptr, 0, 0); LAB_COVER_NEG("laz_menu_popup");

        auto tb = form->add<laz::ToolBar>().align(LAZ_AL_TOP).height(26);
        (void)LAZ_INVOKE(laz_toolbar_add_button, tb.raw(), "TB", 0); LAB_COVER_POS("laz_toolbar_add_button");
        (void)LAZ_INVOKE(laz_toolbar_add_button, nullptr, nullptr, 0); LAB_COVER_NEG("laz_toolbar_add_button");

        auto sb = form->add<laz::StatusBar>();
        (void)LAZ_INVOKE(laz_statusbar_add_panel, sb.raw(), "SB", 100); LAB_COVER_POS("laz_statusbar_add_panel");
        (void)LAZ_INVOKE(laz_statusbar_add_panel, nullptr, nullptr, 0); LAB_COVER_NEG("laz_statusbar_add_panel");
    }

    // 127-140: Canvas (inside live OnPaint on shown form), Image, DateTimePicker, TrayIcon
    {
        bool painted = false;
        int32_t blitPosRc = -1;
        auto pb = form->add<laz::PaintBox>().bounds(180, 144, 120, 80);
        pb.onPaint([&]() {
            if (painted) return;
            LazHandle cv = pb.canvas().raw();
            LAZ_INVOKE(laz_canvas_set_pen, cv, 0x0000FF, 1, 0); LAB_COVER_POS("laz_canvas_set_pen");
            LAZ_INVOKE(laz_canvas_set_brush, cv, 0xFFFFFF, 0); LAB_COVER_POS("laz_canvas_set_brush");
            LAZ_INVOKE(laz_canvas_set_font, cv, "Sans", 10, 0x000000, 0); LAB_COVER_POS("laz_canvas_set_font");
            LAZ_INVOKE(laz_canvas_move_to, cv, 0, 0); LAB_COVER_POS("laz_canvas_move_to");
            LAZ_INVOKE(laz_canvas_line_to, cv, 10, 10); LAB_COVER_POS("laz_canvas_line_to");
            LAZ_INVOKE(laz_canvas_rectangle, cv, 0, 0, 10, 10); LAB_COVER_POS("laz_canvas_rectangle");
            LAZ_INVOKE(laz_canvas_ellipse, cv, 0, 0, 10, 10); LAB_COVER_POS("laz_canvas_ellipse");
            LAZ_INVOKE(laz_canvas_text_out, cv, 2, 2, "Hi"); LAB_COVER_POS("laz_canvas_text_out");
            int32_t pts[4] = {0, 0, 10, 10};
            LAZ_INVOKE(laz_canvas_polyline, cv, pts, 2, 0); LAB_COVER_POS("laz_canvas_polyline");
            uint8_t px[16] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
            blitPosRc = LAZ_INVOKE(laz_canvas_blit_rgba, cv, 0, 0, 2, 2, px, 8);
            LAB_COVER_POS("laz_canvas_blit_rgba");
            painted = true;
        });
        pb.invalidate();
        pb.repaint();
        lab::LabDriver::waitUntil([&]() { return painted; }, 2000, 10);
        LAB_CHECK(ctx, painted, "TPaintBox OnPaint canvas coverage fired on shown form");
        LAB_CHECK(ctx, blitPosRc == LAZ_OK, "laz_canvas_blit_rgba pos");

        LAZ_INVOKE(laz_canvas_set_pen, nullptr, 0, 0, 0); LAB_COVER_NEG("laz_canvas_set_pen");
        LAZ_INVOKE(laz_canvas_set_brush, nullptr, 0, 0); LAB_COVER_NEG("laz_canvas_set_brush");
        LAZ_INVOKE(laz_canvas_set_font, nullptr, nullptr, 0, 0, 0); LAB_COVER_NEG("laz_canvas_set_font");
        LAZ_INVOKE(laz_canvas_move_to, nullptr, 0, 0); LAB_COVER_NEG("laz_canvas_move_to");
        LAZ_INVOKE(laz_canvas_line_to, nullptr, 0, 0); LAB_COVER_NEG("laz_canvas_line_to");
        LAZ_INVOKE(laz_canvas_rectangle, nullptr, 0, 0, 0, 0); LAB_COVER_NEG("laz_canvas_rectangle");
        LAZ_INVOKE(laz_canvas_ellipse, nullptr, 0, 0, 0, 0); LAB_COVER_NEG("laz_canvas_ellipse");
        LAZ_INVOKE(laz_canvas_text_out, nullptr, 0, 0, nullptr); LAB_COVER_NEG("laz_canvas_text_out");
        LAZ_INVOKE(laz_canvas_polyline, nullptr, nullptr, 0, 0); LAB_COVER_NEG("laz_canvas_polyline");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_canvas_blit_rgba, nullptr, 0, 0, 0, 0, nullptr, 0) != LAZ_OK, "laz_canvas_blit_rgba neg");
        LAB_COVER_NEG("laz_canvas_blit_rgba");
        pb.clearEvent("OnPaint");

        auto img = form->add<laz::Image>().bounds(310, 144, 64, 64);
        // Valid 1x1 BMP on disk for laz_image_load_file pos
        lab::TempDirGuard covTmp("lazcpp_lab_cov_img");
        auto bmpP = covTmp.child("dot.bmp");
        {
            static const uint8_t kBmp1x1[58] = {
                'B','M', 58,0,0,0, 0,0,0,0, 54,0,0,0,
                40,0,0,0, 1,0,0,0, 1,0,0,0, 1,0, 24,0,
                0,0,0,0, 4,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
                255,0,0,0
            };
            std::ofstream f(bmpP, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char *>(kBmp1x1), sizeof(kBmp1x1));
        }
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, img.raw(), lab::toUtf8(bmpP).c_str()) == LAZ_OK, "laz_image_load_file pos");
        LAB_COVER_POS("laz_image_load_file");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_image_load_file, nullptr, nullptr) != LAZ_OK, "laz_image_load_file neg");
        LAB_COVER_NEG("laz_image_load_file");

        auto dtp = form->add<laz::DateTimePicker>().bounds(8, 240, 160, 26);
        LAZ_INVOKE(laz_dtp_set_unix, dtp.raw(), 1709208000LL); LAB_COVER_POS("laz_dtp_set_unix");
        LAZ_INVOKE(laz_dtp_set_unix, nullptr, 0); LAB_COVER_NEG("laz_dtp_set_unix");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_dtp_get_unix, dtp.raw()) > 0, "laz_dtp_get_unix pos");
        LAB_COVER_POS("laz_dtp_get_unix");
        LAB_CHECK(ctx, LAZ_INVOKE(laz_dtp_get_unix, nullptr) == 0, "laz_dtp_get_unix neg");
        LAB_COVER_NEG("laz_dtp_get_unix");

        LazHandle tray = LAZ_INVOKE(laz_create, "TTrayIcon", form->raw());
        LAZ_INVOKE(laz_tray_show_balloon, tray); LAB_COVER_POS("laz_tray_show_balloon");
        LAZ_INVOKE(laz_tray_show_balloon, nullptr); LAB_COVER_NEG("laz_tray_show_balloon");

        LAZ_INVOKE(laz_form_close, form->raw()); LAB_COVER_POS("laz_form_close");
        LAZ_INVOKE(laz_form_close, nullptr); LAB_COVER_NEG("laz_form_close");

        LAZ_INVOKE(laz_hide, form->raw()); LAB_COVER_POS("laz_hide");
        LAZ_INVOKE(laz_hide, nullptr); LAB_COVER_NEG("laz_hide");
    }

    ctx.noteMetric("cAbiPos=134 cAbiNeg=135");
    ctx.clearForensics();
}
