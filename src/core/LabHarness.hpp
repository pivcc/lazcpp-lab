#ifndef LAZCPP_LAB_HARNESS_HPP
#define LAZCPP_LAB_HARNESS_HPP

#include "lazcpp.hpp"
#include "lazcpp_inspect.hpp"
#include "core/EventSpy.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#  include <psapi.h>
#elif defined(__APPLE__)
#  include <dirent.h>
#  include <mach/mach.h>
#else
#  include <dirent.h>
#endif

namespace lab {

enum class CaseStatus {
    Pass,
    Fail,
    XFail
};

struct ResourceSample {
    double rssMb = 0.0;
    int64_t gdi = -1;
    int64_t user = -1;
    int64_t fd = -1;
    int64_t callbacks = 0;
};

inline ResourceSample sampleResources() {
    ResourceSample s;
    s.callbacks = laz::Runtime::activeCallbackCount();
#ifdef _WIN32
    HANDLE proc = GetCurrentProcess();
    s.gdi = static_cast<int64_t>(GetGuiResources(proc, GR_GDIOBJECTS));
    s.user = static_cast<int64_t>(GetGuiResources(proc, GR_USEROBJECTS));
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(proc, &pmc, sizeof(pmc))) {
        s.rssMb = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
#elif defined(__APPLE__)
    mach_task_basic_info info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                  reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
        s.rssMb = static_cast<double>(info.resident_size) / (1024.0 * 1024.0);
    }
    if (DIR *d = opendir("/dev/fd")) {
        int64_t n = 0;
        while (readdir(d) != nullptr) ++n;
        closedir(d);
        s.fd = n;
    }
#else
    if (DIR *d = opendir("/proc/self/fd")) {
        int64_t n = 0;
        while (readdir(d) != nullptr) ++n;
        closedir(d);
        s.fd = n;
    }
    std::ifstream sf("/proc/self/status");
    std::string line;
    while (std::getline(sf, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            double kb = 0.0;
            if (iss >> kb) s.rssMb = kb / 1024.0;
            break;
        }
    }
#endif
    return s;
}

struct LabConfig {
    std::string filter = "*";
    int cycles = 20;
    std::string artifactsDir;
    std::string reportJsonPath;
    std::string junitXmlPath;
    std::string sourceDir;
};

struct CaseResult {
    std::string name;
    CaseStatus status = CaseStatus::Pass;
    double elapsedMs = 0.0;
    std::string message;
    std::string metrics;
};

struct FailSignal : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct XFailSignal : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline std::filesystem::path utf8Path(const std::string &u8) {
#if defined(__cpp_char8_t)
    return std::filesystem::path(std::u8string(u8.begin(), u8.end()));
#else
    return std::filesystem::u8path(u8);
#endif
}

inline std::string toUtf8(const std::filesystem::path &p) {
#if defined(__cpp_char8_t)
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
#else
    return p.u8string();
#endif
}

// RAII temporary directory (declare BEFORE Owned<Form> so forms/controls release locks first)
class TempDirGuard {
public:
    explicit TempDirGuard(const std::string &utf8DirName)
        : path_(std::filesystem::temp_directory_path() / utf8Path(utf8DirName)) {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
        std::filesystem::create_directories(path_, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempDirGuard(const TempDirGuard &) = delete;
    TempDirGuard &operator=(const TempDirGuard &) = delete;

    const std::filesystem::path &path() const noexcept { return path_; }
    std::filesystem::path child(const std::string &utf8Rel) const { return path_ / utf8Path(utf8Rel); }
    std::string utf8() const { return toUtf8(path_); }

private:
    std::filesystem::path path_;
};

// RAII guard resetting laz::Runtime::setExceptionHandler(nullptr) on scope exit
struct ExceptionHandlerGuard {
    explicit ExceptionHandlerGuard(std::function<void(const std::exception &)> fn) {
        laz::Runtime::setExceptionHandler(std::move(fn));
    }
    ~ExceptionHandlerGuard() {
        laz::Runtime::setExceptionHandler(nullptr);
    }
    ExceptionHandlerGuard(const ExceptionHandlerGuard &) = delete;
    ExceptionHandlerGuard &operator=(const ExceptionHandlerGuard &) = delete;
};

inline std::string sanitizeName(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out.push_back(c);
        } else {
            out.push_back('_');
        }
    }
    return out;
}

class TestContext {
public:
    TestContext(const std::string &caseName, const LabConfig &cfg, laz::Runtime &rt)
        : name_(caseName), cfg_(cfg), rt_(rt) {}

    const std::string &name() const noexcept { return name_; }
    const LabConfig &config() const noexcept { return cfg_; }
    laz::Runtime &runtime() noexcept { return rt_; }

    void attachForm(LazHandle form) noexcept { forensicForm_ = form; }
    void attachSpy(const EventSpy *spy) noexcept { forensicSpy_ = spy; }
    void clearForensics() noexcept { forensicForm_ = nullptr; forensicSpy_ = nullptr; }

    void noteMetric(const std::string &kv) {
        if (!metrics_.empty()) metrics_ += " | ";
        metrics_ += kv;
    }
    const std::string &metrics() const noexcept { return metrics_; }

    std::string artifactPath(const std::string &relFile) const {
        std::filesystem::path p = cfg_.artifactsDir.empty()
            ? (std::filesystem::temp_directory_path() / "lazcpp_lab_tmp" / relFile)
            : (std::filesystem::path(cfg_.artifactsDir) / relFile);
        std::error_code ec;
        if (!p.parent_path().empty()) std::filesystem::create_directories(p.parent_path(), ec);
        return p.string();
    }

    std::string formFixturePath(const std::string &fileName) const {
        return (std::filesystem::path(cfg_.sourceDir) / "forms" / fileName).string();
    }

    [[noreturn]] void fail(const std::string &msg) {
        dumpForensics(msg);
        throw FailSignal(msg);
    }

    [[noreturn]] void xfail(const std::string &reason) {
        throw XFailSignal(reason);
    }

    void check(bool cond, const std::string &msg) {
        if (!cond) fail(msg);
    }

private:
    void dumpForensics(const std::string &reason) {
        if (cfg_.artifactsDir.empty()) return;
        std::filesystem::path dir = std::filesystem::path(cfg_.artifactsDir) / "failures" / sanitizeName(name_);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        {
            std::ofstream rf(dir / "failure.txt", std::ios::trunc);
            rf << "Case: " << name_ << "\nReason: " << reason << "\n";
            if (!metrics_.empty()) rf << "Metrics: " << metrics_ << "\n";
        }
        if (forensicSpy_) {
            std::ofstream ef(dir / "events.log", std::ios::trunc);
            ef << forensicSpy_->dump();
        }
        if (forensicForm_) {
            try {
                laz::Form f(forensicForm_);
                auto rep = laz::inspect::checkLayout(f);
                std::ofstream tf(dir / "widget_tree.txt", std::ios::trunc);
                tf << rep.toText();
                if (f.visible()) {
                    laz::inspect::capturePng(f, (dir / "screen.png").string());
                }
            } catch (...) {
            }
        }
    }

    std::string name_;
    const LabConfig &cfg_;
    laz::Runtime &rt_;
    LazHandle forensicForm_ = nullptr;
    const EventSpy *forensicSpy_ = nullptr;
    std::string metrics_;
};

struct TestEntry {
    std::string name;
    std::function<void(TestContext &)> fn;
};

inline std::vector<TestEntry> &testRegistry() {
    static std::vector<TestEntry> reg;
    return reg;
}

struct TestRegistrar {
    TestRegistrar(const char *name, std::function<void(TestContext &)> fn) {
        testRegistry().push_back(TestEntry{name, std::move(fn)});
    }
};

inline bool globMatch(const std::string &pat, const std::string &str) {
    size_t p = 0, s = 0, star = std::string::npos, match = 0;
    while (s < str.size()) {
        if (p < pat.size() && (pat[p] == '?' || pat[p] == str[s])) {
            ++p; ++s;
        } else if (p < pat.size() && pat[p] == '*') {
            star = p++;
            match = s;
        } else if (star != std::string::npos) {
            p = star + 1;
            s = ++match;
        } else {
            return false;
        }
    }
    while (p < pat.size() && pat[p] == '*') ++p;
    return p == pat.size();
}

inline bool matchesFilterList(const std::string &filterList, const std::string &name) {
    if (filterList.empty() || filterList == "*" || filterList == "all") return true;
    std::istringstream iss(filterList);
    std::string tok;
    while (std::getline(iss, tok, ',')) {
        if (tok.empty()) continue;
        if (globMatch(tok, name) || globMatch(tok + "/*", name)) return true;
    }
    return false;
}

inline std::string jsonEscape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) out += ' ';
                else out.push_back(static_cast<char>(c));
                break;
        }
    }
    return out;
}

inline std::string xmlEscape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            case '\t':
            case '\n':
            case '\r': out.push_back(static_cast<char>(c)); break;
            default:
                if (c < 0x20) out.push_back(' ');
                else out.push_back(static_cast<char>(c));
                break;
        }
    }
    return out;
}

inline void writeJsonReport(const std::string &path, const std::string &version,
                            const std::vector<CaseResult> &results) {
    std::filesystem::path p(path);
    std::error_code ec;
    if (!p.parent_path().empty()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(path, std::ios::trunc);
    int pass = 0, fail = 0, xfail = 0;
    for (const auto &r : results) {
        if (r.status == CaseStatus::Pass) ++pass;
        else if (r.status == CaseStatus::Fail) ++fail;
        else ++xfail;
    }
    f << "{\n"
      << "  \"runtime\": \"" << jsonEscape(version) << "\",\n"
      << "  \"passed\": " << pass << ",\n"
      << "  \"failed\": " << fail << ",\n"
      << "  \"xfail\": " << xfail << ",\n"
      << "  \"cases\": [\n";
    for (size_t i = 0; i < results.size(); ++i) {
        const auto &r = results[i];
        const char *st = (r.status == CaseStatus::Pass) ? "PASS" :
                         (r.status == CaseStatus::Fail) ? "FAIL" : "XFAIL";
        f << "    {\"name\": \"" << jsonEscape(r.name)
          << "\", \"status\": \"" << st
          << "\", \"elapsed_ms\": " << r.elapsedMs
          << ", \"metrics\": \"" << jsonEscape(r.metrics)
          << "\", \"message\": \"" << jsonEscape(r.message) << "\"}"
          << (i + 1 < results.size() ? "," : "") << "\n";
    }
    f << "  ]\n}\n";
}

inline void writeJunitReport(const std::string &path, const std::vector<CaseResult> &results) {
    std::filesystem::path p(path);
    std::error_code ec;
    if (!p.parent_path().empty()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(path, std::ios::trunc);
    int fail = 0, xfail = 0;
    double totalSec = 0.0;
    for (const auto &r : results) {
        if (r.status == CaseStatus::Fail) ++fail;
        else if (r.status == CaseStatus::XFail) ++xfail;
        totalSec += r.elapsedMs / 1000.0;
    }
    f << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<testsuite name=\"lazcpp-lab\" tests=\"" << results.size()
      << "\" failures=\"" << fail << "\" skipped=\"" << xfail
      << "\" time=\"" << totalSec << "\">\n";
    for (const auto &r : results) {
        size_t sl = r.name.find('/');
        std::string cls = (sl != std::string::npos) ? r.name.substr(0, sl) : "lab";
        std::string tname = (sl != std::string::npos) ? r.name.substr(sl + 1) : r.name;
        f << "  <testcase classname=\"" << xmlEscape(cls)
          << "\" name=\"" << xmlEscape(tname)
          << "\" time=\"" << (r.elapsedMs / 1000.0) << "\">";
        if (r.status == CaseStatus::Fail) {
            f << "\n    <failure message=\"" << xmlEscape(r.message) << "\"/>\n  ";
        } else if (r.status == CaseStatus::XFail) {
            f << "\n    <skipped message=\"XFAIL: " << xmlEscape(r.message) << "\"/>\n  ";
        }
        f << "</testcase>\n";
    }
    f << "</testsuite>\n";
}

} // namespace lab

#define LAB_CONCAT_IMPL(a, b) a##b
#define LAB_CONCAT(a, b) LAB_CONCAT_IMPL(a, b)

#define LAB_TEST(caseName, ctxParam)                                                               \
    static void LAB_CONCAT(lab_test_fn_, __LINE__)(lab::TestContext &ctxParam);                    \
    static ::lab::TestRegistrar LAB_CONCAT(lab_test_reg_, __LINE__)(                               \
        caseName, &LAB_CONCAT(lab_test_fn_, __LINE__));                                            \
    static void LAB_CONCAT(lab_test_fn_, __LINE__)(lab::TestContext &ctxParam)

#define LAB_CHECK(ctx, cond, msg) (ctx).check(static_cast<bool>(cond), (msg))

#endif // LAZCPP_LAB_HARNESS_HPP
