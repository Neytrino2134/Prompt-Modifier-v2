#pragma once
#include <QFrame>
#include <QLabel>
#include <QString>

class QGroupBox;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

namespace MeshFlow::Ui {
// Small building blocks shared by the pages; styling lives in MeshFlowTheme.
enum class ChipState { Ready, Idle, Warning, Error, Busy };
QLabel* makeChip(const QString& text,ChipState state,QWidget* parent=nullptr);
void setChip(QLabel* chip,const QString& text,ChipState state);
QFrame* makeCard(QWidget* parent=nullptr);
// Title row at the top of a page: icon, title, subtitle and a status chip (returned via chipOut).
QWidget* makePageHeader(const QString& iconKey,const QString& title,const QString& subtitle,QLabel** chipOut=nullptr,QWidget* parent=nullptr);
QLabel* makeMutedLabel(const QString& text,QWidget* parent=nullptr);
// Scroll container for one fixed block of the window (page, side panel). The block itself
// never changes size with its content; only its inside scrolls.
QScrollArea* makeScrollPane(QWidget* content,QWidget* parent=nullptr);
// Puts a small button at the right end of a group box's title row (outside its layout).
void pinToTitle(QGroupBox* box,QPushButton* button);
// The mouse wheel scrolls the page instead of changing spin boxes and combo boxes that do
// not have keyboard focus (a scroll over a port field once changed the UEFN port).
void installWheelGuard(QObject* application);
}
