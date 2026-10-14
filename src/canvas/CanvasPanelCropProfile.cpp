#include "CanvasWidget.h"
#include "NodeFactory.h"
#include "ImageInputPreviewGeometry.h"
#include "app/GlassAppearance.h"
#include "debug/IdleCpuProfiler.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMouseEvent>
#include <iostream>

namespace UI {
namespace {
quint64 cpuTicks() {
    FILETIME c{}, e{}, k{}, u{};
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    return ((quint64(k.dwHighDateTime) << 32) | k.dwLowDateTime) +
           ((quint64(u.dwHighDateTime) << 32) | u.dwLowDateTime);
}
struct InteractionCapture {
    QElapsedTimer clock, input;
    quint64 cpu{};
    QJsonArray phases, frames, latencies;
    int phase = -1, step = 0, token = 0, missing = 0;
    bool awaiting = false;
    QPointF anchor, pointer;
    QString path;
    QSize size;
    QByteArray backdropHash;
    std::shared_ptr<Canvas::NodeEntity> node;
};
} // namespace
void CanvasWidget::startPanelCropProfile(const QString &output, const QString &directory) {
    using namespace Debug::IdleCpu;
    auto state = std::make_shared<InteractionCapture>();
    auto backdropHash = [this] {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        for (const auto &effect : m_glassSurfaces)
            if (effect && effect->widget && effect->widget->isVisible()) {
                const auto &image = effect->backdropImage();
                hash.addData(
                    QByteArrayView(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()));
            }
        return hash.result();
    };
    for (const auto &file : QDir(directory).entryInfoList(QDir::Files, QDir::Name)) {
        QImageReader reader(file.absoluteFilePath());
        auto size = reader.size();
        if (reader.canRead() && size.width() >= 1400 && size.width() <= 2200 && size.height() >= 1000 &&
            size.height() <= 2200) {
            state->path = file.absoluteFilePath();
            state->size = size;
            break;
        }
    }
    if (state->path.isEmpty()) {
        QTimer::singleShot(0, qApp, [] { qApp->exit(2); });
        return;
    }
    window()->resize(1600, 1000);
    const QStringList names{"idle_off",   "shimmer_on", "single_crop",  "multiple_frames", "multiple_grid",
                            "batch_crop", "batch_grid", "grid_divider", "idle_after"};
    auto send = [this](QEvent::Type type, const QPointF &point) {
        QMouseEvent event(type, point, mapToGlobal(point.toPoint()),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(this, &event);
    };
    auto begin = std::make_shared<std::function<void()>>();
    auto step = std::make_shared<std::function<void()>>();
    auto finish = std::make_shared<std::function<void()>>();
    *finish = [this, state, output, names, send, begin, backdropHash] {
        active = false;
        QJsonArray functions;
        QJsonObject counts;
        for (auto it = measurements.cbegin(); it != measurements.cend(); ++it)
            functions.append(QJsonObject{{"function", it.key()},
                                         {"calls", double(it->calls)},
                                         {"cpu_ms", it->cpu / 10000.},
                                         {"exclusive_cpu_ms", it->exclusiveCpu / 10000.},
                                         {"wall_ms", it->wall / 1000000.}});
        for (auto it = counters.cbegin(); it != counters.cend(); ++it)
            counts[it.key()] = double(it.value());
        state->phases.append(QJsonObject{
            {"phase", names[state->phase]},
            {"duration_ms", state->clock.nsecsElapsed() / 1000000.},
            {"process_cpu_ms", (cpuTicks() - state->cpu) / 10000.},
            {"functions", functions},
            {"counters", counts},
            {"frames", state->frames},
            {"input_to_present_ms", state->latencies},
            {"missing", state->missing},
            {"crop", QJsonArray{state->node->getCropX(), state->node->getCropY(), state->node->getCropW(),
                                state->node->getCropH()}},
            {"drag_active", m_draggingCropNodeId != 0},
            {"drag_handle", m_draggingCropHandle},
            {"raster_scale", m_imageRenderer->getNodeUiRenderer().rasterScale(state->node->getId())}});
        if (state->phase == 1) {
            auto row = state->phases.last().toObject();
            row["background_changed"] = state->backdropHash != backdropHash();
            state->phases.replace(state->phases.size() - 1, row);
        }
        if (qApp->arguments().contains("--capture-profile-frame") && state->phase >= 2 && state->phase <= 7)
            captureGpuFrame().save(QFileInfo(output).absolutePath() + "/" + names[state->phase] + ".png");
        if (state->phase >= 2 && state->phase <= 7)
            send(QEvent::MouseButtonRelease, state->pointer);
        std::cout << "PROFILE " << names[state->phase].toStdString() << " frames=" << state->frames.size()
                  << std::endl;
        if (++state->phase == names.size()) {
            frameObserver = {};
            QFile file(output);
            if (!file.open(QIODevice::WriteOnly)) {
                qApp->exit(3);
                return;
            }
            file.write(
                QJsonDocument(
                    QJsonObject{{"phases", state->phases},
                                {"source", state->path},
                                {"source_size", QJsonArray{state->size.width(), state->size.height()}},
                                {"logical_processors", int(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS))}})
                    .toJson());
            file.close();
            bool valid = true;
            for (const auto &value : state->phases) {
                const auto phase = value.toObject();
                const auto name = phase["phase"].toString();
                if (name == "shimmer_on")
                    valid &= !phase["frames"].toArray().isEmpty() &&
                             phase["counters"].toObject()["glass_completed_readbacks"].toInt() >
                                 phase["frames"].toArray().size() * .8 &&
                             phase["background_changed"].toBool();
                else if (name.startsWith("idle"))
                    valid &= phase["frames"].toArray().isEmpty();
                else
                    valid &= phase["missing"].toInt() == 0 && phase["drag_active"].toBool() &&
                             phase["input_to_present_ms"].toArray().size() == 120;
                if (name == "grid_divider")
                    valid &= phase["drag_handle"].toInt() >= 100;
            }
            qApp->exit(qApp->arguments().contains("--assert-responsive") && !valid ? 4 : 0);
            return;
        }
        QTimer::singleShot(700, this, *begin);
    };
    *step = [this, state, step, finish, send] {
        if (state->step >= 120) {
            (*finish)();
            return;
        }
        state->awaiting = true;
        state->input.restart();
        const int token = ++state->token;
        const double shift = state->step % 2 ? 0. : 18.;
        state->pointer = state->anchor + QPointF(shift, state->phase == 7 ? 0 : shift);
        send(QEvent::MouseMove, state->pointer);
        QTimer::singleShot(500, this, [this, state, step, token] {
            if (!state->awaiting || state->token != token)
                return;
            state->awaiting = false;
            ++state->step;
            ++state->missing;
            QTimer::singleShot(0, this, *step);
        });
    };
    *begin = [this, state, names, step, finish, send, backdropHash] {
        const int phase = state->phase;
        GlassAppearance::shimmerEnabled = phase == 1;
        state->node->setImageInputMode(
            phase == 3 ? 2 : (phase == 4 || phase == 7 ? 3 : (phase == 5 || phase == 6 ? 4 : 1)));
        state->node->setBatchSubMode(phase == 6 ? 1 : 0);
        state->node->setCropBounds(.1f, .1f, .65f, .65f);
        state->node->setFrames({QRectF(.1, .1, .65, .65)});
        state->node->setCustomDividersEnabled(phase == 7);
        state->node->setImageInputSetting("grid_col_dividers", "[0.5]");
        state->node->setImageInputSetting("grid_row_dividers", "[0.5]");
        state->node->markDirty();
        update();
        QTimer::singleShot(300, this, [this, state, step, finish, send, phase, backdropHash] {
            active = false;
            measurements.clear();
            counters.clear();
            state->frames = {};
            state->latencies = {};
            state->step = 0;
            state->missing = 0;
            state->backdropHash = backdropHash();
            state->cpu = cpuTicks();
            state->clock.restart();
            active = true;
            if (phase < 2 || phase == 8) {
                QTimer::singleShot(4000, this, *finish);
                return;
            }
            const Canvas::ImageInputPreviewGeometry geo(*state->node, state->size);
            auto point = geo.viewRect({.1, .1, .65, .65}).bottomRight();
            if (phase == 7 || qApp->arguments().contains("--move-crop-profile"))
                point = geo.viewRect({.1, .1, .65, .65}).center();
            const auto &b = state->node->getBounds();
            const auto screen =
                m_camera.worldToScreen(b.x + float(point.x()), b.y + float(point.y()), width(), height());
            state->anchor = {screen.x, screen.y};
            state->pointer = state->anchor;
            send(QEvent::MouseButtonPress, state->anchor);
            (*step)();
        });
    };
    frameObserver = [this, state, step](double milliseconds) {
        state->frames.append(QJsonObject{{"ms", milliseconds},
                                         {"at_ms", state->clock.nsecsElapsed() / 1000000.},
                                         {"glass_ms", m_glassCaptureTimeMs},
                                         {"glass_bytes", double(m_glassReadbackBytes)}});
        if (state->awaiting) {
            state->latencies.append(state->input.nsecsElapsed() / 1000000.);
            state->awaiting = false;
            ++state->step;
            QTimer::singleShot(0, this, *step);
        }
    };
    QTimer::singleShot(2500, this, [this, state, begin] {
        finishInNodeTextEdit();
        m_scene.clear();
        setGlassEnabled(true);
        state->node =
            Canvas::NodeFactory::createImageInputNode(m_scene.generateId(), 0, 0, state->path.toStdString());
        m_scene.addEntity(state->node);
        m_scene.clearSelection();
        setActiveTool(CanvasTool::Edit);
        m_camera.frameRect(state->node->getBounds(), width(), height());
        state->phase = 0;
        (*begin)();
    });
}
} // namespace UI
