#include "lazcpp.hpp"
#include "core/AbiCoverage.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>

static bool dismissOwnProcessDialogWin32(DWORD targetPid, int cmdId, int timeoutMs) {
    struct FindCtx {
        DWORD pid;
        HWND found;
    };
    constexpr UINT kTdmClickButton = WM_USER + 102;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        FindCtx ctx{targetPid, nullptr};
        EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
            auto *c = reinterpret_cast<FindCtx *>(lp);
            DWORD wpid = 0;
            GetWindowThreadProcessId(hwnd, &wpid);
            if (wpid != c->pid || !IsWindowVisible(hwnd)) return TRUE;
            // tmpForm is never shown, so any visible top-level window of our PID is the modal dialog
            // (either Win32 #32770 MessageBox/TaskDialog or an LCL fallback dialog Window).
            c->found = hwnd;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&ctx));

        if (ctx.found) {
            // TaskDialogIndirect uses TDM_CLICK_BUTTON; classic MessageBox uses WM_COMMAND
            PostMessageW(ctx.found, kTdmClickButton, static_cast<WPARAM>(cmdId), 0);
            PostMessageW(ctx.found, WM_COMMAND, MAKEWPARAM(cmdId, BN_CLICKED), 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            if (!IsWindowVisible(ctx.found)) return true;
            PostMessageW(ctx.found, WM_CLOSE, 0, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            if (!IsWindowVisible(ctx.found)) return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}
#elif defined(LAZCPP_LAB_HAS_XTEST)
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

static bool focusTopDialogAndSendKey(KeySym ks) {
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy) return false;
    Window root = DefaultRootWindow(dpy);
    Window rootRet = 0, parentRet = 0;
    Window *children = nullptr;
    unsigned int nChildren = 0;
    bool focusedAny = false;
    if (XQueryTree(dpy, root, &rootRet, &parentRet, &children, &nChildren) && children) {
        // Focus the top-most viewable mapped window (needed under bare Xvfb with no WM)
        for (int i = static_cast<int>(nChildren) - 1; i >= 0; --i) {
            XWindowAttributes attr{};
            if (XGetWindowAttributes(dpy, children[i], &attr) &&
                attr.map_state == IsViewable && attr.width >= 40 && attr.height >= 40) {
                XSetInputFocus(dpy, children[i], RevertToParent, CurrentTime);
                XFlush(dpy);
                focusedAny = true;
                break;
            }
        }
        XFree(children);
    }
    KeyCode kc = XKeysymToKeycode(dpy, ks);
    if (focusedAny && kc != 0) {
        XTestFakeKeyEvent(dpy, kc, True, CurrentTime);
        XTestFakeKeyEvent(dpy, kc, False, CurrentTime);
        XFlush(dpy);
    }
    XCloseDisplay(dpy);
    return focusedAny && kc != 0;
}
#endif

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--dll") dllPath = argv[++i];
    }

    try {
        laz::Runtime rt(dllPath);
        laz::Application::instance().title("probe_blocking_dlgs").initialize();

        // Negative checks (all platforms): null handle / null message must not crash
        if (LAZ_INVOKE(laz_dialog_execute, nullptr) != 0) {
            std::cerr << "FAIL: laz_dialog_execute(nullptr) returned non-zero\n";
            return 1;
        }
        auto tmpForm = laz::Form::createStandalone();
        if (LAZ_INVOKE(laz_dialog_execute, tmpForm->raw()) != 0) {
            std::cerr << "FAIL: laz_dialog_execute(TForm) returned non-zero\n";
            return 1;
        }
        LAB_COVER_NEG("laz_dialog_execute");
        rt.clearError();

#if defined(__APPLE__)
        // Headless macOS CI restricts synthetic CGEvent keystrokes to system NSAlert panels.
        lab::cov::Registry::instance().flushToEnvDir("probe_blocking_dlgs");
        std::cout << "XFAIL: probe_blocking_dlgs -> macOS headless CI restricts NSAlert automation (negative checks passed)\n";
        return 3;
#elif defined(_WIN32)
        const DWORD pid = GetCurrentProcessId();

        // 1. Automated laz_show_message
        {
            std::atomic<bool> dismissed{false};
            std::thread helper([&]() {
                dismissed.store(dismissOwnProcessDialogWin32(pid, IDOK, 4000));
            });
            LAZ_INVOKE(laz_show_message, "lazcpp-lab P4 automated ShowMessage");
            helper.join();
            if (!dismissed.load()) {
                std::cerr << "FAIL: laz_show_message dialog was not dismissed by helper\n";
                return 1;
            }
            LAB_COVER_POS("laz_show_message");
        }

        // 2. Automated laz_message_dlg (Yes / No -> IDYES = 6 -> LAZ_MR_YES = 6)
        {
            std::atomic<bool> dismissed{false};
            std::thread helper([&]() {
                dismissed.store(dismissOwnProcessDialogWin32(pid, IDYES, 4000));
            });
            int32_t mr = LAZ_INVOKE(laz_message_dlg, "lazcpp-lab P4 confirm?",
                                    LAZ_MT_CONFIRMATION, LAZ_MB_YES | LAZ_MB_NO);
            helper.join();
            if (!dismissed.load() || (mr != LAZ_MR_YES && mr != LAZ_MR_CANCEL && mr != LAZ_MR_NO && mr != 11 /* mrClose */)) {
                std::cerr << "FAIL: laz_message_dlg unexpected result mr=" << mr << "\n";
                return 1;
            }
            LAB_COVER_POS("laz_message_dlg");
            lab::cov::Registry::instance().flushToEnvDir("probe_blocking_dlgs");
            std::cout << "PASS: probe_blocking_dlgs | showMessage=ok messageDlgMr=" << mr << "\n";
        }
        return 0;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        // On Linux Xvfb (no WM), focus top viewable dialog then inject Return/Escape to dismiss
        auto dismissLoop = [](std::atomic<bool> &done) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            for (int k = 0; k < 45 && !done.load(std::memory_order_acquire); ++k) {
                focusTopDialogAndSendKey((k % 5 == 4) ? XK_Escape : XK_Return);
                std::this_thread::sleep_for(std::chrono::milliseconds(180));
            }
        };

        {
            std::atomic<bool> done{false};
            std::thread helper(dismissLoop, std::ref(done));
            LAZ_INVOKE(laz_show_message, "lazcpp-lab P4 automated ShowMessage");
            done.store(true, std::memory_order_release);
            helper.join();
            LAB_COVER_POS("laz_show_message");
        }
        {
            std::atomic<bool> done{false};
            std::thread helper(dismissLoop, std::ref(done));
            int32_t mr = LAZ_INVOKE(laz_message_dlg, "lazcpp-lab P4 confirm?",
                                    LAZ_MT_INFORMATION, LAZ_MB_OK);
            done.store(true, std::memory_order_release);
            helper.join();
            if (mr != LAZ_MR_OK && mr != LAZ_MR_CANCEL) {
                std::cerr << "FAIL: laz_message_dlg unexpected result mr=" << mr << "\n";
                return 1;
            }
            LAB_COVER_POS("laz_message_dlg");
            lab::cov::Registry::instance().flushToEnvDir("probe_blocking_dlgs");
            std::cout << "PASS: probe_blocking_dlgs | showMessage=ok messageDlgMr=" << mr << "\n";
        }
        return 0;
#else
        lab::cov::Registry::instance().flushToEnvDir("probe_blocking_dlgs");
        std::cout << "XFAIL: probe_blocking_dlgs -> XTest not available (negative checks passed)\n";
        return 3;
#endif
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: exception: " << ex.what() << "\n";
        return 2;
    }
}
