#pragma once
#include "app/VectorIcons.h"
#include <QColor>
#include <QIcon>
#include <QString>

class QApplication;

namespace MeshFlow::Ui {
// MeshFlow shares PM2's navy palette and interface icons.
namespace Theme {
inline const QColor accent{"#00d2ff"};
inline const QColor accentStrong{"#007dbd"};
inline const QColor text{"#d6e4f5"};
inline const QColor muted{"#9db2cb"};
inline const QColor ok{"#34d399"};
inline const QColor warning{"#f5b84b"};
inline const QColor error{"#f0687a"};
inline const QColor idle{"#839bb5"};
QString styleSheet();
void apply(QApplication& app);
QIcon icon(const QString& key,int size=18,const QString& color=QStringLiteral("#a6bdd7"));
UI::IconType iconType(const QString& key);
}
}
