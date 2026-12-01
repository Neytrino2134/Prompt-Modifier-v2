#pragma once
#include <QFrame>
#include <QPoint>
#include <QString>

class QCheckBox;
class QLabel;
class QToolButton;

namespace MeshFlow::Ui {
// One Tripo view slot (front, back, left, right), like the slot of the Publisher Assistant panel:
// drag it onto another slot to exchange them, drop an image file on it, switch it off or empty it.
class TripoViewTile final : public QFrame {
    Q_OBJECT
public:
    // Tiles exchange images only within their group.
    TripoViewTile(const QString& view,const QString& group,QWidget* parent=nullptr);
    QString view() const {return m_view;}
    QString imagePath() const {return m_path;}
    bool viewEnabled() const;
    void setImage(const QString& path,bool enabled);
    void setCurrent(bool current);
    void setLocked(bool locked);
signals:
    void clicked(const QString& view);
    void swapRequested(const QString& from,const QString& to);
    void fileDropped(const QString& view,const QString& path);
    void enabledChanged(const QString& view,bool enabled);
    void chooseRequested(const QString& view,const QPoint& globalPos);
    void clearRequested(const QString& view);
protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
private:
    void paintState(bool target=false);
    void placePicture();
    QString m_view,m_group,m_path;
    QImage m_picture;
    QLabel* m_image=nullptr;
    QLabel* m_name=nullptr;
    QCheckBox* m_enabled=nullptr;
    QToolButton* m_choose=nullptr;
    QToolButton* m_clear=nullptr;
    QPoint m_press;
    bool m_current=false,m_locked=false;
};
// A scaled picture of a local image; empty when it cannot be read.
QImage tripoPreview(const QString& path,const QSize& bounds);
}
