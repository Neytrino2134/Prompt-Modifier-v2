#pragma once
#include <QGroupBox>
#include <QStringList>

class QLabel;
class QListWidget;

namespace MeshFlow::Ui {
// Cover of the selected pack: its reference images (<folder>_REF_NN) as one large picture
// with a strip of thumbnails. A double click opens the file.
class ReferencePreview final : public QGroupBox {
    Q_OBJECT
public:
    explicit ReferencePreview(QWidget* parent=nullptr);
    // Reads the references again; pictures are decoded only when the files changed.
    void showPack(const QString& root);
    QStringList images() const {return m_images;}
protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched,QEvent* event) override;
private:
    void select(int index);
    void fit();
    QLabel* m_cover=nullptr;
    QLabel* m_caption=nullptr;
    QListWidget* m_strip=nullptr;
    QStringList m_images;
    QString m_signature="-";
    QPixmap m_picture;
    int m_index=-1;
};
}
