#pragma once
#include "BundledFontStyles.h"
#include <QTreeWidget>
#include <QComboBox>
#include <QFontDatabase>
#include <QHeaderView>
#include <QSignalBlocker>
#include <QRegularExpression>

namespace UI {
// Family selection remains a compact list; each family owns its real Qt font styles.
class FontSettingsList final:public QTreeWidget {
public:
    FontSettingsList(QComboBox* families,QComboBox* style,QWidget* parent):QTreeWidget(parent),m_families(families),m_style(style) {
        setObjectName("fontSettingsList");setHeaderLabels({"Семейство шрифта","Начертание"});
        setRootIsDecorated(true);setMinimumHeight(290);setMaximumHeight(380);
        header()->setSectionResizeMode(0,QHeaderView::Stretch);header()->setSectionResizeMode(1,QHeaderView::Interactive);
        header()->resizeSection(1,280);header()->setMinimumSectionSize(200);
        const QStringList groups={"Без засечек","С засечками","Моноширинные","Акцидентные"};
        for(const auto& name:groups){auto* item=new QTreeWidgetItem(this,{name});item->setFlags(Qt::ItemIsEnabled);m_groups<<item;}
        for(int index=0;index<families->count();++index) {
            const auto family=families->itemText(index);
            const int category=QFontDatabase::isFixedPitch(family)?2:family.contains(QRegularExpression("Serif|Times|Georgia|Garamond|Baskerville|Cambria|Literata|Slab",QRegularExpression::CaseInsensitiveOption))?1:
                family.contains(QRegularExpression("Outfit|Display|Bebas|Oswald|Impact",QRegularExpression::CaseInsensitiveOption))?3:0;
            auto* item=new QTreeWidgetItem(m_groups[category],{family});item->setData(0,Qt::UserRole,index);
            QFont preview(family);preview.setPointSizeF(10);item->setFont(0,preview);
            auto* styles=new QComboBox(this);styles->setObjectName("fontFamilyStyles");styles->setToolTip("Начертание шрифта "+family);
            auto choices=App::BundledFonts::styles(family);if(choices.isEmpty())choices<<"Regular";
            styles->addItems(choices);styles->setMinimumWidth(200);styles->setMinimumHeight(36);
            styles->setStyleSheet("QComboBox#fontFamilyStyles {padding:4px 10px;min-height:26px;}");
            item->setSizeHint(0,QSize(0,48));item->setSizeHint(1,QSize(240,48));
            styles->setCurrentText(choices.contains("Regular")?"Regular":choices.front());
            setItemWidget(item,1,styles);m_rows<<item;m_selectors<<styles;
            connect(styles,&QComboBox::currentTextChanged,this,[this,index,item](const QString& value){
                if(m_syncing)return;
                setCurrentItem(item);m_families->setCurrentIndex(index);setStyle(value);
            });
        }
        for(auto* group:m_groups){group->setHidden(group->childCount()==0);group->setExpanded(true);}
        connect(this,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){
            if(m_syncing || !item || !item->parent())return;
            const auto index=item->data(0,Qt::UserRole).toInt();m_families->setCurrentIndex(index);
            const auto row=m_rows.indexOf(item);if(row>=0)setStyle(m_selectors[row]->currentText());
        });
        connect(families,&QComboBox::currentIndexChanged,this,[this]{sync();});
        connect(style,&QComboBox::currentTextChanged,this,[this]{sync();});sync();
    }
private:
    QComboBox* m_families;QComboBox* m_style;bool m_syncing=false;
    QList<QTreeWidgetItem*> m_groups,m_rows;QList<QComboBox*> m_selectors;
    void setStyle(const QString& value) {
        if(m_style->findText(value)<0)m_style->addItem(value);
        m_style->setCurrentText(value);
    }
    void sync() {
        if(m_syncing)return;m_syncing=true;
        for(int i=0;i<m_rows.size();++i)if(m_rows[i]->data(0,Qt::UserRole).toInt()==m_families->currentIndex()) {
            setCurrentItem(m_rows[i]);const auto value=m_style->currentText();
            if(m_selectors[i]->findText(value)>=0)m_selectors[i]->setCurrentText(value);
            break;
        }
        m_syncing=false;
    }
};
}
