#pragma once
#include "app/VectorIcons.h"
#include <QColor>
#include <QIcon>
#include <QString>

class QApplication;

namespace MeshFlow::Ui {
// MeshFlow uses PM2's own design tokens (src/app/UiDesign.h: controls, tables, group
// boxes, buttons with role="primary"/"danger") in a graphite variant: the navy
// surfaces of PM2 are desaturated to neutral greys while the PM2 cyan accents stay.
namespace Theme {
inline const QColor accent{"#00d2ff"};
inline const QColor accentStrong{"#007dbd"};
inline const QColor text{"#d9dde3"};
inline const QColor muted{"#8a929c"};
inline const QColor ok{"#34d399"};
inline const QColor warning{"#f5b84b"};
inline const QColor error{"#f0687a"};
inline const QColor idle{"#7c848e"};
// Graphite version of a PM2 colour: dark blue-tinted surfaces lose their tint.
QColor graphite(const QColor& color);
QString graphiteStyleSheet(QString css);
QString styleSheet();
void apply(QApplication& app);
QIcon icon(const QString& key,int size=18,const QString& color=QStringLiteral("#aeb6c0"));
UI::IconType iconType(const QString& key);
}
}
