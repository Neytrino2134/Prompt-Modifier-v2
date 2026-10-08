#include "services/StoragePaths.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>
static void check(bool value, const char* message) { if(!value) throw std::runtime_error(message); }
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace Services::StoragePaths;
    try {
        QTemporaryDir temp; check(temp.isValid(), "temporary directory");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.filePath("settings"));
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, "PromptModifier2", "PromptModifierApp");
        check(root()==QDir::cleanPath(defaultRoot()), "default Documents root");
        const auto base=temp.filePath("storage");
        settings.setValue("storage/root_directory",base); settings.sync();
        check(root()==base,"configured root persisted");
        QString error;
        check(prepareRoot(base,&error),"all categories created");
        for(auto category:{Category::Images,Category::Projects,Category::Canvas,Category::Zip,Category::Models,Category::Screenshots})
            check(QDir(directory(category)).exists() && QFileInfo(directory(category)).fileName()==folderName(category),"category directory");
        QFile source(temp.filePath("original.webp")); check(source.open(QIODevice::WriteOnly),"fixture open");
        const QByteArray bytes("original encoded bytes\0metadata",31);
        check(source.write(bytes)==bytes.size(),"fixture write"); source.close();
        const auto first=copyFile(source.fileName(),Category::Images,&error);
        const auto second=copyFile(source.fileName(),Category::Images,&error);
        check(!first.isEmpty() && first!=second && second.endsWith("original_1.webp"),"duplicate names do not overwrite");
        for(const auto& path:{first,second}) {QFile file(path);check(file.open(QIODevice::ReadOnly) && file.readAll()==bytes,"original bytes preserved");}
        QImage image(80,60,QImage::Format_ARGB32);image.fill(Qt::cyan);
        const auto screenshot=saveImage(image,Category::Screenshots,"screenshot.png",&error);
        check(QImage(screenshot)==image,"full screenshot saved");
        check(copyFile(temp.filePath("missing.png"),Category::Images,&error).isEmpty() && !error.isEmpty(),"missing source fails");
        check(!prepareRoot("relative",&error),"relative root rejected");
        settings.setValue("storage/root_directory",source.fileName());
        check(directory(Category::Images).isEmpty(),"invalid destination fails without fallback");
        std::cout << "PASS: configured storage, all categories, original bytes, duplicate names, screenshots, failures\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
}
