#include "IconConverterModal.h"
#include "DialogChrome.h"
#include "Localization.h"
#include "UiDesign.h"
#include "core/icon/IconConverterState.h"
#include <QCheckBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QUrl>

namespace UI {
namespace {
using State = Core::Icon::IconConverterState;
constexpr int PreviewBox = 72;

QString imageFilter() {
    return I18n::text("Images") + " (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff *.ico);;" +
           I18n::text("All files") + " (*.*)";
}

// Checkerboard under the pixels so transparency is visible; small sizes are shown
// with nearest-neighbour scaling, so what you see is exactly what gets written.
QPixmap previewPixmap(const QImage& image) {
    QPixmap pixmap(PreviewBox, PreviewBox);
    pixmap.fill(QColor("#141d2d"));
    QPainter painter(&pixmap);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#1f2b3e"));
    for (int y = 0; y < PreviewBox; y += 8)
        for (int x = 0; x < PreviewBox; x += 8)
            if (((x + y) / 8) % 2 == 0)
                painter.drawRect(x, y, 8, 8);
    if (!image.isNull()) {
        const int scale = std::max(1, PreviewBox / std::max(image.width(), image.height()));
        const QSize target = image.width() >= PreviewBox ? QSize(PreviewBox, PreviewBox) : image.size() * scale;
        const QImage drawn = image.scaled(target, Qt::KeepAspectRatio,
                                          image.width() >= PreviewBox ? Qt::SmoothTransformation : Qt::FastTransformation);
        painter.drawImage((PreviewBox - drawn.width()) / 2, (PreviewBox - drawn.height()) / 2, drawn);
    }
    return pixmap;
}
}

IconConverterModal::IconConverterModal(std::shared_ptr<Canvas::NodeEntity> node, QWidget* parent)
    : QDialog(parent), m_node(std::move(node)) {
    setWindowTitle(I18n::text("Icon Converter"));
    resize(640, 720);
    setMinimumSize(560, 560);
    setAcceptDrops(true);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* body = new QWidget(this);
    auto* column = new QVBoxLayout(body);
    column->setContentsMargins(16, 14, 16, 10);
    column->setSpacing(10);

    auto* intro = new QLabel(I18n::text("Give each size its own image, or load one master image and let the other sizes be generated from it. Drop files on a size or on the window."), body);
    intro->setWordWrap(true);
    intro->setStyleSheet("color:#8da4bf;");
    column->addWidget(intro);

    auto* sourceRow = new QHBoxLayout;
    m_sourceLabel = new QLabel(body);
    m_sourceLabel->setStyleSheet("color:#38bdf8;font-weight:600;");
    auto* loadSourceButton = new QPushButton(I18n::text("Load master..."), body);
    m_clearSource = new QPushButton(I18n::text("Clear"), body);
    sourceRow->addWidget(m_sourceLabel, 1);
    sourceRow->addWidget(loadSourceButton);
    sourceRow->addWidget(m_clearSource);
    column->addLayout(sourceRow);
    connect(loadSourceButton, &QPushButton::clicked, this, [this] { loadSource(); });
    connect(m_clearSource, &QPushButton::clicked, this, [this] {
        State::setSourcePath(*m_node, {});
        refresh();
    });

    m_sharpen = new QCheckBox(I18n::text("Sharpen generated 16-48 px sizes"), body);
    column->addWidget(m_sharpen);
    connect(m_sharpen, &QCheckBox::toggled, this, [this](bool on) {
        State::setSharpen(*m_node, on);
        refresh();
    });

    for (int size : Core::Icon::Sizes) {
        auto* rowWidget = new QFrame(body);
        rowWidget->setObjectName("iconRow");
        rowWidget->setProperty("iconSize", size);
        rowWidget->setStyleSheet("#iconRow{background:#0f1a2a;border:1px solid #263b52;border-radius:8px;}");
        auto* row = new QHBoxLayout(rowWidget);
        row->setContentsMargins(10, 8, 10, 8);
        row->setSpacing(12);
        Row entry;
        entry.size = size;
        entry.preview = new QLabel(rowWidget);
        entry.preview->setFixedSize(PreviewBox, PreviewBox);
        auto* title = new QLabel(QString("%1 x %1").arg(size), rowWidget);
        title->setStyleSheet("color:#e2ecfa;font-weight:700;font-size:14px;");
        entry.badge = new QLabel(rowWidget);
        auto* text = new QVBoxLayout;
        text->setSpacing(2);
        text->addWidget(title);
        text->addWidget(entry.badge);
        auto* load = new QPushButton(I18n::text("Load..."), rowWidget);
        entry.clear = new QPushButton(I18n::text("Reset to auto"), rowWidget);
        row->addWidget(entry.preview);
        row->addLayout(text, 1);
        row->addWidget(load);
        row->addWidget(entry.clear);
        column->addWidget(rowWidget);
        connect(load, &QPushButton::clicked, this, [this, size] { loadSlot(size); });
        connect(entry.clear, &QPushButton::clicked, this, [this, size] { assign(size, {}); });
        m_rows.insert(size, entry);
    }
    column->addStretch(1);

    auto* footer = new QHBoxLayout;
    auto* saveButton = new QPushButton(I18n::text("Save .ico..."), body);
    Design::role(saveButton, "primary");
    auto* closeButton = new QPushButton(I18n::text("Close"), body);
    footer->addStretch(1);
    footer->addWidget(closeButton);
    footer->addWidget(saveButton);
    column->addLayout(footer);
    connect(saveButton, &QPushButton::clicked, this, [this] { save(); });
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);

    root->addWidget(body, 1);
    installDialogChrome(this, root);
    Design::applyDialog(this);
    m_sharpen->setChecked(State::sharpen(*m_node));
    refresh();
}

void IconConverterModal::refresh() {
    const QString source = State::sourcePath(*m_node);
    const QStringList connected = State::connected(*m_node);
    if (!source.isEmpty())
        m_sourceLabel->setText(I18n::text("Master: ") + QFileInfo(source).fileName());
    else if (!connected.isEmpty())
        m_sourceLabel->setText(QString::number(connected.size()) + " " + I18n::text("image(s) connected to the input"));
    else
        m_sourceLabel->setText(I18n::text("No master image"));
    m_clearSource->setEnabled(!source.isEmpty());

    const auto resolved = State::resolve(*m_node);
    for (auto it = m_rows.begin(); it != m_rows.end(); ++it) {
        const auto slot = resolved.value(it.key());
        const bool explicitImage = !State::slotPath(*m_node, it.key()).isEmpty();
        it->preview->setPixmap(previewPixmap(slot.image));
        it->badge->setText(slot.image.isNull() ? I18n::text("Empty")
                           : slot.custom      ? I18n::text("Custom image")
                                              : I18n::text("Generated from master"));
        it->badge->setStyleSheet(slot.custom ? "color:#10b981;font-weight:600;" : "color:#7f93ad;");
        it->clear->setEnabled(explicitImage);
    }
}

void IconConverterModal::assign(int size, const QString& path) {
    State::setSlotPath(*m_node, size, path);
    refresh();
}

void IconConverterModal::loadSlot(int size) {
    const QString start = QFileInfo(State::slotPath(*m_node, size)).absolutePath();
    const QString file = QFileDialog::getOpenFileName(this, QString("%1 x %1").arg(size), start, imageFilter());
    if (!file.isEmpty())
        assign(size, file);
}

void IconConverterModal::loadSource() {
    const QString file = QFileDialog::getOpenFileName(this, I18n::text("Load master..."),
                                                      QFileInfo(State::sourcePath(*m_node)).absolutePath(), imageFilter());
    if (file.isEmpty())
        return;
    State::setSourcePath(*m_node, file);
    refresh();
}

void IconConverterModal::save() {
    if (!State::hasAnyImage(*m_node)) {
        QMessageBox::information(this, windowTitle(), I18n::text("Add an image first."));
        return;
    }
    QString suggested = State::lastPath(*m_node);
    if (suggested.isEmpty()) {
        const QString base = QFileInfo(State::sourcePath(*m_node)).completeBaseName();
        suggested = (base.isEmpty() ? QString("icon") : base) + ".ico";
    }
    const QString path = QFileDialog::getSaveFileName(this, I18n::text("Save .ico..."), suggested, "Icon (*.ico)");
    if (path.isEmpty())
        return;
    QString error;
    if (!State::exportIco(*m_node, path, &error)) {
        QMessageBox::warning(this, windowTitle(), error);
        return;
    }
    State::setLastPath(*m_node, path);
    m_node->markDirty();
}

void IconConverterModal::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void IconConverterModal::dropEvent(QDropEvent* event) {
    QString file;
    for (const QUrl& url : event->mimeData()->urls())
        if (url.isLocalFile() && QImageReader(url.toLocalFile()).canRead()) {
            file = url.toLocalFile();
            break;
        }
    if (file.isEmpty())
        return;
    int size = 0;
    for (QWidget* widget = childAt(event->position().toPoint()); widget && widget != this; widget = widget->parentWidget())
        if (widget->property("iconSize").isValid()) {
            size = widget->property("iconSize").toInt();
            break;
        }
    if (size)
        assign(size, file);
    else {
        State::setSourcePath(*m_node, file);
        refresh();
    }
    event->acceptProposedAction();
}
}
