#pragma once
#include <QDateTime>
#include <QTimer>
#include <functional>
#include <map>
#include <vector>
#include <algorithm>
#include <cstdint>

namespace Rendering {

class ToggleAnimationManager {
public:
    static ToggleAnimationManager& instance() {
        static ToggleAnimationManager mgr;
        return mgr;
    }

    struct AnimState {
        float startProgress{0.0f};
        float targetProgress{0.0f};
        qint64 startTimeMs{0};
        int durationMs{160};
        std::function<void()> onUpdate;
    };

    float progress(uint64_t nodeId, int toggleId, bool currentState) {
        auto key = std::make_pair(nodeId, toggleId);
        auto it = m_activeAnims.find(key);
        if (it == m_activeAnims.end()) {
            return currentState ? 1.0f : 0.0f;
        }

        qint64 now = QDateTime::currentMSecsSinceEpoch();
        qint64 elapsed = now - it->second.startTimeMs;
        if (elapsed >= it->second.durationMs) {
            float finalVal = it->second.targetProgress;
            // tick() owns cleanup and the final repaint callback.
            return finalVal;
        }

        float t = static_cast<float>(elapsed) / static_cast<float>(it->second.durationMs);
        float eased = t * t * (3.0f - 2.0f * t); // smooth cubic in-out
        float current = it->second.startProgress + (it->second.targetProgress - it->second.startProgress) * eased;
        return std::clamp(current, 0.0f, 1.0f);
    }

    void animate(uint64_t nodeId, int toggleId, bool newState, std::function<void()> onUpdate) {
        auto key = std::make_pair(nodeId, toggleId);
        float start = newState ? 0.0f : 1.0f;
        auto it = m_activeAnims.find(key);
        if (it != m_activeAnims.end()) {
            start = progress(nodeId, toggleId, !newState);
        }

        AnimState anim;
        anim.startProgress = start;
        anim.targetProgress = newState ? 1.0f : 0.0f;
        anim.startTimeMs = QDateTime::currentMSecsSinceEpoch();
        anim.durationMs = 160;
        anim.onUpdate = std::move(onUpdate);
        m_activeAnims[key] = anim;

        startTimerIfNeeded();
    }
    bool isAnimating(uint64_t nodeId) const {
        auto it=m_activeAnims.lower_bound({nodeId,0});
        return it!=m_activeAnims.end()&&it->first.first==nodeId;
    }

private:
    ToggleAnimationManager() {
        m_timer.setInterval(16);
        m_timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&m_timer, &QTimer::timeout, [this]() {
            tick();
        });
    }

    void startTimerIfNeeded() {
        if (!m_activeAnims.empty() && !m_timer.isActive()) {
            m_timer.start();
        }
    }

    void tick() {
        if (m_activeAnims.empty()) {
            m_timer.stop();
            return;
        }

        qint64 now = QDateTime::currentMSecsSinceEpoch();
        std::vector<std::function<void()>> callbacks;
        std::vector<std::pair<uint64_t, int>> finished;

        for (auto& [key, anim] : m_activeAnims) {
            if (anim.onUpdate) {
                callbacks.push_back(anim.onUpdate);
            }
            if (now - anim.startTimeMs >= anim.durationMs) {
                finished.push_back(key);
            }
        }

        for (const auto& k : finished) {
            m_activeAnims.erase(k);
        }

        for (const auto& cb : callbacks) {
            cb();
        }

        if (m_activeAnims.empty()) {
            m_timer.stop();
        }
    }

    QTimer m_timer;
    std::map<std::pair<uint64_t, int>, AnimState> m_activeAnims;
};

} // namespace Rendering
