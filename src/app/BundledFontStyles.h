#pragma once
#include <QFont>
#include <QFontDatabase>
#include <QStringList>
#include <algorithm>

namespace App::BundledFonts {
inline QString familyName(const QString& alias) {
    for(const auto* name:{"Inter","Outfit","Onest","Manrope","Golos Text","PT Root UI"}) {
        const auto family=QString::fromLatin1(name);
        if(alias.compare(family,Qt::CaseInsensitive)==0 || alias.startsWith(family+" ",Qt::CaseInsensitive))return family;
    }
    return alias;
}
inline bool variable(const QString& family) {
    for(const auto* prefix:{"Inter","Outfit","Onest","Manrope","Golos Text","PT Root UI"})
        if(family.startsWith(QLatin1String(prefix),Qt::CaseInsensitive))return true;
    return false;
}
inline int minimumWeight(const QString& family) {
    return family.startsWith("PT Root UI")?300:family.startsWith("Manrope")?200:family.startsWith("Golos Text")?400:100;
}
inline int maximumWeight(const QString& family) {
    return family.startsWith("PT Root UI")?700:family.startsWith("Manrope")?800:900;
}
inline QStringList styles(const QString& family) {
    if(!variable(family))return QFontDatabase::styles(family);
    const QStringList names={"Thin","ExtraLight","Light","Regular","Medium","SemiBold","Bold","ExtraBold","Black"};
    QStringList result;
    for(int i=0;i<names.size();++i) {
        const int weight=(i+1)*100;
        if(weight<minimumWeight(family) || weight>maximumWeight(family))continue;
        result<<names[i];
        if(family.startsWith("Inter"))result<<(i==3?QString("Italic"):names[i]+" Italic");
    }
    return result;
}
inline int styleWeight(QString style) {
    style=style.toLower().remove(' ').remove('-');
    if(style.contains("thin"))return 100;
    if(style.contains("extralight") || style.contains("ultralight"))return 200;
    if(style.contains("light"))return 300;
    if(style.contains("medium"))return 500;
    if(style.contains("semibold") || style.contains("demibold"))return 600;
    if(style.contains("extrabold") || style.contains("ultrabold"))return 800;
    if(style.contains("black") || style.contains("heavy"))return 900;
    return style.contains("bold")?700:400;
}
inline void weight(QFont& font,int value) {
    if(variable(font.family()) || value!=QFont::Normal)font.setStyleName({});
    font.setWeight(QFont::Weight(value));
    if(variable(font.family()))font.setVariableAxis("wght",float(std::clamp(value,minimumWeight(font.family()),maximumWeight(font.family()))));
}
}
