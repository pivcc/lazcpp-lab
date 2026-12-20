#ifndef LAZCPP_LAB_DRIVER_HPP
#define LAZCPP_LAB_DRIVER_HPP

#include "lazcpp.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <sstream>
#include <string>
#include <thread>

#ifdef _WIN32
#  include <windows.h>
#elif defined(LAZCPP_LAB_HAS_XTEST)
#  include <X11/Xlib.h>
#  include <X11/keysym.h>
#  include <X11/extensions/XTest.h>
#endif

namespace lab {

// Dear ImGui Test Engine / wxUIActionSimulator-inspired input & synchronization driver.
class LabDriver {
public:
    static void yield(int iterations = 6, int sleepMs = 4) {
        auto app = laz::Application::instance();
        for (int i = 0; i < iterations; ++i) {
            app.processMessages();
            if (sleepMs > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
            }
        }
        app.processMessages();
    }

    static bool waitUntil(const std::function<bool()> &pred, int timeoutMs = 1500, int stepMs = 10) {
        auto app = laz::Application::instance();
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (true) {
            app.processMessages();
            if (pred()) return true;
            if (std::chrono::steady_clock::now() >= deadline) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        }
    }

    static bool nativeInputAvailable() {
#ifdef _WIN32
        return true;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        Display *dpy = XOpenDisplay(nullptr);
        if (!dpy) return false;
        int evBase = 0, errBase = 0, maj = 0, min = 0;
        bool ok = (XTestQueryExtension(dpy, &evBase, &errBase, &maj, &min) != 0);
        XCloseDisplay(dpy);
        return ok;
#else
        return false;
#endif
    }

    // Computes absolute screen coordinates for a control relative to its root Form.
    static bool controlScreenCenter(LazHandle rootForm, LazHandle ctrl, int &outX, int &outY) {
        if (!rootForm || !ctrl) return false;
        int32_t x = 0, y = 0, w = 0, h = 0;
        LAZ_INVOKE(laz_get_bounds, ctrl, &x, &y, &w, &h);
        int cx = w / 2;
        int cy = h / 2;
        LazHandle cur = ctrl;
        int ox = cx, oy = cy;
        while (cur && cur != rootForm) {
            int32_t bx = 0, by = 0, bw = 0, bh = 0;
            LAZ_INVOKE(laz_get_bounds, cur, &bx, &by, &bw, &bh);
            ox += bx;
            oy += by;
            cur = LAZ_INVOKE(laz_get_parent, cur);
        }
#ifdef _WIN32
        HWND rootHwnd = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, rootForm));
        if (!rootHwnd) return false;
        POINT pt{ox, oy};
        ClientToScreen(rootHwnd, &pt);
        outX = pt.x;
        outY = pt.y;
        return true;
#else
        std::string wr = laz::detail::copyStr(LAZ_INVOKE(laz_prop_get_str, rootForm, "__laz_window_rect"));
        int wl = 0, wt = 0, ww = 0, wh = 0;
        char c1 = 0, c2 = 0, c3 = 0;
        std::istringstream iss(wr);
        if (!(iss >> wl >> c1 >> wt >> c2 >> ww >> c3 >> wh) || ww <= 0 || wh <= 0) {
            int32_t fl = 0, ft = 0, fw = 0, fh = 0;
            LAZ_INVOKE(laz_get_bounds, rootForm, &fl, &ft, &fw, &fh);
            wl = fl;
            wt = ft;
        }
        outX = wl + ox;
        outY = wt + oy;
        return true;
#endif
    }

    static bool clickControl(LazHandle rootForm, LazHandle ctrl) {
        if (!rootForm || !ctrl) return false;
#ifdef _WIN32
        if (LAZ_INVOKE(laz_inherits_from, ctrl, "TWinControl")) {
            HWND hw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, ctrl));
            if (!hw) return false;
            RECT rc{};
            GetClientRect(hw, &rc);
            LPARAM lp = MAKELPARAM((rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2);
            SendMessageW(hw, WM_LBUTTONDOWN, MK_LBUTTON, lp);
            SendMessageW(hw, WM_LBUTTONUP, 0, lp);
            yield(4, 2);
            return true;
        }
        // GraphicControl (e.g., TPaintBox): route via parent WinControl coordinates
        LazHandle par = LAZ_INVOKE(laz_get_parent, ctrl);
        if (!par) return false;
        HWND phw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, par));
        if (!phw) return false;
        int32_t bx = 0, by = 0, bw = 0, bh = 0;
        LAZ_INVOKE(laz_get_bounds, ctrl, &bx, &by, &bw, &bh);
        LPARAM lp = MAKELPARAM(bx + bw / 2, by + bh / 2);
        SendMessageW(phw, WM_LBUTTONDOWN, MK_LBUTTON, lp);
        SendMessageW(phw, WM_LBUTTONUP, 0, lp);
        yield(4, 2);
        return true;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        int sx = 0, sy = 0;
        if (!controlScreenCenter(rootForm, ctrl, sx, sy)) return false;
        Display *dpy = XOpenDisplay(nullptr);
        if (!dpy) return false;
        XTestFakeMotionEvent(dpy, -1, sx, sy, CurrentTime);
        XTestFakeButtonEvent(dpy, 1, True, CurrentTime);
        XTestFakeButtonEvent(dpy, 1, False, CurrentTime);
        XFlush(dpy);
        XCloseDisplay(dpy);
        yield(6, 5);
        return true;
#else
        (void)rootForm; (void)ctrl;
        return false;
#endif
    }

    static bool doubleClickControl(LazHandle rootForm, LazHandle ctrl) {
        if (!rootForm || !ctrl) return false;
#ifdef _WIN32
        if (LAZ_INVOKE(laz_inherits_from, ctrl, "TWinControl")) {
            HWND hw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, ctrl));
            if (!hw) return false;
            RECT rc{};
            GetClientRect(hw, &rc);
            LPARAM lp = MAKELPARAM((rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2);
            SendMessageW(hw, WM_LBUTTONDOWN, MK_LBUTTON, lp);
            SendMessageW(hw, WM_LBUTTONUP, 0, lp);
            SendMessageW(hw, WM_LBUTTONDBLCLK, MK_LBUTTON, lp);
            SendMessageW(hw, WM_LBUTTONUP, 0, lp);
            yield(4, 2);
            return true;
        }
        return false;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        int sx = 0, sy = 0;
        if (!controlScreenCenter(rootForm, ctrl, sx, sy)) return false;
        Display *dpy = XOpenDisplay(nullptr);
        if (!dpy) return false;
        XTestFakeMotionEvent(dpy, -1, sx, sy, CurrentTime);
        for (int i = 0; i < 2; ++i) {
            XTestFakeButtonEvent(dpy, 1, True, CurrentTime);
            XTestFakeButtonEvent(dpy, 1, False, CurrentTime);
            XFlush(dpy);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        XCloseDisplay(dpy);
        yield(6, 5);
        return true;
#else
        (void)rootForm; (void)ctrl;
        return false;
#endif
    }

    static bool wheelControl(LazHandle rootForm, LazHandle ctrl, int delta) {
        if (!rootForm || !ctrl) return false;
#ifdef _WIN32
        LazHandle target = LAZ_INVOKE(laz_inherits_from, ctrl, "TWinControl") ? ctrl : LAZ_INVOKE(laz_get_parent, ctrl);
        if (!target) return false;
        HWND hw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, target));
        if (!hw) return false;
        int sx = 0, sy = 0;
        if (!controlScreenCenter(rootForm, ctrl, sx, sy)) return false;
        WPARAM wp = MAKEWPARAM(0, static_cast<short>(delta));
        LPARAM lp = MAKELPARAM(sx, sy);
        SendMessageW(hw, WM_MOUSEWHEEL, wp, lp);
        yield(4, 2);
        return true;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        int sx = 0, sy = 0;
        if (!controlScreenCenter(rootForm, ctrl, sx, sy)) return false;
        Display *dpy = XOpenDisplay(nullptr);
        if (!dpy) return false;
        unsigned int btn = (delta >= 0) ? 4u : 5u;
        XTestFakeMotionEvent(dpy, -1, sx, sy, CurrentTime);
        XTestFakeButtonEvent(dpy, btn, True, CurrentTime);
        XTestFakeButtonEvent(dpy, btn, False, CurrentTime);
        XFlush(dpy);
        XCloseDisplay(dpy);
        yield(6, 5);
        return true;
#else
        (void)rootForm; (void)ctrl; (void)delta;
        return false;
#endif
    }

    static bool dragControl(LazHandle rootForm, LazHandle ctrl, int dx, int dy) {
        if (!rootForm || !ctrl) return false;
#ifdef _WIN32
        HWND hw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, ctrl));
        if (!hw) return false;
        int sx = 0, sy = 0;
        if (!controlScreenCenter(rootForm, ctrl, sx, sy)) return false;
        RECT rc{};
        GetClientRect(hw, &rc);
        int cx = (rc.right - rc.left) / 2;
        int cy = (rc.bottom - rc.top) / 2;
        POINT savedCursor{};
        bool hadCursor = (GetCursorPos(&savedCursor) != 0);
        SetCursorPos(sx, sy);
        SendMessageW(hw, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(cx, cy));
        yield(2, 2);
        const int steps = 6;
        for (int i = 1; i <= steps; ++i) {
            int stepDx = (dx * i) / steps;
            int stepDy = (dy * i) / steps;
            SetCursorPos(sx + stepDx, sy + stepDy);
            SendMessageW(hw, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(cx + stepDx, cy + stepDy));
            yield(2, 2);
        }
        SetCursorPos(sx + dx, sy + dy);
        SendMessageW(hw, WM_LBUTTONUP, 0, MAKELPARAM(cx + dx, cy + dy));
        if (hadCursor) SetCursorPos(savedCursor.x, savedCursor.y);
        yield(5, 4);
        return true;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        struct XDisplayGuard {
            Display *dpy = nullptr;
            bool btnDown = false;
            explicit XDisplayGuard(Display *d) noexcept : dpy(d) {}
            ~XDisplayGuard() {
                if (dpy) {
                    if (btnDown) {
                        XTestFakeButtonEvent(dpy, 1, False, CurrentTime);
                        XFlush(dpy);
                    }
                    XCloseDisplay(dpy);
                }
            }
        };
        int sx = 0, sy = 0;
        if (!controlScreenCenter(rootForm, ctrl, sx, sy)) return false;
        XDisplayGuard xg(XOpenDisplay(nullptr));
        if (!xg.dpy) return false;
        XTestFakeMotionEvent(xg.dpy, -1, sx, sy, CurrentTime);
        XFlush(xg.dpy);
        yield(2, 3);
        XTestFakeButtonEvent(xg.dpy, 1, True, CurrentTime);
        xg.btnDown = true;
        XFlush(xg.dpy);
        yield(3, 5);
        const int steps = 6;
        for (int i = 1; i <= steps; ++i) {
            XTestFakeMotionEvent(xg.dpy, -1, sx + (dx * i) / steps, sy + (dy * i) / steps, CurrentTime);
            XFlush(xg.dpy);
            yield(2, 5);
        }
        XTestFakeButtonEvent(xg.dpy, 1, False, CurrentTime);
        xg.btnDown = false;
        XFlush(xg.dpy);
        yield(6, 5);
        return true;
#else
        (void)rootForm; (void)ctrl; (void)dx; (void)dy;
        return false;
#endif
    }

    static bool typeAscii(LazHandle rootForm, LazHandle ctrl, const std::string &text) {
        if (!rootForm || !ctrl) return false;
        LAZ_INVOKE(laz_focus, ctrl);
        yield(3, 2);
#ifdef _WIN32
        HWND hw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, ctrl));
        if (!hw) return false;
        for (char c : text) {
            SendMessageW(hw, WM_CHAR, static_cast<WPARAM>(static_cast<unsigned char>(c)), 1);
        }
        yield(4, 2);
        return true;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        clickControl(rootForm, ctrl);
        Display *dpy = XOpenDisplay(nullptr);
        if (!dpy) return false;
        for (char c : text) {
            KeySym ks = static_cast<KeySym>(static_cast<unsigned char>(c));
            KeyCode kc = XKeysymToKeycode(dpy, ks);
            if (kc == 0) continue;
            bool needShift = (c >= 'A' && c <= 'Z');
            KeyCode shiftKc = XKeysymToKeycode(dpy, XK_Shift_L);
            if (needShift && shiftKc) XTestFakeKeyEvent(dpy, shiftKc, True, CurrentTime);
            XTestFakeKeyEvent(dpy, kc, True, CurrentTime);
            XTestFakeKeyEvent(dpy, kc, False, CurrentTime);
            if (needShift && shiftKc) XTestFakeKeyEvent(dpy, shiftKc, False, CurrentTime);
        }
        XFlush(dpy);
        XCloseDisplay(dpy);
        yield(6, 5);
        return true;
#else
        (void)text;
        return false;
#endif
    }

    static bool sendKey(LazHandle rootForm, LazHandle ctrl, uint16_t vk) {
        if (!rootForm || !ctrl) return false;
#ifdef _WIN32
        HWND hw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, ctrl));
        if (!hw) return false;
        SendMessageW(hw, WM_KEYDOWN, static_cast<WPARAM>(vk), 1);
        SendMessageW(hw, WM_KEYUP, static_cast<WPARAM>(vk), 0xC0000001u);
        yield(4, 2);
        return true;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        Display *dpy = XOpenDisplay(nullptr);
        if (!dpy) return false;
        KeySym ks = NoSymbol;
        if (vk == 0x09) ks = XK_Tab;
        else if (vk == 0x0D) ks = XK_Return;
        else if (vk == 0x1B) ks = XK_Escape;
        else if (vk >= 'A' && vk <= 'Z') ks = static_cast<KeySym>(vk + ('a' - 'A'));
        if (ks == NoSymbol) { XCloseDisplay(dpy); return false; }
        KeyCode kc = XKeysymToKeycode(dpy, ks);
        if (kc != 0) {
            XTestFakeKeyEvent(dpy, kc, True, CurrentTime);
            XTestFakeKeyEvent(dpy, kc, False, CurrentTime);
            XFlush(dpy);
        }
        XCloseDisplay(dpy);
        yield(6, 5);
        return kc != 0;
#else
        (void)vk;
        return false;
#endif
    }

    static bool sendCtrlKey(LazHandle rootForm, LazHandle ctrl, char upperAlpha) {
        if (!rootForm || !ctrl || upperAlpha < 'A' || upperAlpha > 'Z') return false;
#ifdef _WIN32
        HWND hw = reinterpret_cast<HWND>(LAZ_INVOKE(laz_get_hwnd, ctrl));
        if (!hw) return false;
        BYTE ks[256]{};
        bool hadState = (GetKeyboardState(ks) != 0);
        BYTE savedCtrl = ks[VK_CONTROL];
        BYTE savedLCtrl = ks[VK_LCONTROL];
        struct KbdRestoreGuard {
            bool active;
            BYTE savedC;
            BYTE savedLC;
            ~KbdRestoreGuard() {
                if (active) {
                    BYTE cur[256]{};
                    if (GetKeyboardState(cur) != 0) {
                        cur[VK_CONTROL] = savedC;
                        cur[VK_LCONTROL] = savedLC;
                        SetKeyboardState(cur);
                    }
                }
            }
        } guard{hadState, savedCtrl, savedLCtrl};
        ks[VK_CONTROL] = 0x80;
        ks[VK_LCONTROL] = 0x80;
        if (hadState) SetKeyboardState(ks);
        LRESULT res = SendMessageW(hw, WM_KEYDOWN, static_cast<WPARAM>(static_cast<unsigned char>(upperAlpha)), 1);
        (void)res;
        SendMessageW(hw, WM_KEYUP, static_cast<WPARAM>(static_cast<unsigned char>(upperAlpha)), 0xC0000001u);
        yield(4, 2);
        return true;
#elif defined(LAZCPP_LAB_HAS_XTEST)
        Display *dpy = XOpenDisplay(nullptr);
        if (!dpy) return false;
        KeyCode ctrlKc = XKeysymToKeycode(dpy, XK_Control_L);
        KeySym ks = static_cast<KeySym>(upperAlpha + ('a' - 'A'));
        KeyCode kc = XKeysymToKeycode(dpy, ks);
        if (ctrlKc == 0 || kc == 0) { XCloseDisplay(dpy); return false; }
        XTestFakeKeyEvent(dpy, ctrlKc, True, CurrentTime);
        XTestFakeKeyEvent(dpy, kc, True, CurrentTime);
        XTestFakeKeyEvent(dpy, kc, False, CurrentTime);
        XTestFakeKeyEvent(dpy, ctrlKc, False, CurrentTime);
        XFlush(dpy);
        XCloseDisplay(dpy);
        yield(6, 5);
        return true;
#else
        (void)upperAlpha;
        return false;
#endif
    }
};

} // namespace lab

#endif // LAZCPP_LAB_DRIVER_HPP
