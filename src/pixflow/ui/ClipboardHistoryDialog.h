#pragma once

#include <QDialog>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include "../clipboard/ClipboardHistory.h"

namespace QuickCanvas {

class ClipboardHistoryDialog : public QDialog {
    Q_OBJECT

public:
    explicit ClipboardHistoryDialog(QWidget* parent = nullptr);
    ~ClipboardHistoryDialog() override = default;

signals:
    void pasteItemRequested(const QImage& image);
    void openInViewerRequested(const QImage& image);
    void openAsDocumentRequested(const QImage& image);

public slots:
    void reloadItems();

private:
    void setupUI();

    QLineEdit* m_searchEdit;
    QListWidget* m_itemsList;
    QPushButton* m_btnClearUnpinned;
    QLabel* m_statusLabel;
};

} // namespace QuickCanvas
