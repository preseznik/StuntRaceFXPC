#pragma once

#include <algorithm>
#include <cstdint>

namespace srf {

class LapTimer {
public:
    void start(std::uint64_t ticks) { start_=ticks; }
    void finish(std::uint64_t ticks) {
        last_=elapsed(ticks);
        best_=completed_?std::min(best_,last_):last_;
        start(ticks);
        ++completed_;
    }
    std::uint64_t elapsed(std::uint64_t ticks) const { return ticks-start_; }
    std::uint64_t last() const { return last_; }
    std::uint64_t best() const { return best_; }
    unsigned completed() const { return completed_; }

private:
    std::uint64_t start_{},last_{},best_{};
    unsigned completed_{};
};

}
