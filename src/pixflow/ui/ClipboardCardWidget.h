#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QMenu>
#include "../clipboard/ClipboardHistory.h"

namespace QuickCanvas {

class CardIconButton : public QPushButton {
    Q_OBJECT
public:
    enum class IconType { Pin, Menu };

    CardIconButton(IconType type, QWidget* parent = nullptr);
    void setPinned(bool pinned);

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    IconType m_type;
    bool m_isPinned{false};
    bool m_isHovered{false};
};

class ClipboardCardWidget : public QWidget {
    Q_OBJECT

public:
    explicit ClipboardCardWidget(const ClipboardItem& item, QWidget* parent = nullptr);
    ~ClipboardCardWidget() override = default;

    const ClipboardItem& getItem() const { return m_item; }
    void updateItem(const ClipboardItem& item);

signals:
    void openInEditorRequested(const ClipboardItem& item);
    void copyRequested(const ClipboardItem& item);
    void previewRequested(const ClipboardItem& item);
    void pinToggled(const QUuid& id);
    void deleteRequested(const QUuid& id);

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void setupUI();
    void showContextMenu(const QPoint& globalPos);
    QString formatRelativeTime(const QDateTime& dt) const;
    QString formatFileSize(qint64 bytes) const;

    ClipboardItem m_item;
    bool m_isHovered{false};
    CardIconButton* m_pinButton{nullptr};
    CardIconButton* m_menuButton{nullptr};
};

} // namespace QuickCanvas
