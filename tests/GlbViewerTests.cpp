#include "modelviewer/GlbProjection.h"
#include "modelviewer/GlbViewport.h"
#include "imageviewer/ImageViewerWindow.h"
#include "../tools/MeshFlowPipelineManager/ui/SourceAssetPreview.h"
#include <QApplication>
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QtEndian>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class Condition> bool waitFor(Condition condition) {
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed()<5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(2);
    }
    return condition();
}

QRect silhouette(const QImage& frame, const QColor& background) {
    QRect result;
    for (int y=0; y<frame.height(); ++y) for (int x=0; x<frame.width(); ++x) {
        const auto pixel = frame.pixelColor(x,y);
        if (std::abs(pixel.red()-background.red())+std::abs(pixel.green()-background.green())+
            std::abs(pixel.blue()-background.blue())>5) result |= QRect(x,y,1,1);
    }
    return result;
}

QByteArray glb(bool badAccessor = false) {
    const float vertices[]{
        -.5f,-.5f,0.f,0.f,1.f,
        0.f,.55f,0.f,.5f,0.f,
        .5f,-.5f,0.f,1.f,1.f
    };
    QByteArray bin(reinterpret_cast<const char*>(vertices),sizeof(vertices));
    QImage red(2,2,QImage::Format_RGBA8888);
    red.fill(QColor(250,24,12));
    QBuffer buffer(&bin);
    buffer.open(QIODevice::Append);
    require(red.save(&buffer,"PNG"),"texture fixture");
    buffer.close();
    const int paintSize = int(bin.size()) - sizeof(vertices);
    while (bin.size()%4) bin.append('\0');
    auto root = QJsonDocument::fromJson(R"({
        "asset":{"version":"2.0"},"scene":0,
        "scenes":[{"nodes":[0,1]}],
        "nodes":[{"mesh":0},{"translation":[2,0,0],"children":[2]},{"mesh":0,"scale":[-1,1,1]}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0}]}],
        "accessors":[
            {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
            {"bufferView":0,"byteOffset":12,"componentType":5126,"count":3,"type":"VEC2"}
        ],
        "bufferViews":[{"buffer":0,"byteLength":60,"byteStride":20}],
        "materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicFactor":0}}],
        "textures":[{"source":0}],"images":[{"bufferView":1,"mimeType":"image/png"}]
    })").object();
    auto views=root["bufferViews"].toArray();
    views.append(QJsonObject{{"buffer",0},{"byteOffset",int(sizeof(vertices))},{"byteLength",paintSize}});
    root["bufferViews"]=views;
    root["buffers"]=QJsonArray{QJsonObject{{"byteLength",bin.size()}}};
    if (badAccessor) {
        auto accessors=root["accessors"].toArray();
        auto positions=accessors[0].toObject();
        positions["count"]=99; // Accessor exceeds its buffer view.
        accessors[0]=positions;
        root["accessors"]=accessors;
    }
    auto json=QJsonDocument(root).toJson(QJsonDocument::Compact);
    while (json.size()%4) json.append(' ');
    QByteArray bytes;
    const auto word=[&bytes](quint32 value) {
        char data[4];
        qToLittleEndian(value,data);
        bytes.append(data,sizeof(data));
    };
    word(0x46546c67);word(2);word(quint32(12+8+json.size()+8+bin.size()));
    word(quint32(json.size()));word(0x4e4f534a);bytes+=json;
    word(quint32(bin.size()));word(0x004e4942);bytes+=bin;
    return bytes;
}

void write(const QString& path,const QByteArray& bytes) {
    QFile file(path);
    require(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size(),"write fixture");
}
}

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    try {
        QTemporaryDir directory;
        require(directory.isValid(),"temporary test directory");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,directory.path());

        std::cerr << "Checking projection\n";
        const auto cube=Services::GlbModelLoader::createCubeMesh();
        Services::GlbRenderOptions options;
        options.yaw=0;options.pitch=0;
        options.width=340;options.height=240;
        const auto square=silhouette(Services::GlbModelLoader::renderMesh(*cube,options),options.backgroundColor);
        require(square.width()>60 && std::abs(square.width()-square.height())<=2,"front cube projection isn't square");
        options.yaw=90;options.width=240;options.height=340;
        const auto rotated=silhouette(Services::GlbModelLoader::renderMesh(*cube,options),options.backgroundColor);
        require(std::abs(rotated.width()-square.width())<=2 && std::abs(rotated.height()-square.height())<=2,
                "cube changed proportions after a quarter turn or viewport aspect change");
        options.perspective=true;options.distance=.8f;
        require(!silhouette(Services::GlbModelLoader::renderMesh(*cube,options),options.backgroundColor).isEmpty(),
                "perspective near-camera protection");
        options.perspective=false; options.distance=2.5f; options.yaw=0;
        const auto gpu=ModelViewer::renderGpu(*cube,options);
        std::cout << (gpu.isNull()?"CPU fallback":"Direct3D 11") << " rendering verified by test\n";

        std::cerr << "Checking parser and textures\n";
        QString error;
        const auto bytes=glb();
        const auto parsed=Services::GlbModelLoader::parseGlb(bytes,"fixture",&error);
        require(parsed && parsed->vertices.size()==6 && parsed->triangles.size()==2,"hierarchy, mirrored instance and stride");
        require(!parsed->materials[0].baseTexture.isNull() && parsed->vertices[2].uv.x()==1.f,"embedded texture and UV");
        require(parsed->triangles[0].faceNormal.z() < -.9f && parsed->triangles[1].faceNormal.z() < -.9f,
                "mirrored transform changed face orientation");
        if (!gpu.isNull()) {
            const auto textured=ModelViewer::renderGpu(*parsed,options);
            bool redPixels=false;
            for (int y=0;y<textured.height()&&!redPixels;++y)
                for (int x=0;x<textured.width()&&!redPixels;++x) {
                    const auto p=textured.pixelColor(x,y);
                    redPixels=p.red()>p.green()*2 && p.red()>p.blue()*2;
                }
            require(redPixels,"Direct3D renderer lost embedded base texture");
        }
        require(!Services::GlbModelLoader::parseGlb(glb(true),"broken",&error) && !error.isEmpty(),"invalid accessor accepted");
        require(!Services::GlbModelLoader::parseGlb(bytes.chopped(1),"truncated",&error),"truncated GLB accepted");

        const auto folder=directory.filePath("Pack/!SourceFiles/01_Rock");
        const auto other=directory.filePath("Pack/!SourceFiles/02_Sand");
        require(QDir().mkpath(folder) && QDir().mkpath(other),"asset directories");
        const auto model=folder+"/rock.glb", image=folder+"/concept.png";
        write(model,bytes);
        QImage picture(50,25,QImage::Format_RGB32);picture.fill(Qt::green);
        require(picture.save(image) && picture.save(folder+"/02_view.png") && picture.save(other+"/01_view.png"),"asset images");

        std::cerr << "Checking Image Viewer\n";
        {
            ImageViewerApp::ImageViewerWindow viewer;
            std::cerr << "Showing Image Viewer\n";
            viewer.show();
            std::cerr << "Opening GLB\n";
            viewer.openPath(model);
            auto* viewport=viewer.findChild<ModelViewer::GlbViewport*>();
            require(viewport && waitFor([&]{return viewport->isVisible() && !viewport->frame().isNull();}),"Image Viewer did not open GLB");
            viewer.openPath(image);
            require(!viewport->isVisible(),"Image Viewer did not switch back to image page");
            viewer.hide();
        }

        std::cerr << "Checking MeshFlow asset panel\n";
        {
            MeshFlow::Ui::SourceAssetPreview panel;
        panel.resize(1000,560);
        panel.show();
        panel.setPackRoot(directory.filePath("Pack"));
        auto* folders=panel.findChild<QListWidget*>("sourceAssetFolders");
        auto* thumbnails=panel.findChild<QListWidget*>("sourceAssetImages");
        auto* assetView=panel.findChild<ModelViewer::GlbViewport*>();
        require(folders && thumbnails && assetView && waitFor([&]{
            return folders->count()==2 && thumbnails->count()==2 && !assetView->frame().isNull();
        }),"MeshFlow folder did not show images and GLB");
        require(thumbnails->item(0)->text()=="Concept","concept identification");
        write(model,"invalid overwritten asset");
        require(waitFor([&]{return assetView->frame().isNull();}),"selected GLB overwrite did not refresh the preview");
        write(model,bytes);
        require(waitFor([&]{return !assetView->frame().isNull();}),"selected GLB did not recover after valid re-export");
        folders->setCurrentRow(1);
        require(waitFor([&]{return thumbnails->count()==1 && assetView->frame().isNull();}),
                "switching assets retained the previous model");
        }

        const auto original=Services::GlbModelLoader::instance().loadFile(model);
        write(model,"invalid contents with changed size");
        require(original && !Services::GlbModelLoader::instance().loadFile(model,&error) && !error.isEmpty(),
                "overwritten model reused stale cache");
        std::cerr << "PASS: GLB projection, import, Image Viewer switching and MeshFlow source assets\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
