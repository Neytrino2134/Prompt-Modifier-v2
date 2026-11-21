#pragma once
#include "NodePaintContext.h"

namespace Rendering::Nodes {
void paintHeader(const NodePaintContext& context);
void paintHiddenHeaderControl(const NodePaintContext& context);
void paintTextInput(const NodePaintContext& context);
void paintImageInput(const NodePaintContext& context);
void paintImageViewer(const NodePaintContext& context);
void paintMediaViewer(const NodePaintContext& context);
void paintImageEditor(const NodePaintContext& context);
void paintImageOutput(const NodePaintContext& context);
void paintComfyWorkflow(const NodePaintContext& context);
void paintGeminiChat(const NodePaintContext& context);
void paintChatModelSwitch(QPainter& painter, const Canvas::NodeEntity& node); // AI Chat: Flash / Pro pill (header)
void paintNote(const NodePaintContext& context);
void paintPromptProcessor(const NodePaintContext& context);
void paintTranslator(const NodePaintContext& context);
void paintPromptSanitizer(const NodePaintContext& context);
void paintPromptAnalyzer(const NodePaintContext& context);
void paintImageAnalyzer(const NodePaintContext& context);
void paintDataReader(const NodePaintContext& context);
void paintRerouteDot(const NodePaintContext& context);
void paintPromptSequenceEditor(const NodePaintContext& context);
void paintImageSequenceGenerator(const NodePaintContext& context);
void paintVideoPromptProcessor(const NodePaintContext& context);
void paintThreeDGenerator(const NodePaintContext& context);
void paintThreeDViewer(const NodePaintContext& context);
void paintBatchPrepare(const NodePaintContext& context);
void paintIconConverter(const NodePaintContext& context);
void paintDefault(const NodePaintContext& context);
} // namespace Rendering::Nodes
