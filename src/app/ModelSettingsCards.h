#pragma once
#include "SettingsControls.h"
#include "services/ModelCatalog.h"
#include <QResizeEvent>
#include <QRegularExpression>

namespace UI {
struct ModelCardText { QString title, description; };

inline ModelCardText modelCardText(const QString& id, bool speech) {
    if (!speech)
        for (const auto& model : Services::Models::images())
            if (model.id == id) return {model.label, model.description};
    QString title = id;
    title.replace("gpt-", "GPT ").replace("gemini-", "Gemini ");
    title.replace('-', ' ');
    const QStringList words{"terra", "sol", "luna", "astra", "flash", "lite", "pro", "preview", "mini", "transcribe"};
    for (const auto& word : words)
        title.replace(QRegularExpression("\\b" + word + "\\b"), word.left(1).toUpper() + word.mid(1));
    if (id == "whisper-1") title = "Whisper 1";
    if (speech && id == "whisper-1") return {title, "Whisper для транскрибации записей и диктовки."};
    if (speech && id.contains("mini")) return {title, "Компактная модель GPT-4o для распознавания речи."};
    if (speech && id == "gpt-4o-transcribe") return {title, "Транскрибация аудио с помощью GPT-4o."};
    if (speech) return {title, id.startsWith("gemini-")
        ? QStringLiteral("Распознавание речи и диктовка через Google Gemini.")
        : QStringLiteral("Преобразование аудио в текст через OpenAI.")};
    if (id.contains("terra")) return {title, "Визуальные задачи, работа с текстом и повседневные запросы."};
    if (id.contains("sol")) return {title, "Сложные промпты, анализ и работа с кодом."};
    if (id.contains("astra")) return {title, "Глубокий анализ и сложные задачи с рассуждением."};
    if (id.contains("luna")) return {title, "Быстрые ответы и обработка повседневных запросов."};
    if (id.contains("lite")) return {title, "Лёгкие задачи, короткие промпты и быстрые варианты."};
    if (id.contains("pro")) return {title, "Сложные инструкции, анализ и развёрнутые ответы."};
    return {title, "Создание и улучшение промптов, повседневная работа с текстом."};
}

class ModelSettingCard final : public QPushButton {
public:
    ModelSettingCard(const QString& id, bool speech, QWidget* parent) : QPushButton(parent) {
        const auto info = modelCardText(id, speech);
        setCheckable(true);
        setAutoDefault(false);
        setCursor(Qt::PointingHandCursor);
        setProperty("settingChoice", true);
        setProperty("designIconOnly", true);
        setProperty("i18nKeepText", true);
        m_id = id;
        setProperty("modelCardId", id);
        m_switchable = !speech && std::any_of(Services::Models::images().begin(), Services::Models::images().end(), [&](const auto& model) { return model.id == id; });
        setAccessibleName(info.title);
        setAccessibleDescription(id + ". " + info.description);
        setToolTip(info.title + "\n" + id + "\n" + info.description);
        setMinimumHeight(116);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(16, 16, 34, 16);
        row->setSpacing(16);
        m_icon = new QLabel(this);
        m_icon->setStyleSheet("background:transparent;");
        m_icon->setFixedSize(48, 48);
        m_icon->setAlignment(Qt::AlignCenter);
        const auto type = speech ? IconType::ModelSpeech : modelIcon(id);
        m_iconType = type;
        row->addWidget(m_icon, 0, Qt::AlignVCenter);
        auto* text = new QVBoxLayout;
        text->setSpacing(5);
        auto* heading = new QLabel(info.title, this);
        heading->setWordWrap(true);
        heading->setStyleSheet("background:transparent;color:#e2ecfa;font-size:16px;font-weight:600;");
        auto* technical = new QLabel(id, this);
        technical->setWordWrap(true);
        technical->setStyleSheet("background:transparent;color:#62c9e9;font-family:Consolas;font-size:11px;");
        auto* description = new QLabel(info.description, this);
        description->setWordWrap(true);
        description->setStyleSheet("background:transparent;color:#90abc7;font-size:12px;");
        text->addWidget(heading);
        text->addWidget(technical);
        text->addWidget(description);
        row->addLayout(text, 1);
        for (auto* label : findChildren<QLabel*>()) {
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
            label->setProperty("i18nKeepText", true);
        }
    }
protected:
    // Switch-on/off box in the bottom-right corner (image models only): switched-off models leave the node model menus.
    QRectF switchBox() const { return QRectF(width() - 32, height() - 32, 18, 18); }
    void mousePressEvent(QMouseEvent* event) override {
        if (m_switchable && event->button() == Qt::LeftButton && switchBox().adjusted(-5, -5, 5, 5).contains(event->position())) {
            Services::Models::setEnabled(m_id, !Services::Models::enabled(m_id));
            m_swallow = true;
            if (auto* top = window()) for (auto* card : top->findChildren<QPushButton*>()) if (card->property("modelCardId").toString() == m_id) card->update();
            event->accept();
            return;
        }
        QPushButton::mousePressEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (m_swallow) { m_swallow = false; event->accept(); return; }
        QPushButton::mouseReleaseEvent(event);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto accent = Theme::color("#38bdf8");
        const bool on = !m_switchable || Services::Models::enabled(m_id);
        if (!on) p.setOpacity(0.45);
        p.setPen(QPen(isChecked() || hasFocus() ? accent : Theme::color("#2c435b"), isChecked() ? 1.5 : 1));
        p.setBrush(Theme::color(isChecked() ? "#12364d" : underMouse() ? "#172f46" : "#101e30"));
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);
        p.drawPixmap(m_icon->x()+6, m_icon->y()+6, VectorIcons::getPixmap(m_iconType, 36, accent.name()));
        if (isChecked()) {
            p.setPen(QPen(accent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF{QPointF(width()-25, 19), QPointF(width()-21, 23), QPointF(width()-14, 15)});
        }
        if (m_switchable) {
            p.setOpacity(1.0);
            const auto box = switchBox();
            p.setPen(QPen(on ? accent : Theme::color("#4a6580"), 1.4));
            p.setBrush(on ? Theme::color("#0b6f96") : Theme::color("#0c1623"));
            p.drawRoundedRect(box, 4, 4);
            if (on) {
                p.setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawPolyline(QPolygonF{box.topLeft() + QPointF(4.5, 9.5), box.topLeft() + QPointF(8, 13), box.topLeft() + QPointF(14, 5.5)});
            }
        }
    }
private:
    QString m_id;
    bool m_switchable{false}, m_swallow{false};
    QLabel* m_icon;
    IconType m_iconType;
};

// Keep the original combo as the persistence source; build cards only when shown.
class ModelSettingChoices final : public QWidget {
public:
    ModelSettingChoices(QComboBox* source, bool speech, QWidget* parent)
        : QWidget(parent), m_source(source), m_speech(speech) {
        setObjectName(source->objectName() + "Cards");
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
        auto* layout = new QVBoxLayout(this);
        layout->setAlignment(Qt::AlignTop);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(12);
        source->setParent(this);
        source->hide();
    }
protected:
    void showEvent(QShowEvent* event) override {
        if (!m_built) {
            m_built = true;
            auto* buttons = new QButtonGroup(this);
            buttons->setExclusive(true);
            for (const QString& provider : {QStringLiteral("Google"), QStringLiteral("OpenAI")}) {
                QList<int> indices;
                for (int i=0; i<m_source->count(); ++i) {
                    const auto id = modelId(i);
                    if ((id.startsWith("gemini-") || id.startsWith("gpt-") || id.startsWith("whisper-")) &&
                        (id.startsWith("gemini-") == (provider == "Google"))) indices.append(i);
                }
                if (indices.isEmpty()) continue;
                auto* headingRow = new QHBoxLayout;
                auto* heading = new QLabel(provider, this);
                heading->setStyleSheet("color:#afc7e0;font-size:12px;font-weight:600;background:transparent;");
                headingRow->addWidget(heading);
                auto* separator = new QFrame(this);
                separator->setFixedHeight(1);
                separator->setStyleSheet("background:#2a4057;border:0;");
                headingRow->addWidget(separator, 1);
                static_cast<QVBoxLayout*>(layout())->addLayout(headingRow);
                auto* grid = new QGridLayout;
                grid->setSpacing(10);
                QList<QWidget*> cards;
                for (int index : indices) {
                    auto* card = new ModelSettingCard(modelId(index), m_speech, this);
                    buttons->addButton(card, index);
                    card->setChecked(index == m_source->currentIndex());
                    cards.append(card);
                }
                m_sections.append({grid, cards});
                static_cast<QVBoxLayout*>(layout())->addLayout(grid);
            }
            arrange();
            connect(buttons, &QButtonGroup::idClicked, m_source, &QComboBox::setCurrentIndex);
            connect(m_source, &QComboBox::currentIndexChanged, this, [buttons](int index) {
                if (auto* button = buttons->button(index)) button->setChecked(true);
            });
        }
        QWidget::showEvent(event);
    }
    void resizeEvent(QResizeEvent* event) override { QWidget::resizeEvent(event); arrange(); }
private:
    QString modelId(int index) const {
        const auto identifier = m_source->itemData(index).toString();
        return identifier.isEmpty() ? m_source->itemText(index) : identifier;
    }
    void arrange() {
        if (m_sections.isEmpty()) return;
        const int columns = width() >= 780 ? 2 : 1;
        if (columns == m_columns) return;
        m_columns = columns;
        for (auto& section : m_sections) {
            while (auto* item = section.grid->takeAt(0)) delete item;
            for (int i=0; i<section.cards.size(); ++i)
                section.grid->addWidget(section.cards[i], i/columns, i%columns);
            section.grid->setColumnStretch(0, 1);
            section.grid->setColumnStretch(1, columns == 2 ? 1 : 0);
        }
    }
    struct Section { QGridLayout* grid; QList<QWidget*> cards; };
    QComboBox* m_source;
    bool m_speech, m_built{false};
    int m_columns{0};
    QList<Section> m_sections;
};
}
