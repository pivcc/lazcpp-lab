#ifndef LAZCPP_LAB_EVENT_SPY_HPP
#define LAZCPP_LAB_EVENT_SPY_HPP

#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace lab {

// Lightweight Qt QSignalSpy-inspired timeline recorder for asserting exact event
// ordering, counts, and idempotency across callbacks.
class EventSpy {
public:
    void record(const std::string &eventTag) {
        std::lock_guard<std::mutex> lk(mu_);
        events_.push_back(eventTag);
    }

    void clear() {
        std::lock_guard<std::mutex> lk(mu_);
        events_.clear();
    }

    size_t size() const {
        std::lock_guard<std::mutex> lk(mu_);
        return events_.size();
    }

    size_t count(const std::string &eventTag) const {
        std::lock_guard<std::mutex> lk(mu_);
        size_t n = 0;
        for (const auto &e : events_) {
            if (e == eventTag) ++n;
        }
        return n;
    }

    bool contains(const std::string &eventTag) const {
        return count(eventTag) > 0;
    }

    // Returns true if `expected` appears in order as a subsequence of recorded events.
    bool hasSubsequence(const std::vector<std::string> &expected) const {
        std::lock_guard<std::mutex> lk(mu_);
        size_t idx = 0;
        for (const auto &e : events_) {
            if (idx < expected.size() && e == expected[idx]) {
                ++idx;
            }
        }
        return idx == expected.size();
    }

    // Returns true if recorded events match `expected` verbatim.
    bool equals(const std::vector<std::string> &expected) const {
        std::lock_guard<std::mutex> lk(mu_);
        return events_ == expected;
    }

    std::vector<std::string> snapshot() const {
        std::lock_guard<std::mutex> lk(mu_);
        return events_;
    }

    std::string dump() const {
        std::lock_guard<std::mutex> lk(mu_);
        std::ostringstream oss;
        for (size_t i = 0; i < events_.size(); ++i) {
            oss << "[" << i << "] " << events_[i] << "\n";
        }
        return oss.str();
    }

private:
    mutable std::mutex mu_;
    std::vector<std::string> events_;
};

} // namespace lab

#endif // LAZCPP_LAB_EVENT_SPY_HPP
