#include "KeymapWidget.h"
#include "../hotkeys/AssignShortcutDialog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QHeaderView>
#include <QFileDialog>
#include <QMessageBox>
#include <QKeyEvent>
#include <QPainter>

namespace QuickCanvas {

namespace {

class KeySequenceFilterEdit : public QLineEdit {
public:
    KeySequenceFilterEdit(QWidget* parent = nullptr) : QLineEdit(parent) {
        setPlaceholderText("Нажмите клавиши для поиска...");
    }

    void setCaptureMode(bool enabled) {
        m_captureMode = enabled;
        if (!m_captureMode) {
            setPlaceholderText("Поиск по названию или описанию...");
        } else {
            setPlaceholderText("Нажмите клавиши на клавиатуре...");
        }
    }

    QKeySequence currentSequence() const { return m_sequence; }
    void clearSequence() {
        m_sequence = QKeySequence();
        clear();
    }
    std::function<void(const QKeySequence&)> onSequenceChanged;

protected:
    void keyPressEvent(QKeyEvent* event) override {
        if (!m_captureMode) {
            QLineEdit::keyPressEvent(event);
            return;
        }

        int key = event->key();
        if (key == Qt::Key_Escape || key == Qt::Key_Backspace || key == Qt::Key_Delete) {
            clearSequence();
            if (onSequenceChanged) onSequenceChanged(m_sequence);
            return;
        }

        if (key == Qt::Key_Control || key == Qt::Key_Shift ||
            key == Qt::Key_Alt || key == Qt::Key_Meta ||
            key == Qt::Key_AltGr || key == Qt::Key_unknown) {
            return;
        }

        Qt::KeyboardModifiers mods = event->modifiers();
        int keyWithModifiers = key;
        if (mods & Qt::ShiftModifier) keyWithModifiers |= Qt::ShiftModifier;
        if (mods & Qt::ControlModifier) keyWithModifiers |= Qt::ControlModifier;
        if (mods & Qt::AltModifier) keyWithModifiers |= Qt::AltModifier;
        if (mods & Qt::MetaModifier) keyWithModifiers |= Qt::MetaModifier;

        m_sequence = QKeySequence(keyWithModifiers);
        setText(m_sequence.toString(QKeySequence::NativeText));
        if (onSequenceChanged) onSequenceChanged(m_sequence);
        event->accept();
    }

private:
    bool m_captureMode{false};
    QKeySequence m_sequence;
};

} // anonymous namespace

KeymapWidget::KeymapWidget(QWidget* parent)
    : QWidget(parent) {
    setupUI();
    populateTree();

    connect(&HotkeyManager::instance(this), &HotkeyManager::shortcutChanged, this, &KeymapWidget::refreshKeymapList);
    connect(&HotkeyManager::instance(this), &HotkeyManager::quickFavoritesChanged, this, &KeymapWidget::refreshKeymapList);
    connect(&HotkeyManager::instance(this), &HotkeyManager::allShortcutsReset, this, &KeymapWidget::refreshKeymapList);
}

void KeymapWidget::setupUI() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(8);

    // ========================================================================
    // TOP BAR: Blender Mode Switcher [ Name | Key-Binding ] + Search + Category
    // ========================================================================
    auto* topBarLayout = new QHBoxLayout();
    topBarLayout->setSpacing(8);

    // Mode buttons container (Blender segmented pill button)
    auto* modeContainer = new QWidget(this);
    modeContainer->setStyleSheet(
        "QWidget { background: #0E131F; border: 1px solid #1E2738; border-radius: 6px; }"
        "QPushButton { background: transparent; border: none; padding: 5px 12px; color: #94A3B8; font-size: 11px; font-weight: 600; border-radius: 4px; }"
        "QPushButton:hover { color: #FFFFFF; }"
        "QPushButton:checked { background: #6366F1; color: #FFFFFF; font-weight: bold; }"
    );
    auto* modeLayout = new QHBoxLayout(modeContainer);
    modeLayout->setContentsMargins(2, 2, 2, 2);
    modeLayout->setSpacing(2);

    m_btnModeName = new QPushButton("Имя (Name)", modeContainer);
    m_btnModeName->setCheckable(true);
    m_btnModeName->setChecked(true);
    m_btnModeName->setCursor(Qt::PointingHandCursor);

    m_btnModeKey = new QPushButton("Клавиша (Key-Binding)", modeContainer);
    m_btnModeKey->setCheckable(true);
    m_btnModeKey->setCursor(Qt::PointingHandCursor);

    m_searchModeGroup = new QButtonGroup(this);
    m_searchModeGroup->addButton(m_btnModeName, 0);
    m_searchModeGroup->addButton(m_btnModeKey, 1);
    m_searchModeGroup->setExclusive(true);

    connect(m_searchModeGroup, &QButtonGroup::idClicked, this, &KeymapWidget::onSearchModeChanged);

    modeLayout->addWidget(m_btnModeName);
    modeLayout->addWidget(m_btnModeKey);
    topBarLayout->addWidget(modeContainer);

    // Search edit
    auto* searchEdit = new KeySequenceFilterEdit(this);
    searchEdit->setStyleSheet(
        "QLineEdit {"
        "  background-color: #121824;"
        "  border: 1px solid #232E42;"
        "  border-radius: 6px;"
        "  padding: 5px 10px;"
        "  color: #F1F5F9;"
        "  font-size: 12px;"
        "}"
        "QLineEdit:focus {"
        "  border: 1px solid #38BDF8;"
        "}"
    );
    m_searchEdit = searchEdit;

    connect(m_searchEdit, &QLineEdit::textChanged, this, &KeymapWidget::onSearchTextChanged);
    searchEdit->onSequenceChanged = [this](const QKeySequence& seq) {
        m_filterKeySequence = seq;
        populateTree();
    };

    topBarLayout->addWidget(m_searchEdit, 1);

    // Category filter combo
    m_categoryCombo = new QComboBox(this);
    m_categoryCombo->addItem("Все категории");
    for (const auto& cat : HotkeyManager::instance(this).getCategories()) {
        m_categoryCombo->addItem(cat);
    }
    m_categoryCombo->addItem("★ Только избранное");
    m_categoryCombo->setStyleSheet(
        "QComboBox {"
        "  background-color: #121824;"
        "  border: 1px solid #232E42;"
        "  border-radius: 6px;"
        "  padding: 5px 12px;"
        "  color: #F1F5F9;"
        "  font-size: 11px;"
        "}"
    );
    connect(m_categoryCombo, &QComboBox::currentIndexChanged, this, &KeymapWidget::onCategoryFilterChanged);
    topBarLayout->addWidget(m_categoryCombo);

    mainLayout->addLayout(topBarLayout);

    // ========================================================================
    // TREE WIDGET (Blender Tree Style)
    // ========================================================================
    m_treeWidget = new QTreeWidget(this);
    m_treeWidget->setHeaderLabels({"Действие", "Быстрое избранное", "Горячая клавиша", "Действия"});
    m_treeWidget->setHeaderHidden(false);
    m_treeWidget->setRootIsDecorated(true);
    m_treeWidget->setAlternatingRowColors(true);
    m_treeWidget->setAnimated(true);

    m_treeWidget->setStyleSheet(
        "QTreeWidget {"
        "  background-color: #0B0E14;"
        "  alternate-background-color: #0E131F;"
        "  border: 1px solid #1E2738;"
        "  border-radius: 6px;"
        "  color: #E2E8F0;"
        "  font-family: 'Segoe UI', sans-serif;"
        "  font-size: 12px;"
        "  outline: none;"
        "}"
        "QTreeWidget::item {"
        "  padding: 3px 0px;"
        "  border-bottom: 1px solid #141B29;"
        "}"
        "QTreeWidget::item:hover {"
        "  background-color: #162032;"
        "}"
        "QTreeWidget::item:selected {"
        "  background-color: #1E2D4A;"
        "  color: #38BDF8;"
        "}"
        "QHeaderView::section {"
        "  background-color: #121824;"
        "  color: #94A3B8;"
        "  padding: 6px 8px;"
        "  font-weight: 600;"
        "  font-size: 11px;"
        "  border: none;"
        "  border-right: 1px solid #1E2738;"
        "  border-bottom: 1px solid #1E2738;"
        "}"
        "QScrollBar:vertical {"
        "  background: #0B0E14;"
        "  width: 10px;"
        "  margin: 0px;"
        "}"
        "QScrollBar::handle:vertical {"
        "  background: #1E2738;"
        "  min-height: 20px;"
        "  border-radius: 5px;"
        "}"
        "QScrollBar::handle:vertical:hover {"
        "  background: #38BDF8;"
        "}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
    );

    auto* header = m_treeWidget->header();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(3, QHeaderView::ResizeToContents);

    mainLayout->addWidget(m_treeWidget, 1);

    // ========================================================================
    // BOTTOM BAR: Reset All, Export, Import
    // ========================================================================
    auto* bottomLayout = new QHBoxLayout();
    bottomLayout->setSpacing(8);

    m_btnResetAll = new QPushButton("🔄 Сбросить все по умолчанию", this);
    m_btnResetAll->setStyleSheet(
        "QPushButton { background: #182232; border: 1px solid #233148; border-radius: 6px; padding: 6px 14px; color: #94A3B8; font-size: 11px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }"
    );
    connect(m_btnResetAll, &QPushButton::clicked, this, &KeymapWidget::resetAllToDefaults);

    m_btnExport = new QPushButton("📤 Экспорт...", this);
    m_btnExport->setStyleSheet(
        "QPushButton { background: #141A26; border: 1px solid #233148; border-radius: 6px; padding: 6px 14px; color: #94A3B8; font-size: 11px; }"
        "QPushButton:hover { background: #1E2D4A; color: #FFFFFF; }"
    );
    connect(m_btnExport, &QPushButton::clicked, this, &KeymapWidget::exportKeymap);

    m_btnImport = new QPushButton("📥 Импорт...", this);
    m_btnImport->setStyleSheet(
        "QPushButton { background: #141A26; border: 1px solid #233148; border-radius: 6px; padding: 6px 14px; color: #94A3B8; font-size: 11px; }"
        "QPushButton:hover { background: #1E2D4A; color: #FFFFFF; }"
    );
    connect(m_btnImport, &QPushButton::clicked, this, &KeymapWidget::importKeymap);

    bottomLayout->addWidget(m_btnResetAll);
    bottomLayout->addStretch();
    bottomLayout->addWidget(m_btnImport);
    bottomLayout->addWidget(m_btnExport);

    mainLayout->addLayout(bottomLayout);
}

void KeymapWidget::onSearchModeChanged(int id) {
    auto* customEdit = dynamic_cast<KeySequenceFilterEdit*>(m_searchEdit);
    if (id == 0) {
        m_searchMode = KeymapSearchMode::ByName;
        if (customEdit) customEdit->setCaptureMode(false);
    } else {
        m_searchMode = KeymapSearchMode::ByKeyBinding;
        if (customEdit) customEdit->setCaptureMode(true);
    }
    m_searchEdit->clear();
    m_filterKeySequence = QKeySequence();
    populateTree();
}

void KeymapWidget::onSearchTextChanged(const QString& text) {
    Q_UNUSED(text);
    if (m_searchMode == KeymapSearchMode::ByName) {
        populateTree();
    }
}

void KeymapWidget::onCategoryFilterChanged(int /*index*/) {
    populateTree();
}

void KeymapWidget::populateTree() {
    m_treeWidget->clear();

    QString filterText = m_searchEdit->text().trimmed().toLower();
    QString selectedCategory = m_categoryCombo->currentText();
    bool onlyFavorites = (selectedCategory == "★ Только избранное");

    auto categories = HotkeyManager::instance(this).getCategories();

    for (const auto& cat : categories) {
        if (selectedCategory != "Все категории" && !onlyFavorites && selectedCategory != cat) {
            continue;
        }

        auto commands = HotkeyManager::instance(this).getCommandsByCategory(cat);
        QList<CommandInfo> matchingCommands;

        for (const auto& cmd : commands) {
            if (onlyFavorites && !cmd.isQuickFavorite) {
                continue;
            }

            // Filter mode check
            if (m_searchMode == KeymapSearchMode::ByName) {
                if (!filterText.isEmpty()) {
                    bool matchName = cmd.name.toLower().contains(filterText);
                    bool matchDesc = cmd.description.toLower().contains(filterText);
                    bool matchCat = cmd.category.toLower().contains(filterText);
                    if (!matchName && !matchDesc && !matchCat) {
                        continue;
                    }
                }
            } else if (m_searchMode == KeymapSearchMode::ByKeyBinding) {
                if (!m_filterKeySequence.isEmpty()) {
                    if (cmd.currentShortcut != m_filterKeySequence) {
                        continue;
                    }
                }
            }

            matchingCommands.append(cmd);
        }

        if (matchingCommands.isEmpty()) {
            continue;
        }

        // Category Header Item
        auto* catItem = new QTreeWidgetItem(m_treeWidget);
        catItem->setText(0, QString("📁  %1 (%2)").arg(cat).arg(matchingCommands.size()));
        catItem->setFont(0, QFont("Segoe UI", 10, QFont::Bold));
        catItem->setForeground(0, QColor(56, 189, 248));
        catItem->setFirstColumnSpanned(true);

        for (const auto& cmd : matchingCommands) {
            auto* item = new QTreeWidgetItem(catItem);
            item->setText(0, cmd.name);
            item->setIcon(0, cmd.icon);
            item->setToolTip(0, cmd.description.isEmpty() ? cmd.name : cmd.description);

            // Column 1: Star toggle button (Quick Favorites)
            auto* favBtn = new QPushButton(cmd.isQuickFavorite ? "★" : "☆");
            favBtn->setFixedSize(28, 24);
            favBtn->setCursor(Qt::PointingHandCursor);
            favBtn->setToolTip(cmd.isQuickFavorite ? "Удалить из быстрого избранного (Q)" : "Добавить в быстрое избранное (Q)");
            favBtn->setStyleSheet(cmd.isQuickFavorite
                ? "QPushButton { background: transparent; border: none; color: #FBBF24; font-size: 15px; }"
                  "QPushButton:hover { color: #F59E0B; }"
                : "QPushButton { background: transparent; border: none; color: #475569; font-size: 15px; }"
                  "QPushButton:hover { color: #FBBF24; }"
            );
            connect(favBtn, &QPushButton::clicked, this, [this, cmdId = cmd.id]() {
                HotkeyManager::instance(this).toggleQuickFavorite(cmdId);
            });
            m_treeWidget->setItemWidget(item, 1, favBtn);

            // Column 2: Shortcut Button (Click to Assign)
            QString scText = cmd.currentShortcut.isEmpty() ? "—" : cmd.currentShortcut.toString(QKeySequence::NativeText);
            auto* scBtn = new QPushButton(scText);
            scBtn->setMinimumWidth(110);
            scBtn->setFixedHeight(24);
            scBtn->setCursor(Qt::PointingHandCursor);
            scBtn->setToolTip("Нажмите, чтобы изменить комбинацию клавиш");
            scBtn->setStyleSheet(
                "QPushButton {"
                "  background-color: #141C2B;"
                "  border: 1px solid #1F2E45;"
                "  border-radius: 4px;"
                "  color: #38BDF8;"
                "  font-size: 11px;"
                "  font-weight: 600;"
                "  padding: 2px 8px;"
                "}"
                "QPushButton:hover {"
                "  background-color: #1E2D4A;"
                "  border-color: #38BDF8;"
                "  color: #FFFFFF;"
                "}"
            );
            connect(scBtn, &QPushButton::clicked, this, [this, cmdId = cmd.id]() {
                AssignShortcutDialog dlg(cmdId, this);
                dlg.exec();
            });
            m_treeWidget->setItemWidget(item, 2, scBtn);

            // Column 3: Actions container (Restore / Clear)
            auto* actionsWidget = new QWidget();
            actionsWidget->setStyleSheet("background: transparent;");
            auto* actLayout = new QHBoxLayout(actionsWidget);
            actLayout->setContentsMargins(2, 0, 2, 0);
            actLayout->setSpacing(4);

            // Restore button
            auto* restoreBtn = new QPushButton("🔄");
            restoreBtn->setFixedSize(24, 22);
            restoreBtn->setCursor(Qt::PointingHandCursor);
            restoreBtn->setToolTip(QString("Сбросить по умолчанию (%1)").arg(cmd.defaultShortcut.toString(QKeySequence::NativeText)));
            restoreBtn->setEnabled(cmd.currentShortcut != cmd.defaultShortcut);
            restoreBtn->setStyleSheet(
                "QPushButton { background: #141C2B; border: 1px solid #1F2E45; border-radius: 4px; color: #94A3B8; font-size: 10px; }"
                "QPushButton:hover:enabled { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }"
                "QPushButton:disabled { color: #334155; border-color: #141A26; }"
            );
            connect(restoreBtn, &QPushButton::clicked, this, [this, cmdId = cmd.id]() {
                HotkeyManager::instance(this).resetShortcut(cmdId);
            });

            // Clear button
            auto* clearBtn = new QPushButton("✖");
            clearBtn->setFixedSize(24, 22);
            clearBtn->setCursor(Qt::PointingHandCursor);
            clearBtn->setToolTip("Удалить назначенную клавишу");
            clearBtn->setEnabled(!cmd.currentShortcut.isEmpty());
            clearBtn->setStyleSheet(
                "QPushButton { background: #141C2B; border: 1px solid #1F2E45; border-radius: 4px; color: #94A3B8; font-size: 10px; }"
                "QPushButton:hover:enabled { background: #3E1D22; color: #EF4444; border-color: #EF4444; }"
                "QPushButton:disabled { color: #334155; border-color: #141A26; }"
            );
            connect(clearBtn, &QPushButton::clicked, this, [this, cmdId = cmd.id]() {
                HotkeyManager::instance(this).clearShortcut(cmdId);
            });

            actLayout->addWidget(restoreBtn);
            actLayout->addWidget(clearBtn);

            m_treeWidget->setItemWidget(item, 3, actionsWidget);
        }

        catItem->setExpanded(true);
    }
}

void KeymapWidget::refreshKeymapList() {
    populateTree();
}

void KeymapWidget::resetAllToDefaults() {
    auto res = QMessageBox::question(this, "Сброс раскладки",
        "Сбросить все сочетания горячих клавиш к значениям по умолчанию?",
        QMessageBox::Yes | QMessageBox::No);
    if (res == QMessageBox::Yes) {
        HotkeyManager::instance(this).resetAllToDefaults();
        QMessageBox::information(this, "Готово", "Все горячие клавиши сброшены по умолчанию.");
    }
}

void KeymapWidget::exportKeymap() {
    QString path = QFileDialog::getSaveFileName(this, "Экспорт схемы горячих клавиш", "PixFlow_Keymap.json", "JSON (*.json)");
    if (!path.isEmpty()) {
        if (HotkeyManager::instance(this).exportToFile(path)) {
            QMessageBox::information(this, "Экспорт завершен", "Раскладка горячих клавиш успешно сохранена!");
        } else {
            QMessageBox::warning(this, "Ошибка", "Не удалось сохранить файл раскладки.");
        }
    }
}

void KeymapWidget::importKeymap() {
    QString path = QFileDialog::getOpenFileName(this, "Импорт схемы горячих клавиш", "", "JSON (*.json)");
    if (!path.isEmpty()) {
        if (HotkeyManager::instance(this).importFromFile(path)) {
            QMessageBox::information(this, "Импорт завершен", "Раскладка горячих клавиш успешно загружена!");
        } else {
            QMessageBox::warning(this, "Ошибка", "Не удалось прочитать файл раскладки.");
        }
    }
}

} // namespace QuickCanvas
