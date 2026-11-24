#pragma once
#include <QWidget>

class QLineEdit;

namespace MeshFlow::Ui {
// The one asset-pack folder of the whole pipeline (AI generation .. Marketplace). It sits in the
// pinned window header; every page works on this folder instead of keeping its own.
class PackSourceBar final : public QWidget {
    Q_OBJECT
public:
    explicit PackSourceBar(QWidget* parent=nullptr);
    QString root() const;                  // cleaned, forward slashes; empty when none
    // Sets the folder without emitting rootChanged (startup, or a vetoed change being reverted).
    void setRootSilently(const QString& root);
public slots:
    void chooseFolder();                   // folder dialog; also opened by a stage that needs a pack
signals:
    void rootChanged(const QString& root); // the user typed, browsed or cleared the folder
private:
    void commit(const QString& text);
    void openFolder();
    void updateState();
    QLineEdit* m_edit=nullptr;
    QWidget* m_open=nullptr;
    QString m_root;
};
}
