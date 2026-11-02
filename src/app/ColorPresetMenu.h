#pragma once
#include <QColor>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QWidgetAction>
#include <optional>

namespace UI {

// Compact colour picker popup: 16 preset swatches and one HEX field (Enter applies it).
inline std::optional<QColor> pickPresetColor(QWidget *parent, const QPoint &globalPos, const QColor &current) {
    static const char *presets[] = {"#ffffff", "#e2e8f0", "#94a3b8", "#475569", "#ef4444", "#f97316",
                                    "#f59e0b", "#eab308", "#84cc16", "#22c55e", "#14b8a6", "#06b6d4",
                                    "#3b82f6", "#6366f1", "#a855f7", "#ec4899"};
    std::optional<QColor> result;
    QMenu menu(parent);
    auto *holder = new QWidget(&menu);
    auto *grid = new QGridLayout(holder);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setSpacing(6);
    for (int i = 0; i < 16; ++i) {
        auto *swatch = new QPushButton(holder);
        swatch->setFixedSize(24, 24);
        swatch->setCursor(Qt::PointingHandCursor);
        swatch->setStyleSheet(QString("QPushButton{background:%1;border:1px solid #304962;border-radius:5px;}"
                                      "QPushButton:hover{border:2px solid #38bdf8;}").arg(presets[i]));
        QObject::connect(swatch, &QPushButton::clicked, &menu, [&result, &menu, color = QColor(presets[i])] {
            result = color;
            menu.close();
        });
        grid->addWidget(swatch, i / 8, i % 8);
    }
    auto *hex = new QLineEdit(current.isValid() ? current.name() : QStringLiteral("#ffffff"), holder);
    hex->setMaxLength(7);
    hex->setPlaceholderText("#RRGGBB");
    hex->setValidator(new QRegularExpressionValidator(QRegularExpression("^#?[0-9a-fA-F]{0,6}$"), hex));
    hex->setStyleSheet("QLineEdit{background:#0f1520;color:#e2eef9;border:1px solid #304962;border-radius:5px;padding:3px 6px;}"
                       "QLineEdit:focus{border:1px solid #38bdf8;}");
    QObject::connect(hex, &QLineEdit::returnPressed, &menu, [&result, &menu, hex] {
        const QString text = hex->text().startsWith('#') ? hex->text() : "#" + hex->text();
        const QColor color(text);
        if (!color.isValid())
            return;
        result = color;
        menu.close();
    });
    grid->addWidget(hex, 2, 0, 1, 8);
    QWidgetAction action(&menu);
    action.setDefaultWidget(holder);
    menu.addAction(&action);
    menu.exec(globalPos);
    return result;
}

} // namespace UI
