#pragma once
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QElapsedTimer>
#include <QApplication>
#include <windows.h>
#include <functional>

namespace Debug::IdleCpu {
struct Measurement {
    quint64 calls = 0;
    qint64 cpu = 0, exclusiveCpu = 0, wall = 0;
};
inline bool active = false;
inline QMap<QString, Measurement> measurements;
inline QMap<QString, quint64> counters;
inline std::function<void(double)> frameObserver;
inline void add(const QString &name, quint64 value) {
    if (active)
        counters[name] += value;
}
inline quint64 threadCpu() {
    FILETIME creation{}, exit{}, kernel{}, user{};
    GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user);
    const auto ticks = [](FILETIME t) { return (quint64(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return ticks(kernel) + ticks(user);
}
class Scope {
  public:
    explicit Scope(const QString &name) : m_name(name), m_enabled(active) {
        if (m_enabled) {
            m_parent = current;
            current = this;
            m_cpu = threadCpu();
            m_clock.start();
        }
    }
    ~Scope() {
        if (!m_enabled)
            return;
        const qint64 cpu = qint64(threadCpu() - m_cpu);
        auto &result = measurements[m_name];
        ++result.calls;
        result.cpu += cpu;
        result.exclusiveCpu += cpu - m_childrenCpu;
        result.wall += m_clock.nsecsElapsed();
        current = m_parent;
        if (m_parent)
            m_parent->m_childrenCpu += cpu;
    }

  private:
    inline static thread_local Scope *current = nullptr;
    QString m_name;
    bool m_enabled;
    quint64 m_cpu = 0;
    qint64 m_childrenCpu = 0;
    QElapsedTimer m_clock;
    Scope *m_parent = nullptr;
};
inline void count(const QString &name) {
    if (active)
        ++counters[name];
}
// The runner samples process/thread CPU independently of the scoped function counters.
int runProfile(QApplication &app, const QString &output, int seconds);
} // namespace Debug::IdleCpu
#define PM_CPU_SCOPE(name) Debug::IdleCpu::Scope pmCpuScope(QStringLiteral(name))
