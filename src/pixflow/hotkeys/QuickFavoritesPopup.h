#pragma once

#include <QMenu>
#include <QPoint>
#include <QWidget>

namespace QuickCanvas {

class QuickFavoritesPopup : public QMenu {
    Q_OBJECT

public:
    explicit QuickFavoritesPopup(QWidget* parent = nullptr);
    ~QuickFavoritesPopup() override = default;

    static void showAtCursor(QWidget* parent = nullptr);

private:
    void populate();
};

} // namespace QuickCanvas
