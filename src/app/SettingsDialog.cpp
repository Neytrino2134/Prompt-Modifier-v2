#include "services/ModelCatalog.h"
#include "SpeechModelChoices.h"
#include "ShortcutRegistry.h"
#include "ApiKeyFields.h"
#include "NotificationPreferences.h"
#include <QSignalBlocker>
#include "SettingsControls.h"
#include <QListWidget>
#include <QTabBar>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "DialogChrome.h"
#include "services/StoragePaths.h"
#include "../services/TripoClient.h"
#include "SettingsDialog.h"
#include "VectorIcons.h"
#include "Application.h"
#include "../canvas/CanvasWidget.h"
#include "../services/GeminiClient.h"
#include <QSettings>
#include <QFileDialog>
#include <QDir>
#include <QMessageBox>
#include <QScrollArea>
#include <QWheelEvent>
#include <QPainter>
#include <QTimer>
#include <algorithm>
#include <memory>
#include <vector>
#include "rendering/NodeAppearance.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

namespace {
// Rotating arc shown while a heavy settings page is being built.
class LoadingSpinner final : public QWidget {
public:
    explicit LoadingSpinner(QWidget *parent) : QWidget(parent) {
        setFixedSize(44, 44);
        m_timer.setInterval(16);
        connect(&m_timer, &QTimer::timeout, this, [this] { m_angle = (m_angle + 8) % 360; update(); });
        m_timer.start();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF arc = QRectF(rect()).adjusted(5, 5, -5, -5);
        painter.setPen(QPen(QColor("#1d3047"), 4));
        painter.drawEllipse(arc);
        painter.setPen(QPen(QColor("#25baf0"), 4, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(arc, -m_angle * 16, 100 * 16);
    }
private:
    QTimer m_timer;
    int m_angle{0};
};
}

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Preferences & System Settings (Ctrl + K)");
    setProperty("settingsHoverTooltips",true);setProperty("tooltipPlacement","Top");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setAttribute(Qt::WA_StyledBackground, true);
    resize(1280, 860);
    setMinimumSize(920, 600);
    setupUi();
    Design::applyDialog(this);
    loadSettings();
    connectLiveSettings();
    ApiKeyStore::instance().subscribe(this, [this] {
        ApiKeyFields fields;
        fields.gemini = m_geminiKeyEdit;
        fields.openai = m_openaiKeyEdit;
        fields.tripo = m_tripoKeyEdit;
        fields.reload();
    });
    for(auto* button:findChildren<QAbstractButton*>())if(button->toolTip().isEmpty())
        button->setToolTip(Design::plainLabel(button->text()));
    new NotificationPreferences::Observer(this, [this] {
        const QSignalBlocker a(m_notificationModeCombo), b(m_notificationDurationSlider);
        m_notificationModeCombo->setCurrentIndex(int(NotificationPreferences::mode()));
        m_notificationDurationSlider->setValue(NotificationPreferences::seconds());
        m_notificationDurationLabel->setText(QString("%1 s").arg(NotificationPreferences::seconds()));
    });
}

void SettingsDialog::openApiPage() {
    if (m_tabWidget)
        m_tabWidget->setCurrentIndex(0);
}

void SettingsDialog::setupUi() {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 12, 14, 14);
    mainLayout->setSpacing(12);

    mainLayout->addWidget(new DialogTitleBar(this));

    m_tabWidget = new QTabWidget(this);
    // The header is a fixed panel above each scroll area, aligned identically on every tab.
    const auto addPage = [this](QWidget *page, const QString &title, const QString &subtitle) {
        auto *container = new QWidget;
        auto *containerLayout = new QVBoxLayout(container);
        containerLayout->setContentsMargins(0, 0, 0, 0);
        containerLayout->setSpacing(0);
        auto *header = new QWidget(container);
        header->setObjectName("settingsPageHeader");
        header->setAttribute(Qt::WA_StyledBackground);
        header->setStyleSheet("QWidget#settingsPageHeader {background:transparent;border-bottom:1px solid #1d3047;}");
        auto *headerLayout = new QVBoxLayout(header);
        headerLayout->setContentsMargins(16, 14, 16, 12);
        headerLayout->setSpacing(4);
        auto *heading = new QLabel(title.mid(title.indexOf(' ') + 1), header);
        heading->setStyleSheet("font-size:24px;font-weight:600;color:#e2ecfa;border:none;");
        auto *detail = new QLabel(subtitle, header);
        detail->setWordWrap(true);
        detail->setStyleSheet("color:#90abc7;font-size:12px;border:none;");
        headerLayout->addWidget(heading);
        headerLayout->addWidget(detail);
        containerLayout->addWidget(header);
        if (page->layout())
            page->layout()->setContentsMargins(16, 12, page->property("noScroll").toBool() ? 16 : 6, page->property("noScroll").toBool() ? 12 : 16);
        if (!qobject_cast<QScrollArea *>(page) && !page->property("noScroll").toBool()) {
            auto *scroll = new QScrollArea;
            scroll->setFrameShape(QFrame::NoFrame);
            scroll->setWidgetResizable(true);
            scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
            scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            scroll->setWidget(page);
            page = scroll;
        }
        containerLayout->addWidget(page, 1);
        m_tabWidget->addTab(container, title);
        return container;
    };
    addPage(createApiTab(), "🔑 API Keys", "Keys for AI providers and 3D generation. Stored in system settings.");
    addPage(createAppearanceTab(), "🎨 Appearance", "Themes, panel rendering, cursors, node controls and typography. Changes apply immediately.");
    addPage(createAutosaveTab(), "💾 Autosave & Storage", "Session autosave interval and default folders for generated files.");
    addPage(createModelsTab(), "🧠 Models & AI", "Default models and generation parameters for each task.");
    addPage(createSoundTab(), "🔊 Sound", "Sound notifications for finished and failed generations.");
    addPage(createCloudTab(), "☁️ Cloud & Backup", "Local project backups and cloud synchronization.");
    addPage(createTrayTab(), "🗔 Tray & Window", "System tray behavior when closing or minimizing the window.");
    auto *shortcuts = new QWidget(this);
    shortcuts->setProperty("noScroll", true);
    auto *shortcutsLayout = new QVBoxLayout(shortcuts);
    shortcutsLayout->setContentsMargins(16, 12, 16, 12);
    addPage(shortcuts, "Горячие клавиши", "Команды по темам: назначайте основное и дополнительные сочетания, добавляйте в избранное.");
    // The page frame shows immediately with a spinner; the command list is built on the next frames.
    connect(m_tabWidget, &QTabWidget::currentChanged, shortcuts, [shortcuts, shortcutsLayout](int index) {
        if (index != 7 || shortcutsLayout->count() != 0)
            return;
        auto *loading = new QWidget(shortcuts);
        auto *loadingLayout = new QVBoxLayout(loading);
        loadingLayout->addStretch(1);
        loadingLayout->addWidget(new LoadingSpinner(loading), 0, Qt::AlignHCenter);
        auto *caption = new QLabel("Загрузка списка команд…", loading);
        caption->setStyleSheet("color:#90abc7;font-size:12px;border:none;");
        loadingLayout->addWidget(caption, 0, Qt::AlignHCenter);
        loadingLayout->addStretch(1);
        shortcutsLayout->addWidget(loading);
        QTimer::singleShot(60, shortcuts, [shortcuts, shortcutsLayout, loading] {
            auto *editor = ShortcutRegistry::instance().createEditor(shortcuts);
            shortcutsLayout->replaceWidget(loading, editor);
            loading->deleteLater();
        });
    });
    for (auto *source :
         {m_closeActionCombo, m_minimizeActionCombo}) {
        auto *grid = qobject_cast<QGridLayout *>(source->parentWidget()->layout());
        if (!grid)
            continue;
        int row, column, rowSpan, columnSpan;
        grid->getItemPosition(grid->indexOf(source), &row, &column, &rowSpan, &columnSpan);
        grid->removeWidget(source);
        auto *cards = settingChoices(source, IconType::SettingsGear, source->parentWidget(), 2);
        grid->addWidget(cards, row, column, rowSpan, columnSpan);
    }
    m_tabWidget->tabBar()->hide();
    auto *categories = new QListWidget(this);
    categories->setObjectName("settingsCategoryList");
    categories->setFixedWidth(206);
    categories->setIconSize(QSize(22, 22));
    categories->setSpacing(3);
    categories->setStyleSheet(
        "QListWidget {background:#0d1725;border:0;} QListWidget::item {padding:12px "
        "10px;border:0;border-radius:8px;color:#afc7e0;} QListWidget::item:selected "
        "{background:#075782;color:#e4f5ff;} QListWidget::item:hover {background:#172e44;}");
    const QList<IconType> icons{IconType::SettingsGear,   IconType::PalettePicker,    IconType::Save,
                                IconType::GenerationBolt, IconType::StatusToggleBars, IconType::ArchiveBox,
                                IconType::WinMinimize};
    for (int i = 0; i < m_tabWidget->count(); ++i) {
        auto *item =
            new QListWidgetItem(VectorIcons::get(icons.value(i, IconType::SettingsGear), 22, "#57bfe9"),
                                Design::plainLabel(m_tabWidget->tabText(i)), categories);
        item->setSizeHint(QSize(186, 50));
    }
    connect(categories, &QListWidget::currentRowChanged, m_tabWidget, &QTabWidget::setCurrentIndex);
    connect(m_tabWidget, &QTabWidget::currentChanged, categories,
            [categories](int row) { categories->setCurrentRow(row); });
    categories->setCurrentRow(0);
    // Wheel over the tab list switches tabs instead of scrolling the list.
    struct TabWheel final : QObject {
        QListWidget *list;
        explicit TabWheel(QListWidget *target) : QObject(target), list(target) {}
        bool eventFilter(QObject *, QEvent *event) override {
            if (event->type() != QEvent::Wheel)
                return false;
            const int delta = static_cast<QWheelEvent *>(event)->angleDelta().y();
            if (delta != 0)
                list->setCurrentRow(std::clamp(list->currentRow() + (delta > 0 ? -1 : 1), 0, list->count() - 1));
            return true;
        }
    };
    auto *tabWheel = new TabWheel(categories);
    categories->installEventFilter(tabWheel);
    categories->viewport()->installEventFilter(tabWheel);
    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    body->addWidget(categories);
    body->addWidget(m_tabWidget, 1);
    mainLayout->addLayout(body, 1);

    // Bottom Action Row
    auto *btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    m_cancelBtn = new QPushButton("Close", this);
    m_cancelBtn->setObjectName("secondaryBtn");
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(m_cancelBtn);

    btnLayout->insertWidget(0, new QLabel("Changes are applied and saved automatically", this));

    mainLayout->addLayout(btnLayout);
}

void SettingsDialog::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
#ifdef _WIN32
        ReleaseCapture();
        SendMessage(reinterpret_cast<HWND>(winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
        event->accept();
        return;
#else
        m_isDragging = true;
        m_dragPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
        event->accept();
        return;
#endif
    }
    QDialog::mousePressEvent(event);
}

void SettingsDialog::mouseMoveEvent(QMouseEvent *event) {
    if (m_isDragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragPos);
        event->accept();
        return;
    }
    QDialog::mouseMoveEvent(event);
}

void SettingsDialog::mouseReleaseEvent(QMouseEvent *event) {
    m_isDragging = false;
    QDialog::mouseReleaseEvent(event);
}

void SettingsDialog::onTestGeminiKey() {
    QString key = m_geminiKeyEdit->text().trimmed();
    if (key.isEmpty()) {
        m_geminiStatusLabel->setStyleSheet("color: #f87171;");
        m_geminiStatusLabel->setText("Please enter a Gemini API key first.");
        return;
    }

    m_geminiStatusLabel->setStyleSheet("color: #38bdf8;");
    m_geminiStatusLabel->setText("Testing connection...");

    Services::GeminiClient::instance().setApiKey(key);
    Services::GeminiClient::instance().testConnection([this](bool success, const QString &msg) {
        if (success) {
            m_geminiStatusLabel->setStyleSheet("color: #4ade80;");
            m_geminiStatusLabel->setText("✅ " + msg);
        } else {
            m_geminiStatusLabel->setStyleSheet("color: #f87171;");
            m_geminiStatusLabel->setText("❌ " + msg);
        }
    });
}

void SettingsDialog::onBrowseDownloadPath() {
    QString dir =
        QFileDialog::getExistingDirectory(this, "Select Output Directory", m_downloadPathEdit->text());
    if (!dir.isEmpty()) {
        m_downloadPathEdit->setText(dir);
        emit m_downloadPathEdit->editingFinished();
    }
}

} // namespace UI
