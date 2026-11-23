#include "services/ModelCatalog.h"
#include "services/BatchImageService.h"
#include "SpeechModelChoices.h"
#include "screenshot/ScreenshotSettingsPanel.h"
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
#include "LoadingSpinner.h"
#include <QCoreApplication>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QVariantAnimation>
#include <functional>
#include <tuple>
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
// Clickable tile used on the Home page; the whole frame acts as one button.
class HomeCard final : public QFrame {
public:
    std::function<void()> onClick;
    explicit HomeCard(QWidget *parent) : QFrame(parent) {
        setObjectName("homeCard");
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
    }
protected:
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && onClick)
            onClick();
        QFrame::mouseReleaseEvent(event);
    }
};

QLabel *iconBadge(IconType icon, int size, QWidget *parent) {
    auto *badge = new QLabel(parent);
    badge->setFixedSize(size, size);
    badge->setAlignment(Qt::AlignCenter);
    badge->setPixmap(VectorIcons::getPixmap(icon, size / 2, "#9ad8ff"));
    badge->setStyleSheet("background:#102e48;border:1px solid #304962;border-radius:10px;");
    return badge;
}

// Blocks fade in one after another each time the page becomes visible.
class StaggeredIntro final : public QObject {
public:
    QList<QWidget *> blocks;
    using QObject::QObject;
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::Show)
            play();
        return false;
    }
private:
    void play() {
        for (int i = 0; i < blocks.size(); ++i) {
            auto *block = blocks[i];
            delete block->findChild<QVariantAnimation *>("homeIntro", Qt::FindDirectChildrenOnly);
            auto *effect = new QGraphicsOpacityEffect(block);
            effect->setOpacity(0);
            block->setGraphicsEffect(effect);
            auto *animation = new QVariantAnimation(block);
            animation->setObjectName("homeIntro");
            animation->setStartValue(0.0);
            animation->setEndValue(1.0);
            animation->setDuration(320);
            animation->setEasingCurve(QEasingCurve::OutCubic);
            connect(animation, &QVariantAnimation::valueChanged, effect,
                    [effect](const QVariant &value) { effect->setOpacity(value.toReal()); });
            connect(animation, &QVariantAnimation::finished, block, [block, animation] {
                block->setGraphicsEffect(nullptr);
                animation->deleteLater();
            });
            QTimer::singleShot(i * 70, animation, [animation] { animation->start(); });
        }
    }
};

struct HomeLink {
    QWidget *page;
    IconType icon;
    QString title;
    QString hint;
    bool accent{false};
};

void fillHomePage(QWidget *home, QTabWidget *tabs, const QList<HomeLink> &links) {
    home->setStyleSheet(
        "QFrame#homeHero {background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #10263c,stop:1 #0b1624);"
        "border:1px solid #1d3a57;border-radius:14px;}"
        "QFrame#homeCard {background:#0f1d2e;border:1px solid #1d3047;border-radius:12px;}"
        "QFrame#homeCard:hover {background:#132a42;border-color:#25baf0;}"
        "QFrame#homeCard[accent=\"true\"] {border-color:#0a8fd0;}"
        "QFrame#homeStep {background:#0d1a2a;border:1px solid #1a2c42;border-radius:12px;}"
        "QLabel {background:transparent;border:none;}");
    auto *layout = static_cast<QVBoxLayout *>(home->layout());
    layout->setSpacing(14);
    auto *intro = new StaggeredIntro(home);
    home->installEventFilter(intro);

    auto *hero = new QFrame(home);
    hero->setObjectName("homeHero");
    auto *heroLayout = new QHBoxLayout(hero);
    heroLayout->setContentsMargins(22, 20, 22, 20);
    heroLayout->setSpacing(18);
    auto *logo = new QLabel(hero);
    const QPixmap appIcon(":/icons/icon.png");
    logo->setPixmap(appIcon.isNull() ? VectorIcons::getPixmap(IconType::SparkleLogo, 64, "#00d2ff")
                                     : appIcon.scaled(76, 76, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    logo->setFixedSize(80, 80);
    logo->setAlignment(Qt::AlignCenter);
    heroLayout->addWidget(logo, 0, Qt::AlignTop);
    auto *heroText = new QVBoxLayout;
    heroText->setSpacing(6);
    auto *titleRow = new QHBoxLayout;
    titleRow->setSpacing(10);
    auto *title = new QLabel(hero);
    title->setTextFormat(Qt::RichText);
    title->setText("<span style=\"color:#ffffff;font-size:26px;font-weight:700;\">Prompt</span>"
                   "<span style=\"color:#00d2ff;font-size:26px;font-weight:700;\">Modifier</span> "
                   "<span style=\"color:#38bdf8;font-size:26px;font-weight:700;\">2</span>");
    titleRow->addWidget(title);
    const QString version = QCoreApplication::applicationVersion().isEmpty()
                                ? QStringLiteral("0.1.0") : QCoreApplication::applicationVersion();
    auto *versionPill = new QLabel("v" + version, hero);
    versionPill->setStyleSheet("background:#182232;color:#9ca3af;border:1px solid #28374d;border-radius:8px;"
                               "padding:3px 10px;font-size:11px;font-family:'Consolas',monospace;");
    titleRow->addWidget(versionPill, 0, Qt::AlignVCenter);
    titleRow->addStretch(1);
    heroText->addLayout(titleRow);
    auto *about = new QLabel("Нодовый редактор для подготовки промптов и генерации текста, изображений, видео и 3D. "
                             "Собирайте цепочки из нод на холсте, запускайте их и храните результаты в истории.", hero);
    about->setWordWrap(true);
    about->setStyleSheet("color:#b6cbe2;font-size:13px;");
    heroText->addWidget(about);
    heroLayout->addLayout(heroText, 1);
    layout->addWidget(hero);
    intro->blocks << hero;

    const auto sectionTitle = [&](const QString &text) {
        auto *label = new QLabel(text, home);
        label->setStyleSheet("color:#e2ecfa;font-size:16px;font-weight:600;padding-top:4px;");
        layout->addWidget(label);
        intro->blocks << label;
    };

    sectionTitle("Как пользоваться нодовым редактором");
    const QList<std::tuple<IconType, QString, QString>> steps{
        {IconType::Plus, "1. Добавьте ноды", "Ctrl+Space открывает каталог нод. Ноды также есть в нижнем доке и в меню правого клика по холсту."},
        {IconType::SplineWire, "2. Соедините их", "Тяните провод от выхода одной ноды ко входу другой — данные передаются по связям."},
        {IconType::SettingsGear, "3. Настройте", "Заполните поля ноды: промпт, модель, параметры. Изменения сохраняются автоматически."},
        {IconType::GenerationBolt, "4. Запустите", "Запуск в ноде отправляет задачу в очередь; прогресс виден в панели Task Queue."},
        {IconType::Image, "5. Результаты", "Готовые изображения появляются в нодах вывода и в панели History."},
        {IconType::HelpQuestion, "6. Подсказки", "Кнопка справки в заголовке — полный список горячих клавиш и полезные ссылки."}};
    auto *stepsGrid = new QGridLayout;
    stepsGrid->setSpacing(10);
    for (int i = 0; i < steps.size(); ++i) {
        const auto &[icon, heading, text] = steps[i];
        auto *step = new QFrame(home);
        step->setObjectName("homeStep");
        auto *stepLayout = new QHBoxLayout(step);
        stepLayout->setContentsMargins(14, 12, 14, 12);
        stepLayout->setSpacing(12);
        stepLayout->addWidget(iconBadge(icon, 36, step), 0, Qt::AlignTop);
        auto *stepText = new QVBoxLayout;
        stepText->setSpacing(3);
        auto *stepTitle = new QLabel(heading, step);
        stepTitle->setStyleSheet("color:#e2ecfa;font-size:13px;font-weight:600;");
        auto *stepHint = new QLabel(text, step);
        stepHint->setWordWrap(true);
        stepHint->setStyleSheet("color:#90abc7;font-size:12px;");
        stepText->addWidget(stepTitle);
        stepText->addWidget(stepHint);
        stepText->addStretch(1);
        stepLayout->addLayout(stepText, 1);
        stepsGrid->addWidget(step, i / 3, i % 3);
        intro->blocks << step;
    }
    layout->addLayout(stepsGrid);

    sectionTitle("Настройки");
    auto *cardsGrid = new QGridLayout;
    cardsGrid->setSpacing(10);
    for (int i = 0; i < links.size(); ++i) {
        const auto &link = links[i];
        auto *card = new HomeCard(home);
        card->setProperty("accent", link.accent);
        card->setToolTip(link.hint);
        card->onClick = [tabs, page = link.page] { tabs->setCurrentWidget(page); };
        auto *cardLayout = new QHBoxLayout(card);
        cardLayout->setContentsMargins(16, 14, 14, 14);
        cardLayout->setSpacing(14);
        cardLayout->addWidget(iconBadge(link.icon, 46, card), 0, Qt::AlignTop);
        auto *cardText = new QVBoxLayout;
        cardText->setSpacing(4);
        auto *cardTitle = new QLabel(link.title, card);
        cardTitle->setStyleSheet("color:#e2ecfa;font-size:15px;font-weight:600;");
        auto *cardHint = new QLabel(link.hint, card);
        cardHint->setWordWrap(true);
        cardHint->setStyleSheet(QString("color:%1;font-size:12px;").arg(link.accent ? "#7fd3ff" : "#90abc7"));
        cardText->addWidget(cardTitle);
        cardText->addWidget(cardHint);
        cardText->addStretch(1);
        cardLayout->addLayout(cardText, 1);
        auto *chevron = new QLabel(card);
        chevron->setPixmap(VectorIcons::getPixmap(IconType::ChevronRight, 18, "#57bfe9"));
        cardLayout->addWidget(chevron, 0, Qt::AlignVCenter);
        for (auto *child : card->findChildren<QWidget *>())
            child->setAttribute(Qt::WA_TransparentForMouseEvents);
        cardsGrid->addWidget(card, i / 2, i % 2);
        intro->blocks << card;
    }
    layout->addLayout(cardsGrid);
    layout->addStretch(1);
}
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
        m_tabWidget->setCurrentIndex(1); // 0 is the Home page.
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
    auto *home = new QWidget;
    new QVBoxLayout(home);
    addPage(home, "🏠 Главная", "Общая информация о приложении, краткое руководство и быстрый переход к разделам настроек.");
    auto *apiPage = addPage(createApiTab(), "🔑 API Keys", "Keys for AI providers and 3D generation. Stored in system settings.");
    auto *appearancePage = addPage(createAppearanceTab(), "🎨 Appearance", "Themes, panel rendering, cursors, node controls and typography. Changes apply immediately.");
    auto *autosavePage = addPage(createAutosaveTab(), "💾 Autosave & Storage", "Session autosave interval and default folders for generated files.");
    auto *modelsPage = addPage(createModelsTab(), "🧠 Models & AI", "Default models and generation parameters for each task.");
    auto* batchPage = new QWidget(this);
    auto* batchSettings = new QVBoxLayout(batchPage);
    QSettings batchPrefs("PromptModifier2", "PromptModifierApp");
    auto& batches = Services::BatchImageService::instance();
    batchSettings->addWidget(new QLabel("Device name", batchPage));
    auto* batchName = new QLineEdit(batches.deviceName(), batchPage);
    batchName->setMaxLength(64);
    batchSettings->addWidget(batchName);
    auto* identityRow = new QHBoxLayout;
    auto* batchId = new QLineEdit(batches.deviceId(), batchPage);
    batchId->setReadOnly(true);
    auto* renewId = new QPushButton("New ID", batchPage);
    identityRow->addWidget(new QLabel("Device ID", batchPage));
    identityRow->addWidget(batchId, 1);
    identityRow->addWidget(renewId);
    batchSettings->addLayout(identityRow);
    auto* isolate = new QCheckBox("Isolate server jobs by device ID", batchPage);
    isolate->setChecked(batches.isolateDevices());
    batchSettings->addWidget(isolate);
    auto* isolationHelp = new QLabel("Turn off isolation to find tasks from other computers that use the same Gemini API key. Check server status discovers active jobs only.", batchPage);
    isolationHelp->setWordWrap(true);
    batchSettings->addWidget(isolationHelp);
    auto* deviceFilter = new QComboBox(batchPage);
    deviceFilter->addItem("This device", "current");
    deviceFilter->addItem("All devices", "all");
    for (const auto& job : batches.jobs()) {
        if (!batches.canManage(job) || job.deviceId.isEmpty() ||
            job.deviceId == batchId->text() || deviceFilter->findData(job.deviceId) >= 0) continue;
        const auto label = job.deviceName.isEmpty() ? job.deviceId : QString("%1 (%2)").arg(job.deviceName, job.deviceId);
        deviceFilter->addItem(label, job.deviceId);
    }
    const auto savedFilter = batchPrefs.value("batch/deviceFilter", "current").toString();
    if (deviceFilter->findData(savedFilter) < 0) deviceFilter->addItem(savedFilter, savedFilter);
    deviceFilter->setCurrentIndex(deviceFilter->findData(savedFilter));
    batchSettings->addWidget(new QLabel("Device filter", batchPage));
    batchSettings->addWidget(deviceFilter);
    auto* statusFilter = new QComboBox(batchPage);
    statusFilter->addItems({"Active", "Finished", "All statuses"});
    statusFilter->setCurrentIndex(std::clamp(batchPrefs.value("batch/statusFilter", 0).toInt(), 0, 2));
    batchSettings->addWidget(new QLabel("Status filter", batchPage));
    batchSettings->addWidget(statusFilter);
    batchSettings->addStretch();
    auto saveBatch = [batchName, isolate, deviceFilter, statusFilter](bool renew) {
        QSettings prefs("PromptModifier2", "PromptModifierApp");
        prefs.setValue("batch/deviceFilter", deviceFilter->currentData());
        prefs.setValue("batch/statusFilter", statusFilter->currentIndex());
        Services::BatchImageService::instance().setDeviceSettings(batchName->text(), isolate->isChecked(), renew);
    };
    connect(batchName, &QLineEdit::editingFinished, batchPage, [saveBatch] { saveBatch(false); });
    connect(isolate, &QCheckBox::toggled, batchPage, [saveBatch] { saveBatch(false); });
    connect(deviceFilter, &QComboBox::currentIndexChanged, batchPage, [saveBatch] { saveBatch(false); });
    connect(statusFilter, &QComboBox::currentIndexChanged, batchPage, [saveBatch] { saveBatch(false); });
    connect(renewId, &QPushButton::clicked, batchPage, [batchPage, batchId, saveBatch] {
        if (QMessageBox::question(batchPage, "Change Batch device ID",
                                  "New submissions will use a new ID. Jobs keep their original device IDs. Continue?")
            != QMessageBox::Yes) return;
        saveBatch(true);
        batchId->setText(Services::BatchImageService::deviceId());
    });
    auto* batchSettingsPage = addPage(batchPage, "Batch Jobs", "Device identity, server isolation and task filters.");
    auto *soundPage = addPage(createSoundTab(), "🔊 Sound", "Sound notifications for finished and failed generations.");
    auto *cloudPage = addPage(createCloudTab(), "☁️ Cloud & Backup", "Local project backups and cloud synchronization.");
    auto *trayPage = addPage(createTrayTab(), "🗔 Tray & Window", "System tray behavior when closing or minimizing the window.");
    auto *screenshotsPage = addPage(new ScreenshotTool::ScreenshotSettingsPanel, "📷 ScreenShots", "Горячие клавиши, дисплей для снимка экрана и папка сохранения скриншотов.");
    auto *shortcuts = new QWidget(this);
    shortcuts->setProperty("noScroll", true);
    auto *shortcutsLayout = new QVBoxLayout(shortcuts);
    shortcutsLayout->setContentsMargins(16, 12, 16, 12);
    auto *shortcutsPage = addPage(shortcuts, "Горячие клавиши", "Команды по темам: назначайте основное и дополнительные сочетания, добавляйте в избранное.");
    fillHomePage(home, m_tabWidget,
                 {{apiPage, IconType::SettingsGear, "API ключи", "Нужны для работы приложения: генерация текста, изображений и 3D через Gemini, OpenAI и Tripo.", true},
                  {appearancePage, IconType::PalettePicker, "Внешний вид", "Темы, стекло панелей, курсоры, размеры кнопок нод и шрифты."},
                  {modelsPage, IconType::GenerationBolt, "Модели и AI", "Модели по умолчанию и параметры генерации для каждой задачи."},
                  {batchSettingsPage, IconType::ArchiveBox, "Batch Jobs", "Имя и ID устройства, изоляция и фильтры пакетных задач."},
                  {shortcutsPage, IconType::Lines, "Горячие клавиши", "Сочетания для команд, пресеты и Quick Favorites (клавиша Q)."},
                  {autosavePage, IconType::Save, "Автосохранение и хранилище", "Интервал автосохранения сессии и папки для сгенерированных файлов."},
                  {soundPage, IconType::StatusToggleBars, "Звук и уведомления", "Уведомления и звуки о завершении и ошибках генерации."},
                  {cloudPage, IconType::ArchiveBox, "Облако и резервные копии", "Локальные бэкапы проектов и синхронизация."},
                  {trayPage, IconType::WinMinimize, "Трей и окно", "Поведение приложения при закрытии и сворачивании окна."},
                  {screenshotsPage, IconType::FullscreenBox, "ScreenShots", "Клавиши снимков, дисплей для полного экрана и папка скриншотов."}});
    // The page frame shows immediately with a spinner; the command list is built on the next frames.
    connect(m_tabWidget, &QTabWidget::currentChanged, shortcuts, [this, shortcuts, shortcutsLayout, shortcutsPage](int index) {
        if (index != m_tabWidget->indexOf(shortcutsPage) || shortcutsLayout->count() != 0)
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
    const QList<IconType> icons{IconType::HomeHouse,      IconType::SettingsGear,     IconType::PalettePicker,
                                IconType::Save,           IconType::GenerationBolt,   IconType::StatusToggleBars,
                                IconType::ArchiveBox,     IconType::WinMinimize,      IconType::Lines};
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
