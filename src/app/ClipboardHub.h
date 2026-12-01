#pragma once
#include <QDialog>
#include <QJsonObject>
#include <QHash>
#include <QIcon>
#include <QPersistentModelIndex>
#include <functional>
class QSlider;class QTreeWidget;class QTreeWidgetItem;class QLineEdit;class QComboBox;class QPlainTextEdit;class QLabel;class QPushButton;class QSplitter;class QTabWidget;class QStackedWidget;class QTabBar;
namespace Services {class ClipboardHistory;}
namespace ClipboardHubTool {class DownloadSorter;}
namespace UI {
class ClipboardHub final : public QDialog {
public:
    explicit ClipboardHub(Services::ClipboardHistory* history, ClipboardHubTool::DownloadSorter* sorter = nullptr);
    void setCompactMode(bool compact,bool persist=true);
    bool isCompactMode() const {return m_compact;}
    void setAlwaysOnTop(bool pinned,bool persist=true);
    bool isAlwaysOnTop() const;
    // Set by the main window: places an image file on the canvas as an Image Viewer node.
    std::function<void(const QString&)> onSendToCanvas;
protected:
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched,QEvent* event) override;
private:
    Services::ClipboardHistory* m_history;
    QTreeWidget* m_list{};QLineEdit* m_search;QComboBox *m_type,*m_group;QPlainTextEdit* m_text;QLabel *m_image,*m_status;QPushButton* m_more;int m_limit=100;
    QWidget *m_detail{},*m_actions{},*m_filterBar{};QSplitter* m_split{};QPushButton* m_compactToggle{};QPushButton* m_pinToggle{};QPushButton* m_settingsToggle{};
    QWidget* m_retentionPanel{};QSlider *m_retentionCount{},*m_retentionDays{};
    QTabBar* m_modes{};
    QStackedWidget* m_pages{};
    void setSorterMode(bool sorter);
    bool m_settingsOpen=false;
    Qt::Edges edgesAt(const QPoint& global) const;bool m_edgeCursor=false;
    bool m_compact=false,m_hasMore=false,m_fullMaximized=false;QRect m_fullGeometry,m_miniGeometry;
    QTabWidget* m_detailTabs{};QTreeWidget* m_prompts{};QLineEdit* m_promptSearch{};QPlainTextEdit* m_promptText{};QPushButton* m_promptCopy{};
    void refreshPrompts();void selectPrompt();void copyPrompt();
    void activateEntry(QTreeWidgetItem* item);
    // Short notice at the top of the window, just under the title bar (mini and full window).
    void showToast(const QString& text);
    QPushButton* m_previewCopy{};
    void addPromptToLibrary(const QString& text);
    // Row buttons are painted by a delegate; real buttons exist only on the hovered row.
    void showRowActions(QTreeWidgetItem* item);QTreeWidgetItem* m_actionItem{};int m_actionColumn{2};
    QHash<QString,QIcon> m_thumbs;bool m_loaded=false;QWidget* m_loading{};
    void refresh();void preview();QJsonObject selected() const;
    // Dragging rows out of the list: each entry travels as a ready file (PNG / TXT / URL)
    // to the canvas, browsers and Explorer. Copy only, the history storage is never moved.
    QPoint m_dragStart;QPersistentModelIndex m_dragIndex;
    void startEntryDrag();QString dragFile(const QJsonObject& entry) const;
};
}
