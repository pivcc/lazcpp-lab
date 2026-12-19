#ifndef LAZCPP_LAB_ABI_COVERAGE_HPP
#define LAZCPP_LAB_ABI_COVERAGE_HPP

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>

namespace lab {
namespace cov {

class Registry {
public:
    static Registry &instance() {
        static Registry inst;
        return inst;
    }

    void markPos(const char *sym) {
        if (!sym || !*sym) return;
        std::lock_guard<std::mutex> lk(mu_);
        pos_.insert(sym);
    }

    void markNeg(const char *sym) {
        if (!sym || !*sym) return;
        std::lock_guard<std::mutex> lk(mu_);
        neg_.insert(sym);
    }

    void markMethod(const char *clsMethod) {
        if (!clsMethod || !*clsMethod) return;
        std::lock_guard<std::mutex> lk(mu_);
        methods_.insert(clsMethod);
    }

    void flushToEnvDir(const char *tag) const {
        const char *dirEnv = std::getenv("LAZCPP_LAB_COV_DIR");
        if (!dirEnv || !*dirEnv) return;
        std::filesystem::path dir = std::filesystem::u8path(dirEnv);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        flushToPath(dir / (std::string(tag ? tag : "lab") + ".cov.json"));
    }

    void flushToFile(const std::string &path) const {
        flushToPath(std::filesystem::u8path(path));
    }

    void flushToPath(const std::filesystem::path &path) const {
        std::lock_guard<std::mutex> lk(mu_);
        std::ofstream ofs(path, std::ios::trunc);
        if (!ofs) return;
        auto escapeJson = [](const std::string &in) {
            std::string out;
            out.reserve(in.size() + 4);
            for (unsigned char ch : in) {
                switch (ch) {
                    case '"': out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    default:
                        if (ch >= 0x20) out.push_back(static_cast<char>(ch));
                        break;
                }
            }
            return out;
        };
        auto writeSet = [&](const char *key, const std::set<std::string> &s, bool comma) {
            ofs << "  \"" << key << "\": [";
            bool first = true;
            for (const auto &v : s) {
                if (!first) ofs << ", ";
                ofs << "\"" << escapeJson(v) << "\"";
                first = false;
            }
            ofs << "]" << (comma ? "," : "") << "\n";
        };
        ofs << "{\n";
        writeSet("pos", pos_, true);
        writeSet("neg", neg_, true);
        writeSet("methods", methods_, false);
        ofs << "}\n";
    }

private:
    mutable std::mutex mu_;
    std::set<std::string> pos_;
    std::set<std::string> neg_;
    std::set<std::string> methods_;
};

} // namespace cov
} // namespace lab

#define LAB_COVER_POS(sym) ::lab::cov::Registry::instance().markPos(sym)
#define LAB_COVER_NEG(sym) ::lab::cov::Registry::instance().markNeg(sym)
#define LAB_COVER_METHOD(name) ::lab::cov::Registry::instance().markMethod(name)

#endif // LAZCPP_LAB_ABI_COVERAGE_HPP
