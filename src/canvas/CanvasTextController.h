#pragma once

#include <QObject>
#include <QTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QInputMethodEvent>
#include <optional>
#include <memory>
#include "CanvasTextDocument.h"
#include "NodeEntity.h"
#include "CanvasScene.h"

namespace Canvas {

struct ActiveTextSession {
    EntityId nodeId{0};
    std::string fieldKey{"content"};
    NodeTextFieldSpec spec;
    CanvasTextDocument doc;
    int cursorPosition{0};
    int anchorPosition{0};
    bool caretVisible{true};
    float scrollY{0.0f};
    bool isSelecting{false};
    QString preeditText;
};

class CanvasTextController : public QObject {
    Q_OBJECT

public:
    explicit CanvasTextController(QObject* parent = nullptr);
    ~CanvasTextController() override;

    bool isActive() const { return m_session.has_value(); }
    EntityId getActiveNodeId() const { return m_session ? m_session->nodeId : 0; }
    const std::string& getActiveFieldKey() const { return m_session ? m_session->fieldKey : s_emptyString; }
    const ActiveTextSession* getSession() const { return m_session ? &(*m_session) : nullptr; }

    bool isFieldActive(EntityId nodeId, const std::string& fieldKey) const {
        return m_session && m_session->nodeId == nodeId && m_session->fieldKey == fieldKey;
    }

    bool startEditing(CanvasScene& scene, EntityId nodeId, const std::string& fieldKey, const QPointF& clickPosInNode = QPointF(-1, -1));
    void finishEditing(CanvasScene& scene);
    void cancelEditing();

    // Event interception (returns true if event was consumed)
    bool handleMousePress(CanvasScene& scene, EntityId clickedNodeId, const QPointF& nodeLocalPos, Qt::MouseButton button, Qt::KeyboardModifiers modifiers);
    bool handleMouseMove(const QPointF& nodeLocalPos, Qt::MouseButtons buttons);
    bool handleMouseRelease(const QPointF& nodeLocalPos, Qt::MouseButton button);
    bool handleMouseDoubleClick(const QPointF& nodeLocalPos);
    bool handleMouseTripleClick(const QPointF& nodeLocalPos);
    bool handleWheel(EntityId nodeId, const QPointF& nodeLocalPos, float deltaY);
    bool handleKeyPress(CanvasScene& scene, QKeyEvent* event);
    bool handleInputMethod(CanvasScene& scene, QInputMethodEvent* event);

    void flushToNode(CanvasScene& scene);
    void updateFieldWidth(float width);

    // Clipboard and selection actions
    void copySelection() const;
    void cutSelection(CanvasScene& scene);
    void pasteFromClipboard(CanvasScene& scene);
    void selectAll();

signals:
    void editingStarted(EntityId nodeId, const std::string& fieldKey);
    void editingFinished(EntityId nodeId, const std::string& fieldKey);
    void textChanged(EntityId nodeId, const std::string& fieldKey, const QString& text);
    void redrawNeeded();

private slots:
    void onBlinkTimeout();

private:
    void applyTextModification(CanvasScene& scene, const std::function<void(QTextCursor&)>& editAction);
    void ensureCursorVisible();

    std::optional<ActiveTextSession> m_session;
    QTimer m_blinkTimer;
    static const std::string s_emptyString;
};

} // namespace Canvas
