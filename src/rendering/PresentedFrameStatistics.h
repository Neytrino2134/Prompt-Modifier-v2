#pragma once
#include <algorithm>
#include <cstdint>

namespace Rendering {
// Monotonic timestamps of successful, non-occluded Present calls. No refresh-rate clamp.
class PresentedFrameStatistics {
public:
    void reset(std::int64_t now) { start = previous = now; count = 0; worst = 0; }
    bool record(std::int64_t now, bool presented = true) {
        if (now <= previous) return false;
        if (presented) worst = std::max(worst, float(now-previous) / 1000000.0f);
        previous = now;
        if (presented) ++count;
        const auto elapsed = now-start;
        if (elapsed < 500000000) return false;
        fps = float(double(count)*1000000000.0/double(elapsed));
        averageMs = count ? float(double(elapsed)/double(count)/1000000.0) : 0;
        worstMs = worst;
        start = now; count = 0; worst = 0;
        return true;
    }
    float fps{0}, averageMs{0}, worstMs{0};
private:
    std::int64_t start{0}, previous{0};
    unsigned count{0};
    float worst{0};
};
}
