#pragma once
#include "../app/PromptLibraryDialog.h"
#include "../services/FrameExport.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "CanvasWidget.h"
#include "NodeFactory.h"
#include "EditorCanvasPaging.h"
#include "../commands/EntityCommands.h"
#include "../commands/EditorSettingsCommand.h"
#include "../commands/BatchPrepareSettingsCommand.h"
#include "../commands/EditNodeTextCommand.h"
#include "../commands/ConnectionCommands.h"
#include "../debug/BenchmarkGenerator.h"
#include "../app/NodeInspectorDialog.h"
#include "../app/ImageEditorSettingsDialog.h"
#include "../app/ImageViewerModal.h"
#include "../app/ImageEditorModal.h"
#include "../app/ThreeDViewerModal.h"
#include "../app/ComfyWorkflowModal.h"
#include "../app/StyledTooltip.h"
#include "../app/Application.h"
#include "../app/MainWindow.h"
#include "../services/AudioService.h"
#include "../services/GeminiChatService.h"
#include "../services/PromptLibrary.h"
#include "../services/TripoClient.h"
#include "../services/GlbModelLoader.h"
#include "../core/chat/ChatNodeState.h"
#include "../core/text/TextNodeStates.h"
#include "../core/sequence/SequenceNodeStates.h"
#include "../core/batch/BatchPrepareNodeState.h"
#include "../services/Batch3DExecutionService.h"
#include "../serialization/SceneSerializer.h"
#include <QFileDialog>
#include <QBuffer>
#include <QMimeData>
#include <QClipboard>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#endif

#include <QMenu>
#include <QMouseEvent>
#include <QMessageBox>
#include <cmath>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QClipboard>
#include <QApplication>
#include <QFileDialog>
#include <QInputDialog>
#include <QDesktopServices>
#include <QDrag>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QPointer>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <cmath>
#include <iostream>
#include <QPlainTextEdit>
#include "../services/GeminiClient.h"
#include "../services/BatchImageService.h"
#include "../services/ImageEditorPlan.h"
#include "../services/ImageInputService.h"
#include "../services/ComfyWorkflow.h"
#include "../services/ImageExecutionService.h"
#include "../services/GraphExecutionEngine.h"

namespace UI {































struct ImageModelDef {
    QString id;
    QString label;
};

inline const std::vector<ImageModelDef> s_allImageModels = {
    { "imagen-4.0-generate-001", "Imagen 4.0 (Quality)" },
    { "imagen-4.0-ultra-generate-preview-06-06", "Imagen 4.0 Ultra (Preview)" },
    { "imagen-3.0-generate-002", "Imagen 3.0" },
    { "gemini-3-pro-image-preview", "Gemini 3.0 Pro Image (Nano Banana Pro)" },
    { "gemini-3.1-flash-image", "Gemini 3.1 Flash Image (Nano Banana 2)" },
    { "gemini-3.1-flash-image-preview", "Gemini 3.1 Flash Image Preview (Nano Banana 2 Lite)" },
    { "gemini-2.5-flash-image", "Gemini 2.5 Flash Image (Nano Banana)" },
    { "gpt-image-2.5-flare", "GPT-Image-2.5 Flare (Fast / Primary)" },
    { "gpt-image-2.5-sunburst", "GPT-Image-2.5 Sunburst (High Precision / Edits)" }
};




















#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
inline bool isPhysicalModifierDown(int vKey) {
    return (GetAsyncKeyState(vKey) & 0x8000) != 0;
}
#else
inline bool isPhysicalModifierDown(int vKey) {
    Q_UNUSED(vKey);
    return false;
}
#endif

inline bool ccw(const Canvas::Point2D& A, const Canvas::Point2D& B, const Canvas::Point2D& C) {
    return (C.y - A.y) * (B.x - A.x) > (B.y - A.y) * (C.x - A.x);
}

inline bool lineSegmentsIntersect(const Canvas::Point2D& A, const Canvas::Point2D& B, const Canvas::Point2D& C, const Canvas::Point2D& D) {
    return (ccw(A, C, D) != ccw(B, C, D)) && (ccw(A, B, C) != ccw(A, B, D));
}

inline float distanceToSegment(const Canvas::Point2D& p, const Canvas::Point2D& a, const Canvas::Point2D& b) {
    float l2 = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
    if (l2 < 1e-6f) {
        float dx = p.x - a.x;
        float dy = p.y - a.y;
        return std::sqrt(dx * dx + dy * dy);
    }
    float t = std::clamp(((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / l2, 0.0f, 1.0f);
    Canvas::Point2D proj{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
    float dx = p.x - proj.x;
    float dy = p.y - proj.y;
    return std::sqrt(dx * dx + dy * dy);
}












































































































inline int getNormalizedKey(const QKeyEvent* event) {
    quint32 vk = event->nativeVirtualKey();
    if (vk >= 'A' && vk <= 'Z') {
        return Qt::Key_A + (vk - 'A');
    }
    if (vk >= '0' && vk <= '9') {
        return Qt::Key_0 + (vk - '0');
    }
    switch (vk) {
        case 0x20: return Qt::Key_Space;
        case 0x09: return Qt::Key_Tab;
        case 0x08: return Qt::Key_Backspace;
        case 0x2E: return Qt::Key_Delete;
        case 0x10: return Qt::Key_Shift;
        case 0x11: return Qt::Key_Control;
        case 0x12: return Qt::Key_Alt;
        case 0x70: return Qt::Key_F1;
        case 0x71: return Qt::Key_F2;
        case 0x72: return Qt::Key_F3;
        case 0x73: return Qt::Key_F4;
        case 0x74: return Qt::Key_F5;
        default: break;
    }
    return event->key();
}













































} // namespace UI
