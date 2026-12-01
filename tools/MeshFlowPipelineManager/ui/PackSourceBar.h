#pragma once
#include <QWidget>

class QComboBox;
class QLabel;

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
    // The magnifier: type part of a pack name (or paste a path) to find a pack.
    void startSearch();
    void reloadPacks();                    // re-read the pack folders of the library
protected:
    bool eventFilter(QObject* watched,QEvent* event) override;
signals:
    void rootChanged(const QString& root); // the user typed, browsed or cleared the folder
    void newPackRequested();               // "New pack": create one from a source ZIP
private:
    void commit(const QString& text);
    // Outside a search the field is read-only and a click on it opens the pack list.
    void setSearching(bool searching);
    void openFolder();
    void openLibrary();
    void chooseLibrary();
    void updateState();
    void showRoot();
    // The folder a typed or picked text stands for: a pack name of the library or a path.
    QString resolve(const QString& text) const;
    QComboBox* m_edit=nullptr;
    QWidget* m_open=nullptr;
    QLabel* m_status=nullptr;      // Blender phases of the selected pack
    QString m_root;
    QString m_library;
    bool m_searching=false;
};
}
