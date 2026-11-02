#include "app/ThemePalette.h"
#pragma once
#include "UiDesign.h"
#include "PopupMotion.h"
#include "services/PromptLibrary.h"
#include <QDialog>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QGuiApplication>
#include <QPainterPath>
#include <QRegion>
#include <QPainter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QFrame>
#include <QMouseEvent>

namespace UI {

class PromptCatalogMenu final : public QDialog {
public:
    QString selection;

    explicit PromptCatalogMenu(Services::PromptLibrary& library, QWidget* parent = nullptr)
        : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint)
        , m_library(library)
    {
        setObjectName("PromptCatalogMenu");
        setAttribute(Qt::WA_TranslucentBackground);
        setStyleSheet(Design::content() +
            "QDialog#PromptCatalogMenu { background: #141f30; } QDialog#PromptCatalogMenu[canvasGlassEnabled=\"true\"] { background: transparent; } "
            "QPushButton#catalogFolderBtn { background: #142032; border: 1px solid #23374d; border-radius: 9px; text-align: left; padding: 0px; } "
            "QPushButton#catalogFolderBtn:hover { background: #1f3754; } "
            "QPushButton#catalogPromptBtn { background: #142032; border: 1px solid #23374d; border-radius: 9px; text-align: left; padding: 0px; } "
            "QPushButton#catalogPromptBtn:hover { background: #1f3754; } "
            "QPushButton#catalogBackBtn { background: #18283d; border: 1px solid #2a415d; border-radius: 7px; color: #bae6fd; font-size: 12px; font-weight: 700; padding: 6px 12px; } "
            "QPushButton#catalogBackBtn:hover { background: #233f63; border-color: #38bdf8; color: #ffffff; } "
            "QLabel { background: transparent; border: 0; } "
            "QScrollArea { background: transparent; border: 0; } "
            "QWidget#catalogScrollContent { background: transparent; }");

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(14, 14, 14, 14);
        root->setSpacing(10);

        // Header bar
        auto* headerLayout = new QHBoxLayout();
        headerLayout->setContentsMargins(0, 0, 0, 0);
        headerLayout->setSpacing(8);

        auto* titlesBox = new QVBoxLayout();
        titlesBox->setContentsMargins(0, 0, 0, 0);
        titlesBox->setSpacing(2);

        m_titleLabel = new QLabel("Каталог промптов", this);
        PopupMotion::dragHandle(this,m_titleLabel);
        m_titleLabel->setStyleSheet("font-size: 15px; font-weight: 700; color: #e0f2fe;");
        titlesBox->addWidget(m_titleLabel);

        m_pathLabel = new QLabel("Выберите промпт для добавления", this);
        PopupMotion::dragHandle(this,m_pathLabel);
        m_pathLabel->setStyleSheet("font-size: 11px; font-weight: 500; color: #7dd3fc;");
        titlesBox->addWidget(m_pathLabel);

        headerLayout->addLayout(titlesBox, 1);
        root->addLayout(headerLayout);

        // Scroll area for items
        auto* scroll = new QScrollArea(this);
        m_scroll = scroll;
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        m_scrollContent = new QWidget(scroll);
        m_scrollContent->setObjectName("catalogScrollContent");
        m_itemsLayout = new QVBoxLayout(m_scrollContent);
        m_itemsLayout->setContentsMargins(0, 2, 0, 2);
        m_itemsLayout->setSpacing(8);

        scroll->setWidget(m_scrollContent);
        root->addWidget(scroll, 1);

        resize(500, 480);
        populate("");
    }

    void navigateBack() {
        if (m_currentFolder.isEmpty()) return;
        QString parentId;
        for (const auto& item : m_library.items()) {
            if (item.id == m_currentFolder) {
                parentId = item.parent;
                break;
            }
        }
        populate(parentId);
    }

    void populate(const QString& folderId) {
        m_currentFolder = folderId;

        // Clear existing items in layout
        QLayoutItem* child;
        while ((child = m_itemsLayout->takeAt(0)) != nullptr) {
            if (child->widget()) {
                child->widget()->deleteLater();
            }
            delete child;
        }

        // The title stays; the path under it shows where we are.
        m_titleLabel->setProperty("i18nKeepText",false);
        m_titleLabel->setText("Каталог промптов");
        if (folderId.isEmpty()) {
            m_pathLabel->setProperty("i18nKeepText",false);
            m_pathLabel->setText("Все категории  ·  Корневая папка");
        } else {
            QString folderName = folderId;
            for (const auto& it : m_library.items()) {
                if (it.id == folderId) {
                    folderName = it.name;
                    break;
                }
            }
            m_pathLabel->setProperty("i18nKeepText",true);
            m_pathLabel->setText("📁  " + folderName);
        }

        QVector<int> rowHeights;
        auto items = m_library.children(folderId);
        // First entry of a sub-menu: one step back up the hierarchy.
        if (!folderId.isEmpty()) {
            auto* btn = new QPushButton(m_scrollContent);
            btn->setObjectName("catalogFolderBtn");
            btn->setCursor(Qt::PointingHandCursor);
            btn->setAutoDefault(false);
            btn->setMinimumHeight(44);btn->setMaximumHeight(44);
            auto* row = new QHBoxLayout(btn);
            row->setContentsMargins(14, 8, 14, 8);
            row->setSpacing(12);
            auto* icon = new QLabel(btn);icon->setPixmap(VectorIcons::getPixmap(IconType::ChevronLeft,20,"#38bdf8"));
            icon->setAttribute(Qt::WA_TransparentForMouseEvents);
            row->addWidget(icon);
            auto* title = new QLabel("Назад", btn);
            title->setStyleSheet("font-size: 13.5px; font-weight: 700; color: #e0f2fe;");
            title->setAttribute(Qt::WA_TransparentForMouseEvents);
            row->addWidget(title, 1);
            connect(btn, &QPushButton::clicked, this, [this] { navigateBack(); });
            m_itemsLayout->addWidget(btn);
            rowHeights.append(44);
        }
        if (items.isEmpty()) {
            auto* emptyLbl = new QLabel(folderId.isEmpty() ? "Каталог пуст" : "В этой папке нет промптов", m_scrollContent);
            emptyLbl->setAlignment(Qt::AlignCenter);
            emptyLbl->setStyleSheet("font-size: 13px; color: #64748b; padding: 20px 0;");
            m_itemsLayout->addWidget(emptyLbl);
            rowHeights.append(emptyLbl->sizeHint().height());
        } else {
            for (const auto& item : items) {
                rowHeights.append(item.folder ? 52 : 60);
                if (item.folder) {
                    auto* btn = new QPushButton(m_scrollContent);
                    btn->setObjectName("catalogFolderBtn");
                    btn->setCursor(Qt::PointingHandCursor);
                    btn->setAutoDefault(false);
                    btn->setMinimumHeight(52);

                    auto* row = new QHBoxLayout(btn);
                    row->setContentsMargins(14, 8, 14, 8);
                    row->setSpacing(12);

                    auto* icon = new QLabel(btn);icon->setPixmap(VectorIcons::getPixmap(IconType::Folder,20,"#38bdf8"));
                    icon->setStyleSheet("font-size: 18px; color: #38bdf8;");
                    icon->setAttribute(Qt::WA_TransparentForMouseEvents);
                    row->addWidget(icon);

                    auto* textBox = new QVBoxLayout();
                    textBox->setContentsMargins(0, 0, 0, 0);
                    textBox->setSpacing(2);

                    auto* title = new QLabel(item.name, btn); title->setProperty("i18nKeepText",true);
                    title->setStyleSheet("font-size: 13.5px; font-weight: 700; color: #e0f2fe;");
                    title->setAttribute(Qt::WA_TransparentForMouseEvents);
                    textBox->addWidget(title);

                    int count = m_library.children(item.id).size();
                    auto* sub = new QLabel(QString("Папка  ·  %1 элем.").arg(count), btn);
                    sub->setStyleSheet("font-size: 11px; color: #8faec9;");
                    sub->setAttribute(Qt::WA_TransparentForMouseEvents);
                    textBox->addWidget(sub);

                    row->addLayout(textBox, 1);

                    auto* arrow = new QLabel("›", btn);
                    arrow->setStyleSheet("font-size: 18px; font-weight: 700; color: #38bdf8;");
                    arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
                    row->addWidget(arrow);

                    connect(btn, &QPushButton::clicked, this, [this, id = item.id] {
                        populate(id);
                    });
                    m_itemsLayout->addWidget(btn);
                } else {
                    auto* btn = new QPushButton(m_scrollContent);
                    btn->setObjectName("catalogPromptBtn");
                    btn->setCursor(Qt::PointingHandCursor);
                    btn->setAutoDefault(false);
                    btn->setMinimumHeight(60);

                    auto* row = new QHBoxLayout(btn);
                    row->setContentsMargins(14, 8, 14, 8);
                    row->setSpacing(12);

                    auto* icon = new QLabel(btn);icon->setPixmap(VectorIcons::getPixmap(IconType::PromptDoc,20,"#a5f3fc"));
                    icon->setStyleSheet("font-size: 18px; color: #a5f3fc;");
                    icon->setAttribute(Qt::WA_TransparentForMouseEvents);
                    row->addWidget(icon);

                    auto* textBox = new QVBoxLayout();
                    textBox->setContentsMargins(0, 0, 0, 0);
                    textBox->setSpacing(3);

                    auto* title = new QLabel(item.name, btn); title->setProperty("i18nKeepText",true);
                    title->setStyleSheet("font-size: 13.5px; font-weight: 700; color: #f8fafc;");
                    title->setAttribute(Qt::WA_TransparentForMouseEvents);
                    textBox->addWidget(title);

                    QString preview = item.content.simplified();
                    if (preview.length() > 80) preview = preview.left(77) + "...";
                    if (preview.isEmpty()) preview = "Добавить этот промпт";
                    auto* sub = new QLabel(preview, btn); sub->setProperty("i18nKeepText",!item.content.isEmpty());
                    sub->setStyleSheet("font-size: 11px; color: #94a3b8;");
                    sub->setAttribute(Qt::WA_TransparentForMouseEvents);
                    textBox->addWidget(sub);

                    row->addLayout(textBox, 1);

                    auto* badge = new QLabel(btn);
                    badge->setPixmap(VectorIcons::getPixmap(IconType::Plus,18,"#38bdf8"));btn->setToolTip("Вставить промпт");
                    badge->setStyleSheet("font-size: 11px; font-weight: 600; color: #38bdf8; background: #0c4a6e; border-radius: 4px; padding: 4px 8px;");
                    badge->setAttribute(Qt::WA_TransparentForMouseEvents);
                    row->addWidget(badge);

                    connect(btn, &QPushButton::clicked, this, [this, content = item.content] {
                        selection = content;
                        accept();
                    });
                    m_itemsLayout->addWidget(btn);
                }
            }
        }
        m_itemsLayout->addStretch(1);

        // Height follows the entries, up to six rows; beyond that the list scrolls.
        int rows = 0, listHeight = 4;
        for (const int rowHeight : rowHeights) {
            if (rows == kVisibleRows) break;
            listHeight += rowHeight + (rows ? 8 : 0);
            ++rows;
        }
        m_scroll->setFixedHeight(listHeight + 2);
        m_scroll->setVerticalScrollBarPolicy(rowHeights.size() > kVisibleRows ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
        m_scroll->verticalScrollBar()->setValue(0);
        fitHeight();
    }

    void place(QPoint anchor) {
        auto* screen = QGuiApplication::screenAt(anchor);
        if (!screen) screen = QGuiApplication::primaryScreen();
        const auto area = screen->availableGeometry();
        resize(qMin(width(), area.width() - 16), qMin(height(), area.height() - 16));
        int y = anchor.y() + 8;
        if (y + height() > area.bottom() - 8) {
            y = anchor.y() - height() - 8;
        }
        // The anchor is the menu's top-left corner (left-aligned under its button).
        move(qBound(area.left() + 8, anchor.x(), area.right() - width() - 7),
             qBound(area.top() + 8, y, area.bottom() - height() - 7));
        updateMask();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        if(!property("canvasGlassEnabled").toBool()) {
            QPainter painter(this);painter.fillRect(rect(),UI::Theme::color("#141f30"));
        }
        QDialog::paintEvent(event);
    }
private:
    static constexpr int kVisibleRows = 6;
    void updateMask() {
        QPainterPath shape;
        shape.addRoundedRect(QRectF(rect()), 10, 10);
        setMask(QRegion(shape.toFillPolygon().toPolygon()));
    }
    // Resize to the content, keeping the top-left corner (and the screen edge) in place.
    void fitHeight() {
        layout()->activate();
        const int target = layout()->sizeHint().height();
        auto* screen = QGuiApplication::screenAt(geometry().center());
        if (!screen) screen = QGuiApplication::primaryScreen();
        const auto area = screen->availableGeometry();
        const int height = qMin(target, area.height() - 16);
        if (isVisible()) {
            const int top = qBound(area.top() + 8, y(), area.bottom() - height - 7);
            setGeometry(x(), top, width(), height);
        } else {
            resize(width(), height);
        }
        updateMask();
    }
    Services::PromptLibrary& m_library;
    QScrollArea* m_scroll{nullptr};
    QString m_currentFolder;
    QWidget* m_scrollContent{nullptr};
    QVBoxLayout* m_itemsLayout{nullptr};
    QLabel* m_titleLabel{nullptr};
    QLabel* m_pathLabel{nullptr};
};

} // namespace UI
