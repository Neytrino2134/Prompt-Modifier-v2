#include "CanvasWidget.h"
#include "app/GlassAppearance.h"
#include "debug/IdleCpuProfiler.h"
#include <QApplication>
#include <QDir>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QThread>
#include <psapi.h>
#include <dxgi1_4.h>
#include <iostream>
#pragma comment(lib, "psapi.lib")

namespace UI {
namespace {
quint64 processCpu() {
    FILETIME c{}, e{}, k{}, u{};
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    return ((quint64(k.dwHighDateTime) << 32) | k.dwLowDateTime) +
           ((quint64(u.dwHighDateTime) << 32) | u.dwLowDateTime);
}
QJsonObject memory(ID3D11Device *device) {
    PROCESS_MEMORY_COUNTERS_EX process{};
    process.cb = sizeof(process);
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&process),
                         sizeof(process));
    QJsonObject result{{"working_set_mib", process.WorkingSetSize / 1048576.},
                       {"private_mib", process.PrivateUsage / 1048576.}};
    Rendering::ComPtr<IDXGIDevice> dxgi;
    Rendering::ComPtr<IDXGIAdapter> adapter;
    Rendering::ComPtr<IDXGIAdapter3> adapter3;
    if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) && SUCCEEDED(dxgi->GetAdapter(&adapter)) &&
        SUCCEEDED(adapter.As(&adapter3))) {
        DXGI_QUERY_VIDEO_MEMORY_INFO local{}, shared{};
        adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local);
        adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared);
        result["dxgi_local_mib"] = local.CurrentUsage / 1048576.;
        result["dxgi_nonlocal_mib"] = shared.CurrentUsage / 1048576.;
        result["dxgi_budget_mib"] = local.Budget / 1048576.;
    }
    return result;
}
struct Capture {
    QElapsedTimer clock, inputClock;
    quint64 cpuStart = 0;
    QString phase;
    QJsonArray frames, latencies, phases;
    int step = 0, sequence = 0, missing = 0;
    bool awaiting = false;
    double lastFrameAt = 0;
    QPointF pointer;
    QJsonObject manifest;
    int samples = 24;
    double recoveryMs = 0;
};
} // namespace
void CanvasWidget::startImageZoomProfile(const QString &output, const QString &directory, int count) {
    if (qApp->arguments().contains("--panel-crop-profile")) {
        startPanelCropProfile(output, directory);
        return;
    }
    using namespace Debug::IdleCpu;
    auto state = std::make_shared<Capture>();
    QStringList files;
    QJsonArray sources;
    if (qApp->arguments().contains("--long-interaction"))
        state->samples = 120;
    for (const auto &info : QDir(directory).entryInfoList(QDir::Files, QDir::Name)) {
        QImageReader reader(info.absoluteFilePath());
        if (!reader.canRead())
            continue;
        files.append(info.absoluteFilePath());
        const auto size = reader.size();
        sources.append(QJsonObject{{"name", info.fileName()},
                                   {"bytes", double(info.size())},
                                   {"width", size.width()},
                                   {"height", size.height()}});
    }
    if (files.isEmpty()) {
        qApp->exit(2);
        return;
    }
    QStringList selected;
    for (int i = 0; i < count; ++i)
        selected.append(files[i % files.size()]);
    state->manifest = {{"directory", directory},
                       {"source_files", sources},
                       {"nodes", count},
                       {"unique_sources", std::min(count, int(files.size()))}};
    GlassAppearance::shimmerEnabled = false;
    window()->resize(1600, 1000);
    auto begin = [state](const QString &phase) {
        active = false;
        measurements.clear();
        counters.clear();
        state->frames = {};
        state->latencies = {};
        state->missing = 0;
        state->phase = phase;
        state->cpuStart = processCpu();
        state->clock.restart();
        state->lastFrameAt = 0;
        state->recoveryMs = 0;
        active = true;
        std::cout << "PROFILE BEGIN " << phase.toStdString() << std::endl;
    };
    auto finish = [this, state] {
        active = false;
        QJsonArray functions;
        for (auto it = measurements.cbegin(); it != measurements.cend(); ++it)
            functions.append(QJsonObject{{"function", it.key()},
                                         {"calls", double(it->calls)},
                                         {"cpu_ms", it->cpu / 10000.},
                                         {"exclusive_cpu_ms", it->exclusiveCpu / 10000.},
                                         {"wall_ms", it->wall / 1000000.}});
        QJsonObject counts;
        for (auto it = counters.cbegin(); it != counters.cend(); ++it)
            counts[it.key()] = double(it.value());
        state->phases.append(QJsonObject{{"phase", state->phase},
                                         {"duration_ms", state->clock.nsecsElapsed() / 1000000.},
                                         {"process_cpu_ms", (processCpu() - state->cpuStart) / 10000.},
                                         {"functions", functions},
                                         {"counters", counts},
                                         {"frames", state->frames},
                                         {"input_to_present_ms", state->latencies},
                                         {"inputs_without_frame", state->missing},
                                         {"memory", memory(m_d3dDevice->getDevice())},
                                         {"texture_mib", m_textureManager->getTotalVRAMMegabytes()},
                                         {"textures", int(m_textureManager->getLoadedTextureCount())},
                                         {"pending_decodes", double(m_imageLoader.getPendingCount())},
                                         {"ready_uploads", m_imageLoader.hasReadyImages()},
                                         {"recovery_after_last_input_ms", state->recoveryMs}});
        std::cout << "PROFILE END " << state->phase.toStdString() << " frames=" << state->frames.size()
                  << " missing=" << state->missing << std::endl;
    };
    auto write = [this, state, output] {
        frameObserver = {};
        active = false;
        state->manifest["phases"] = state->phases;
        state->manifest["logical_processors"] = int(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
        state->manifest["viewport"] = QJsonArray{width(), height()};
        QFile file(output);
        if (!file.open(QIODevice::WriteOnly)) {
            qApp->exit(3);
            return;
        }
        file.write(QJsonDocument(state->manifest).toJson());
        file.close();
        bool responsive = true;
        for (const auto &value : state->phases) {
            const auto phase = value.toObject();
            if (phase["phase"] == "pan" && phase["inputs_without_frame"].toInt() != 0)
                responsive = false;
            if (phase["phase"] == "idle" && !phase["frames"].toArray().isEmpty())
                responsive = false;
        }
        std::cout << "IMAGE ZOOM REPORT " << output.toStdString() << std::endl;
        qApp->exit(qApp->arguments().contains("--assert-responsive") && !responsive ? 4 : 0);
    };
    auto next = std::make_shared<std::function<void()>>();
    *next = [this, state, next, begin, finish, write] {
        if (state->phase == "idle") {
            QTimer::singleShot(3000, this, [finish, write] {
                finish();
                write();
            });
            return;
        }
        if (state->step >= state->samples) {
            const auto completed = state->phase;
            if (completed == "pan") {
                QMouseEvent event(QEvent::MouseButtonRelease, state->pointer,
                                  mapToGlobal(state->pointer.toPoint()), Qt::MiddleButton, Qt::NoButton,
                                  Qt::NoModifier);
                QApplication::sendEvent(this, &event);
            }
            auto recovery = std::make_shared<QElapsedTimer>();
            recovery->start();
            auto settled = std::make_shared<std::function<void()>>();
            *settled = [this, state, next, begin, finish, completed, recovery, settled] {
                if (m_imageLoader.getPendingCount() != 0 || m_imageLoader.hasReadyImages() ||
                    m_imageRenderer->getNodeUiRenderer().hasDeferredWork() || m_renderTimer.isActive()) {
                    QTimer::singleShot(10, this, *settled);
                    return;
                }
                state->recoveryMs = recovery->nsecsElapsed() / 1000000.;
                QTimer::singleShot(500, this, [this, state, next, begin, finish, completed] {
                    finish();
                    state->step = 0;
                    if (completed == "pan")
                        begin("zoom_in");
                    else if (completed == "zoom_in")
                        begin("zoom_out");
                    else
                        begin("idle");
                    (*next)();
                });
            };
            (*settled)();
            return;
        }
        state->awaiting = true;
        const int token = ++state->sequence;
        state->inputClock.restart();
        if (state->phase == "pan") {
            state->pointer += QPointF(state->step % 2 ? -8 : 8, 0);
            QMouseEvent event(QEvent::MouseMove, state->pointer, mapToGlobal(state->pointer.toPoint()),
                              Qt::NoButton, Qt::MiddleButton, Qt::NoModifier);
            QApplication::sendEvent(this, &event);
        } else {
            QWheelEvent event(state->pointer, mapToGlobal(state->pointer.toPoint()), QPoint(),
                              QPoint(0, state->phase == "zoom_in" ? 120 : -120), Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(this, &event);
        }
        QTimer::singleShot(250, this, [this, state, next, token] {
            if (!state->awaiting || state->sequence != token)
                return;
            state->awaiting = false;
            ++state->missing;
            ++state->step;
            QTimer::singleShot(0, this, *next);
        });
    };
    frameObserver = [this, state, next](double milliseconds) {
        state->lastFrameAt = state->clock.nsecsElapsed() / 1000000.;
        auto row = memory(m_d3dDevice->getDevice());
        row["ms"] = milliseconds;
        row["zoom"] = m_camera.getZoom();
        row["at_ms"] = state->lastFrameAt;
        row["displayed_fps"] = m_currentFps;
        row["visible"] = int(m_imageRenderer->getStats().visibleEntities);
        row["culled"] = int(m_scene.getTotalEntityCount()) - int(m_imageRenderer->getStats().visibleEntities);
        row["texture_mib"] = m_textureManager->getTotalVRAMMegabytes();
        row["textures"] = int(m_textureManager->getLoadedTextureCount());
        state->frames.append(row);
        if (milliseconds > 100)
            std::cout << "SLOW FRAME " << state->phase.toStdString() << " " << milliseconds
                      << "ms visible=" << row["visible"].toInt() << std::endl;
        if (state->awaiting) {
            state->latencies.append(state->inputClock.nsecsElapsed() / 1000000.);
            state->awaiting = false;
            ++state->step;
            QTimer::singleShot(0, this, *next);
        }
    };
    QTimer::singleShot(3000, this, [this, state, selected, begin, finish, next] {
        finishInNodeTextEdit();
        m_scene.clear();
        m_textureManager->clear();
        m_imageRenderer->getNodeUiRenderer().clearCache();
        begin("import_overview");
        importImageFiles(selected, {0, 0});
        m_scene.clearSelection();
        m_camera.frameRect(m_scene.computeTotalBounds(), width(), height());
        update();
        auto poll = std::make_shared<std::function<void()>>();
        *poll = [this, state, begin, finish, next, poll] {
            const double now = state->clock.nsecsElapsed() / 1000000.;
            if (m_imageLoader.getPendingCount() != 0 || now - state->lastFrameAt < 500) {
                QTimer::singleShot(50, this, *poll);
                return;
            }
            finish();
            begin("pan");
            state->step = 0;
            const auto &entity = m_scene.getAllEntities().begin()->second;
            const auto &b = entity->getBounds();
            const auto pos = m_camera.worldToScreen(b.x + b.width / 2, b.y + b.height / 2, width(), height());
            state->pointer = QPointF(pos.x, pos.y);
            QMouseEvent event(QEvent::MouseButtonPress, state->pointer, mapToGlobal(state->pointer.toPoint()),
                              Qt::MiddleButton, Qt::MiddleButton, Qt::NoModifier);
            QApplication::sendEvent(this, &event);
            (*next)();
        };
        QTimer::singleShot(50, this, *poll);
    });
}
} // namespace UI
