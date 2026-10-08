#include "FloatingQuickToolbar.h"

namespace QuickCanvas {

FloatingQuickToolbar::FloatingQuickToolbar(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowFlags(Qt::SubWindow);
    setupUI();
}

void FloatingQuickToolbar::setupUI() {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(2);

    setStyleSheet(R"(
        QWidget {
            background-color: rgba(30, 32, 38, 0.95);
            border: 1px solid rgba(80, 85, 95, 0.6);
            border-radius: 8px;
        }
        QPushButton {
            background: transparent;
            color: #e0e0e0;
            border: none;
            border-radius: 5px;
            padding: 5px 10px;
            font-size: 12px;
            font-weight: 500;
        }
        QPushButton:hover {
            background-color: #2b394e;
            color: #ffffff;
        }
        QPushButton:pressed {
            background-color: #0078d4;
        }
    )");

    auto* btnExtract = new QPushButton("Новый слой", this);
    auto* btnCopy = new QPushButton("Копировать", this);
    auto* btnCut = new QPushButton("Вырезать", this);
    auto* btnDelete = new QPushButton("Удалить", this);
    auto* btnMore = new QPushButton("•••", this);

    connect(btnExtract, &QPushButton::clicked, this, &FloatingQuickToolbar::extractLayerRequested);
    connect(btnCopy, &QPushButton::clicked, this, &FloatingQuickToolbar::copyRequested);
    connect(btnCut, &QPushButton::clicked, this, &FloatingQuickToolbar::cutRequested);
    connect(btnDelete, &QPushButton::clicked, this, &FloatingQuickToolbar::deleteRequested);
    connect(btnMore, &QPushButton::clicked, this, &FloatingQuickToolbar::moreRequested);

    layout->addWidget(btnExtract);
    layout->addWidget(btnCopy);
    layout->addWidget(btnCut);
    layout->addWidget(btnDelete);
    layout->addWidget(btnMore);
}

} // namespace QuickCanvas
