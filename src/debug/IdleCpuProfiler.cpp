#include "IdleCpuProfiler.h"
#include "app/Application.h"
#include "app/GlassSurfaceEffect.h"
#include "canvas/CanvasWidget.h"
#include <QAbstractEventDispatcher>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <tlhelp32.h>
#include <iostream>
#include <QThread>

namespace Debug::IdleCpu {
namespace {
quint64 ticks(FILETIME t) { return (quint64(t.dwHighDateTime) << 32) | t.dwLowDateTime; }
quint64 cpu(HANDLE handle, bool process = false) {
    FILETIME creation{}, exit{}, kernel{}, user{};
    const auto ok = process ? GetProcessTimes(handle, &creation, &exit, &kernel, &user)
                            : GetThreadTimes(handle, &creation, &exit, &kernel, &user);
    return ok ? ticks(kernel) + ticks(user) : 0;
}
struct Thread {
    HANDLE handle = nullptr;
    quint64 start = 0;
    QString name;
};
struct Runner : QObject {
    QApplication &app;
    UI::CanvasWidget *canvas;
    QString output;
    int seconds, index = 0;
    QMap<DWORD, Thread> threads;
    QJsonArray scenarios;
    QElapsedTimer clock;
    quint64 processStart = 0;
    QJsonObject verification;
    QImage beforeInteraction;
    Runner(QApplication &application, UI::CanvasWidget *widget, QString path, int duration)
        : QObject(&application), app(application), canvas(widget), output(std::move(path)),
          seconds(duration) {}
    ~Runner() {
        for (const auto &thread : threads)
            CloseHandle(thread.handle);
    }
    void snapshot(bool beginning) {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        if (Thread32First(snapshot, &entry))
            do {
                if (entry.th32OwnerProcessID != GetCurrentProcessId() || threads.contains(entry.th32ThreadID))
                    continue;
                HANDLE handle = OpenThread(THREAD_QUERY_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION, FALSE,
                                           entry.th32ThreadID);
                if (!handle)
                    continue;
                PWSTR description = nullptr;
                QString name;
                if (SUCCEEDED(GetThreadDescription(handle, &description)) && description) {
                    name = QString::fromWCharArray(description);
                    LocalFree(description);
                }
                if (entry.th32ThreadID == GetCurrentThreadId())
                    name = "GUI / Qt / D3D11";
                using QueryThread = LONG(WINAPI *)(HANDLE, ULONG, PVOID, ULONG, PULONG);
                auto query = reinterpret_cast<QueryThread>(
                    GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
                void *address = nullptr;
                HMODULE module = nullptr;
                if (query && query(handle, 9, &address, sizeof(address), nullptr) >= 0 &&
                    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       reinterpret_cast<LPCWSTR>(address), &module)) {
                    wchar_t path[MAX_PATH]{};
                    GetModuleFileNameW(module, path, MAX_PATH);
                    name += QString(" [%1+0x%2]")
                                .arg(QFileInfo(QString::fromWCharArray(path)).fileName())
                                .arg(quintptr(address) - quintptr(module), 0, 16);
                }
                threads[entry.th32ThreadID] = {handle, beginning ? cpu(handle) : 0, name};
            } while (Thread32Next(snapshot, &entry));
        CloseHandle(snapshot);
    }
    void prepare() {
        canvas->finishInNodeTextEdit();
        canvas->getScene().clear();
        if (index == 1) {
            canvas->spawnNode(Canvas::NodeKind::TextInput, {-620, -200});
            canvas->spawnNode(Canvas::NodeKind::ImageInput, {-80, -200});
        }
        canvas->update();
        QTimer::singleShot(15000, this, [this] { begin(); });
    }
    void begin() {
        for (const auto &thread : threads)
            CloseHandle(thread.handle);
        threads.clear();
        snapshot(true);
        measurements.clear();
        counters.clear();
        processStart = cpu(GetCurrentProcess(), true);
        clock.start();
        active = true;
        std::cout << "Idle CPU capture " << index << " started (" << seconds << " seconds)" << std::endl;
        QTimer::singleShot(seconds * 1000, this, [this] { finish(); });
    }
    void finish() {
        active = false;
        const double elapsed = clock.nsecsElapsed() / 1000000.;
        const double cpuMs = (cpu(GetCurrentProcess(), true) - processStart) / 10000.;
        // Freeze existing thread counters before report construction/module lookup:
        // otherwise the GUI row also charges JSON/diagnostic work after the capture.
        QMap<DWORD, quint64> threadEnd;
        for (auto it = threads.cbegin(); it != threads.cend(); ++it)
            threadEnd[it.key()] = cpu(it->handle);
        snapshot(false);
        QJsonArray functionRows, threadRows;
        QJsonObject counts;
        for (auto it = measurements.cbegin(); it != measurements.cend(); ++it)
            functionRows.append(QJsonObject{{"function", it.key()},
                                            {"calls", double(it->calls)},
                                            {"cpu_inclusive_ms", it->cpu / 10000.},
                                            {"cpu_exclusive_ms", it->exclusiveCpu / 10000.},
                                            {"wall_inclusive_ms", it->wall / 1000000.}});
        for (auto it = threads.cbegin(); it != threads.cend(); ++it) {
            const double ms = (threadEnd.value(it.key(), cpu(it->handle)) - it->start) / 10000.;
            threadRows.append(QJsonObject{{"id", double(it.key())},
                                          {"name", it->name},
                                          {"cpu_ms", ms},
                                          {"one_core_percent", 100 * ms / elapsed}});
        }
        for (auto it = counters.cbegin(); it != counters.cend(); ++it)
            counts[it.key()] = double(it.value());
        scenarios.append(QJsonObject{
            {"scenario", index ? "two_stationary_nodes" : "empty_canvas"},
            {"elapsed_ms", elapsed},
            {"process_cpu_ms", cpuMs},
            {"one_core_percent", 100 * cpuMs / elapsed},
            {"machine_percent", 100 * cpuMs / elapsed / GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)},
            {"counters", counts},
            {"functions", functionRows},
            {"threads", threadRows}});
        if (++index < 2) {
            prepare();
            return;
        }
        if (app.arguments().contains("--verify-idle-render")) {
            beforeInteraction = canvas->captureGpuFrame();
            counters.clear();
            measurements.clear();
            active = true;
            canvas->getCamera().pan(80, 0);
            for (int i = 0; i < 100; ++i)
                canvas->update();
            QTimer::singleShot(200, this, [this] {
                const auto frames = counters.value("presented_frames");
                active = false;
                const auto after = canvas->captureGpuFrame();
                const bool responsive = frames > 0 && frames < 10 && !beforeInteraction.isNull() &&
                                        !after.isNull() && beforeInteraction != after;
                verification = {{"coalesced_100_invalidations_frames", double(frames)},
                                {"camera_change_presented", responsive}};
                QTimer::singleShot(1000, this, [this] {
                    counters.clear();
                    measurements.clear();
                    active = true;
                    QTimer::singleShot(1000, this, [this] {
                        active = false;
                        const auto frames = counters.value("presented_frames");
                        verification["frames_after_return_to_idle"] = double(frames);
                        verification["passed"] =
                            verification["camera_change_presented"].toBool() && frames == 0;
                        writeReport();
                    });
                });
            });
            return;
        }
        writeReport();
    }
    void writeReport() {
        QJsonObject report{
            {"logical_processors", int(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS))},
            {"viewport_width", canvas->width()},
            {"viewport_height", canvas->height()},
            {"warmup_seconds", 15},
            {"glass_shimmer", false},
            {"scenarios", scenarios},
            {"autosave_interval_minutes", 60},
            {"event_render_verification", verification},
            {"method", "Windows GetProcessTimes/GetThreadTimes, nested GUI function scopes; CPU times are "
                       "scheduler-quantized. Wall time includes GPU/vsync waits. Independent thread totals "
                       "include driver CPU. Mouse events invalidate the requested no-input condition."}};
        QFile file(output);
        if (!file.open(QIODevice::WriteOnly)) {
            app.exit(3);
            return;
        }
        file.write(QJsonDocument(report).toJson());
        file.close();
        std::cout << "Idle CPU report: " << output.toStdString() << std::endl;
        app.exit(verification.contains("passed") && !verification["passed"].toBool() ? 4 : 0);
    }
};
} // namespace
int runProfile(QApplication &app, const QString &output, int seconds) {
    auto *window = static_cast<App::Application &>(app).mainWindow();
    auto *canvas = window->findChild<UI::CanvasWidget *>();
    if (!canvas || !canvas->rendererReady())
        return 2;
    UI::GlassAppearance::shimmerEnabled = false;
    window->resize(1600, 1000);
    auto *runner = new Runner(app, canvas, output, std::max(1, seconds));
    auto *dispatcher = QAbstractEventDispatcher::instance();
    QObject::connect(dispatcher, &QAbstractEventDispatcher::awake, runner,
                     [] { count("event_dispatcher_awake"); });
    QObject::connect(dispatcher, &QAbstractEventDispatcher::aboutToBlock, runner,
                     [] { count("event_dispatcher_about_to_block"); });
    runner->prepare();
    return app.exec();
}
} // namespace Debug::IdleCpu
