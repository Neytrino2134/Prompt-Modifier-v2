#include "ProjectWorkspace.h"
#include <QJsonDocument>
#include <QSet>
#include <QUuid>
#include <atomic>
#include <cmath>

namespace Document {
namespace {
std::atomic<Canvas::EntityId> nextRenderId{1};
class GroupProjection final : public Canvas::NodeEntity {
public:
    GroupProjection(Canvas::EntityId id, const QJsonObject& source)
        : Canvas::NodeEntity(id, Canvas::NodeKind::Custom, source[QLatin1String("title")].toString().toStdString(),
                            {static_cast<float>(source[QLatin1String("position")][QLatin1String("x")].toDouble()),
                             static_cast<float>(source[QLatin1String("position")][QLatin1String("y")].toDouble()),
                             static_cast<float>(source[QLatin1String("width")].toDouble()), static_cast<float>(source[QLatin1String("height")].toDouble())}) {
        setProperty("groupProjection", "true"); setZOrder(-1);
    }
    bool hitTest(float, float) const override { return false; }
    bool isSelectable() const override { return false; }
    bool isMovable() const override { return false; }
};
Canvas::NodeKind nativeKind(const QString& type) {
    if (type == "TEXT_INPUT") return Canvas::NodeKind::TextInput;
    if (type == "IMAGE_INPUT") return Canvas::NodeKind::ImageInput;
    if (type == "PROMPT_PROCESSOR") return Canvas::NodeKind::PromptProcessor;
    if (type == "IMAGE_OUTPUT") return Canvas::NodeKind::ImageOutput;
    if (type == "NOTE") return Canvas::NodeKind::Note;
    if (type == "REROUTE_DOT") return Canvas::NodeKind::RerouteDot;
    if (type == "CHARACTER_CARD") return Canvas::NodeKind::CharacterCard;
    if (type == "IMAGE_ANALYZER") return Canvas::NodeKind::ImageAnalyzer;
    if (type == "TRANSLATOR") return Canvas::NodeKind::Translator;
    if (type == "GEMINI_CHAT") return Canvas::NodeKind::GeminiChat;
    return Canvas::NodeKind::Custom;
}
Canvas::Rect bounds(const QJsonObject& source) {
    const auto p = source[QLatin1String("position")].toObject();
    return {static_cast<float>(p[QLatin1String("x")].toDouble()), static_cast<float>(p[QLatin1String("y")].toDouble()),
            static_cast<float>(source[QLatin1String("width")].toDouble()), static_cast<float>(source[QLatin1String("height")].toDouble())};
}
bool displayable(const QJsonObject& source) {
    const auto b = bounds(source);
    return std::isfinite(b.x) && std::isfinite(b.y) && std::abs(b.x) <= 1e7f && std::abs(b.y) <= 1e7f &&
           std::isfinite(b.width) && std::isfinite(b.height) && b.width >= 1 && b.height >= 1 && b.width <= 8192 && b.height <= 8192;
}
class EditSourceValue final : public Commands::ICommand {
public:
    EditSourceValue(std::shared_ptr<ReactNodeEntity> node, QString value)
        : m_node(std::move(node)), m_before(m_node->sourceValue()), m_after(std::move(value)) {}
    void execute() override { m_node->setSourceValue(m_after); }
    void undo() override { m_node->setSourceValue(m_before); }
    std::string getName() const override { return "Edit node text"; }
private:
    std::shared_ptr<ReactNodeEntity> m_node;
    QString m_before, m_after;
};
class AddSourceTextNode final : public Commands::ICommand {
public:
    AddSourceTextNode(std::shared_ptr<WorkspaceTab> tab, std::shared_ptr<ReactNodeEntity> node)
        : m_tab(tab), m_node(std::move(node)), m_counter(tab->sourceState[QLatin1String("nodeIdCounter")]) {}
    void execute() override {
        auto tab = m_tab.lock(); if (!tab) return;
        auto records = tab->sourceState[QLatin1String("nodes")].toArray(); records.append(m_node->sourceJson());
        tab->sourceState[QLatin1String("nodes")] = records;
        tab->sourceState[QLatin1String("nodeIdCounter")] = m_counter.toDouble() + 1;
        tab->nodeIds.insert(m_node->sourceId(), m_node->getId()); tab->scene->addEntity(m_node);
    }
    void undo() override {
        auto tab = m_tab.lock(); if (!tab) return;
        auto records = tab->sourceState[QLatin1String("nodes")].toArray();
        for (qsizetype i = 0; i < records.size(); ++i) if (records[i][QLatin1String("id")].toString() == m_node->sourceId()) { records.removeAt(i); break; }
        tab->sourceState[QLatin1String("nodes")] = records;
        if (m_counter.isUndefined()) tab->sourceState.remove("nodeIdCounter"); else tab->sourceState[QLatin1String("nodeIdCounter")] = m_counter;
        tab->scene->removeEntity(m_node->getId());
    }
    std::string getName() const override { return "Add text node"; }
private:
    std::weak_ptr<WorkspaceTab> m_tab;
    std::shared_ptr<ReactNodeEntity> m_node;
    QJsonValue m_counter;
};
}

ReactNodeEntity::ReactNodeEntity(Canvas::EntityId renderId, QJsonObject source)
    : Canvas::NodeEntity(renderId, nativeKind(source[QLatin1String("type")].toString()), source[QLatin1String("title")].toString().toStdString(),
                         bounds(source), getDefaultHeaderColor(nativeKind(source[QLatin1String("type")].toString()))), m_source(std::move(source)) {
    setHeaderHeight(40.0f);
    setCollapsed(m_source[QLatin1String("isCollapsed")].toBool());
    m_initialBounds = getBounds();
    setSubtitle(m_source[QLatin1String("type")].toString().toStdString());
    refreshPreview();
}
bool ReactNodeEntity::supportsTextEditing() const {
    if (m_source[QLatin1String("type")].toString() == "TEXT_INPUT") return true;
    if (m_source[QLatin1String("type")].toString() != "NOTE") return false;
    const auto parsed = QJsonDocument::fromJson(sourceValue().toUtf8());
    return parsed.isObject() && parsed.object()[QLatin1String("text")].isString();
}
QString ReactNodeEntity::editableText() const {
    if (m_source[QLatin1String("type")].toString() == "TEXT_INPUT") return sourceValue();
    return QJsonDocument::fromJson(sourceValue().toUtf8()).object()[QLatin1String("text")].toString();
}
void ReactNodeEntity::refreshPreview() {
    if (supportsTextEditing()) setContentText(editableText().toStdString());
    else setContentText("Содержимое сохранено в проекте.\nРедактор этого типа будет перенесён на следующем этапе.");
}
void ReactNodeEntity::setSourceValue(const QString& value) { m_source[QLatin1String("value")] = value; refreshPreview(); }
QJsonObject ReactNodeEntity::sourceJson() const {
    auto source = m_source;
    const auto b = getBounds();
    if (b.x != m_initialBounds.x || b.y != m_initialBounds.y) {
        auto p = source[QLatin1String("position")].toObject();
        if (b.x != m_initialBounds.x) p[QLatin1String("x")] = b.x;
        if (b.y != m_initialBounds.y) p[QLatin1String("y")] = b.y;
        source[QLatin1String("position")] = p;
    }
    if (b.width != m_initialBounds.width) source[QLatin1String("width")] = b.width;
    const auto height = isCollapsed() ? getExpandedHeight() : b.height;
    if (height != static_cast<float>(m_source[QLatin1String("height")].toDouble())) source[QLatin1String("height")] = height;
    if (isCollapsed() != m_source[QLatin1String("isCollapsed")].toBool()) source[QLatin1String("isCollapsed")] = isCollapsed();
    if (QString::fromStdString(getTitle()) != m_source[QLatin1String("title")].toString()) source[QLatin1String("title")] = QString::fromStdString(getTitle());
    return source;
}

std::unique_ptr<ProjectWorkspace> ProjectWorkspace::create(const ReactDocument& document, QSizeF viewport, QString* error) {
    auto fail = [&](const QString& message) -> std::unique_ptr<ProjectWorkspace> { if (error) *error = message; return {}; };
    auto workspace = std::unique_ptr<ProjectWorkspace>(new ProjectWorkspace);
    workspace->m_root = document.json(); workspace->m_savedJson = document.json(); workspace->m_format = document.format();
    workspace->m_viewport = viewport;
    QJsonArray tabs;
    if (document.format() == Format::Project) tabs = document.json()[QLatin1String("tabs")].toArray();
    else tabs.append(QJsonObject{{"id", "canvas"}, {"name", document.json()[QLatin1String("tabName")].toString(document.json()[QLatin1String("name")].toString("Canvas"))}, {"state", document.json()}});
    workspace->m_activeId = document.format() == Format::Project ? document.activeTabId() : "canvas";
    for (const auto& value : tabs) {
        const auto record = value.toObject();
        auto tab = std::make_shared<WorkspaceTab>();
        tab->id = record[QLatin1String("id")].toString(); tab->name = record[QLatin1String("name")].toString(); tab->sourceState = record[QLatin1String("state")].toObject();
        for (const auto& groupValue : tab->sourceState[QLatin1String("groups")].toArray()) {
            const auto group = groupValue.toObject();
            if (!displayable(group)) return fail("Group geometry cannot be displayed safely: " + group[QLatin1String("id")].toString());
            const auto id = nextRenderId.fetch_add(1);
            tab->scene->addEntity(std::make_shared<GroupProjection>(id, group), true);
            tab->groupIds.insert(group[QLatin1String("id")].toString(), id);
        }
        for (const auto& nodeValue : tab->sourceState[QLatin1String("nodes")].toArray()) {
            const auto nodeRecord = nodeValue.toObject();
            if (!displayable(nodeRecord)) return fail("Node geometry cannot be displayed safely: " + nodeRecord[QLatin1String("id")].toString());
            const auto renderId = nextRenderId.fetch_add(1);
            auto node = std::make_shared<ReactNodeEntity>(renderId, nodeRecord);
            tab->nodeIds.insert(node->sourceId(), renderId); tab->scene->addEntity(node);
            if (!nodeTypeFromName(nodeRecord[QLatin1String("type")].toString())) workspace->m_warnings << "Unknown node type retained: " + nodeRecord[QLatin1String("type")].toString();
        }
        for (const auto& edgeValue : tab->sourceState[QLatin1String("connections")].toArray()) {
            const auto edge = edgeValue.toObject();
            const auto fromId = tab->nodeIds.value(edge[QLatin1String("fromNodeId")].toString(), 0);
            const auto toId = tab->nodeIds.value(edge[QLatin1String("toNodeId")].toString(), 0);
            if (!fromId || !toId || fromId == toId) {
                tab->unprojectedConnections.append(edge);
                workspace->m_warnings << "Connection retained without a render projection: " + edge[QLatin1String("id")].toString(); continue;
            }
            auto from = std::dynamic_pointer_cast<ReactNodeEntity>(tab->scene->getEntity(fromId));
            auto to = std::dynamic_pointer_cast<ReactNodeEntity>(tab->scene->getEntity(toId));
            const auto fromHandle = edge[QLatin1String("fromHandleId")].toString().toStdString();
            const auto toHandle = edge[QLatin1String("toHandleId")].toString().toStdString();
            if (!from->findPort(fromHandle, Canvas::PortDirection::Output)) from->addOutputPort(fromHandle, fromHandle, Canvas::PortDataType::Any);
            if (!to->findPort(toHandle, Canvas::PortDirection::Input)) to->addInputPort(toHandle, toHandle, Canvas::PortDataType::Any);
            const auto connectionId = tab->scene->generateConnectionId();
            tab->scene->addConnection(std::make_shared<Canvas::ConnectionEntity>(connectionId, fromId, fromHandle, toId, toHandle, Canvas::PortDataType::Any));
            tab->connectionRecords.insert(connectionId, edge);
            tab->connectionIds.insert(edge[QLatin1String("id")].toString(), connectionId);
        }
        const auto transform = tab->sourceState[QLatin1String("viewTransform")].toObject();
        const auto zoom = transform[QLatin1String("scale")].toDouble(1);
        const auto translation = transform[QLatin1String("translate")].toObject();
        if (zoom < Canvas::CanvasCamera::MIN_ZOOM || zoom > Canvas::CanvasCamera::MAX_ZOOM ||
            std::abs(translation[QLatin1String("x")].toDouble()) > 1e9 || std::abs(translation[QLatin1String("y")].toDouble()) > 1e9)
            return fail("Canvas transform exceeds native camera limits");
        tab->camera->setZoom(static_cast<float>(zoom));
        tab->camera->setPosition(static_cast<float>((viewport.width()/2 - translation[QLatin1String("x")].toDouble()) / zoom),
                                static_cast<float>((viewport.height()/2 - translation[QLatin1String("y")].toDouble()) / zoom));
        tab->initialCamera = tab->camera->getPosition(); tab->initialZoom = tab->camera->getZoom();
        workspace->m_tabs.push_back(std::move(tab));
    }
    if (error) error->clear();
    return workspace;
}
std::shared_ptr<WorkspaceTab> ProjectWorkspace::activeTab() const {
    for (const auto& tab : m_tabs) if (tab->id == m_activeId) return tab;
    return {};
}
bool ProjectWorkspace::activate(const QString& tabId) {
    for (const auto& tab : m_tabs) if (tab->id == tabId) { m_activeId = tabId; return true; }
    return false;
}
std::shared_ptr<WorkspaceTab> ProjectWorkspace::addTab(const QString& name) {
    if (m_format == Format::Canvas) {
        // Keep the complete PMC record as the first tab state, including extension fields.
        m_root = QJsonObject{{"type", "prompt-modifier-project"}, {"appName", "Prompt_modifier"}, {"version", 1},
            {"tabs", QJsonArray{QJsonObject{{"id", m_tabs.front()->id}, {"name", m_tabs.front()->name},
                                           {"state", capture(*m_tabs.front())}}}}};
        m_format = Format::Project;
    }
    auto tab = std::make_shared<WorkspaceTab>();
    tab->id = "tab-" + QUuid::createUuid().toString(QUuid::WithoutBraces); tab->name = name;
    tab->sourceState = QJsonObject{{"nodes", QJsonArray{}}, {"connections", QJsonArray{}}, {"groups", QJsonArray{}},
        {"nodeIdCounter", 0}, {"fullSizeImageCache", QJsonObject{}},
        {"viewTransform", QJsonObject{{"scale", 1}, {"translate", QJsonObject{{"x", 0}, {"y", 0}}}}}};
    tab->camera->setPosition(static_cast<float>(m_viewport.width()/2), static_cast<float>(m_viewport.height()/2));
    tab->initialCamera = tab->camera->getPosition();
    auto tabs = m_root[QLatin1String("tabs")].toArray();
    tabs.append(QJsonObject{{"id", tab->id}, {"name", name}, {"state", tab->sourceState}});
    m_root[QLatin1String("tabs")] = tabs; m_tabs.push_back(tab); m_activeId = tab->id;
    return tab;
}
void ProjectWorkspace::setViewport(QSizeF viewport) {
    if (viewport == m_viewport || viewport.isEmpty()) return;
    for (const auto& tab : m_tabs) {
        const auto p = tab->camera->getPosition(); const auto zoom = tab->camera->getZoom();
        tab->camera->setPosition(p.x + static_cast<float>((viewport.width()-m_viewport.width())/(2*zoom)),
                                p.y + static_cast<float>((viewport.height()-m_viewport.height())/(2*zoom)));
        tab->initialCamera.x += static_cast<float>((viewport.width()-m_viewport.width())/(2*tab->initialZoom));
        tab->initialCamera.y += static_cast<float>((viewport.height()-m_viewport.height())/(2*tab->initialZoom));
    }
    m_viewport = viewport;
}
QJsonObject ProjectWorkspace::capture(const WorkspaceTab& tab) const {
    auto state = tab.sourceState;
    QJsonArray nodes, edges; QSet<QString> surviving;
    for (const auto& value : tab.sourceState[QLatin1String("nodes")].toArray()) {
        const auto id = value[QLatin1String("id")].toString();
        if (auto node = std::dynamic_pointer_cast<ReactNodeEntity>(tab.scene->getEntity(tab.nodeIds.value(id, 0)))) {
            nodes.append(node->sourceJson()); surviving.insert(id);
        }
    }
    // Iterate source order, not unordered scene maps. Unknown edge metadata and omitted handles survive.
    for (const auto& value : tab.sourceState[QLatin1String("connections")].toArray()) {
        const auto edge = value.toObject();
        const auto nativeId = tab.connectionIds.value(edge[QLatin1String("id")].toString(), 0);
        const bool projected = nativeId != 0, exists = projected && tab.scene->getConnection(nativeId) != nullptr;
        const bool endpointDeleted = (tab.nodeIds.contains(edge[QLatin1String("fromNodeId")].toString()) && !surviving.contains(edge[QLatin1String("fromNodeId")].toString())) ||
                                     (tab.nodeIds.contains(edge[QLatin1String("toNodeId")].toString()) && !surviving.contains(edge[QLatin1String("toNodeId")].toString()));
        if (!endpointDeleted && (exists || !projected)) edges.append(edge);
    }
    if (state.contains("nodes")) state[QLatin1String("nodes")] = nodes;
    if (state.contains("connections")) state[QLatin1String("connections")] = edges;
    if (state.contains("groups")) {
        const auto groups = state[QLatin1String("groups")].toArray(); QJsonArray survivingGroups;
        for (const auto& groupValue : groups) {
            auto group = groupValue.toObject(); QJsonArray members;
            if (!tab.scene->getEntity(tab.groupIds.value(group[QLatin1String("id")].toString(), 0))) continue;
            for (const auto& member : group[QLatin1String("nodeIds")].toArray())
                if (!tab.nodeIds.contains(member.toString()) || surviving.contains(member.toString())) members.append(member);
            group[QLatin1String("nodeIds")] = members; survivingGroups.append(group);
        }
        state[QLatin1String("groups")] = survivingGroups;
    }
    const auto p = tab.camera->getPosition(); const auto zoom = tab.camera->getZoom();
    if (p.x != tab.initialCamera.x || p.y != tab.initialCamera.y || zoom != tab.initialZoom) {
        auto transform = state[QLatin1String("viewTransform")].toObject(); auto translate = transform[QLatin1String("translate")].toObject();
        transform[QLatin1String("scale")] = zoom; translate[QLatin1String("x")] = m_viewport.width()/2 - static_cast<double>(p.x)*zoom;
        translate[QLatin1String("y")] = m_viewport.height()/2 - static_cast<double>(p.y)*zoom; transform[QLatin1String("translate")] = translate;
        state[QLatin1String("viewTransform")] = transform;
    }
    return state;
}
QJsonObject ProjectWorkspace::snapshotJson() const {
    auto root = m_root;
    if (m_format == Format::Canvas) root = capture(*m_tabs.front());
    else {
        auto tabs = root[QLatin1String("tabs")].toArray();
        for (qsizetype i = 0; i < tabs.size(); ++i) {
            auto record = tabs[i].toObject(); record[QLatin1String("state")] = capture(*m_tabs[static_cast<size_t>(i)]); tabs[i] = record;
        }
        root[QLatin1String("tabs")] = tabs; root[QLatin1String("activeTabId")] = m_activeId;
    }
    return root;
}
DecodeResult ProjectWorkspace::snapshot() const {
    return ReactDocumentCodec::decode(QJsonDocument(snapshotJson()).toJson(QJsonDocument::Compact));
}
bool ProjectWorkspace::isModified() const { return snapshotJson() != m_savedJson; }
std::shared_ptr<ReactNodeEntity> ProjectWorkspace::addTextNode(bool note, Canvas::Point2D center) {
    if (!std::isfinite(center.x) || !std::isfinite(center.y) || std::abs(center.x) > 1e7f-1000 || std::abs(center.y) > 1e7f-1000) return {};
    const auto tab = activeTab();
    const auto height = note ? 660 : 300;
    const auto value = note ? QString::fromUtf8(QJsonDocument(QJsonObject{{"text", ""}, {"references", QJsonArray{}}, {"activeTab", "note"}}).toJson(QJsonDocument::Compact)) : QString{};
    const QJsonObject record{{"id", "node-" + QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {"type", note ? "NOTE" : "TEXT_INPUT"}, {"title", note ? "Заметка" : "Текст"}, {"value", value},
        {"position", QJsonObject{{"x", center.x-230}, {"y", center.y-height/2.0f}}}, {"width", 460}, {"height", height}, {"isNewlyCreated", true}};
    auto node = std::make_shared<ReactNodeEntity>(nextRenderId.fetch_add(1), record);
    tab->history->executeCommand(std::make_unique<AddSourceTextNode>(tab, node));
    tab->scene->select(node->getId()); return node;
}
bool ProjectWorkspace::editText(const QString& sourceNodeId, const QString& text, QString* error) {
    const auto tab = activeTab();
    auto node = std::dynamic_pointer_cast<ReactNodeEntity>(tab->scene->getEntity(tab->nodeIds.value(sourceNodeId, 0)));
    if (!node || !node->supportsTextEditing()) { if (error) *error = "Selected node has no supported text editor"; return false; }
    QString value;
    if (node->sourceJson()[QLatin1String("type")].toString() == "TEXT_INPUT") value = text;
    else {
        auto object = QJsonDocument::fromJson(node->sourceValue().toUtf8()).object(); object[QLatin1String("text")] = text;
        value = QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
    }
    if (node->editableText() != text) tab->history->executeCommand(std::make_unique<EditSourceValue>(node, value));
    if (error) error->clear();
    return true;
}
} // namespace Document
