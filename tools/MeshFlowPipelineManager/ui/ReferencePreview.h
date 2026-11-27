#pragma once
#include <QElapsedTimer>
#include <QGroupBox>
#include <QStringList>

class QLabel;
class QListWidget;
class QTimer;

namespace MeshFlow::Ui {
// Pictures of the selected pack: the main reference large, and beside it thumbnails of the
// other references and of the pictures in !SourceFiles. A click on a thumbnail shows it
// large (the first one brings the main reference back); a double click opens the file.
class ReferencePreview final : public QGroupBox {
    Q_OBJECT
public:
    explicit ReferencePreview(QWidget* parent=nullptr);
    // Reads the pictures again; they are decoded only when the files changed.
    void showPack(const QString& root);
    QStringList images() const {return m_images;}
protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched,QEvent* event) override;
private:
    void select(int index);
    void fit();
    void loadThumbnails();
    void open(int index);
    QLabel* m_cover=nullptr;
    QLabel* m_caption=nullptr;
    QListWidget* m_grid=nullptr;
    QTimer* m_loader=nullptr;
    QElapsedTimer m_read;
    QStringList m_images;
    int m_references=0;           // the first entries are references, the rest sources
    int m_loaded=0;
    QString m_root;
    QString m_signature="-";
    QPixmap m_picture;
    int m_index=-1;
};
}
