// MeshFlow core tests. Every test builds a tiny synthetic project in a temporary folder.
#include "core/McpAdapter.h"
#include "core/PlannedTools.h"
#include "core/ToolDispatcher.h"
#include "modules/PackageBuilder/ArchiveValidator.h"
#include "modules/PackageBuilder/ExclusionRules.h"
#include "modules/PackageBuilder/PackageBuilderTools.h"
#include "modules/PackageBuilder/PackagePresets.h"
#include "modules/PackageBuilder/PackageScanner.h"
#include <QCryptographicHash>
#include <QDirIterator>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QtTest>

using namespace MeshFlow;
using namespace MeshFlow::Package;

namespace {
void writeFile(const QString& path,const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly),qPrintable(path));
    file.write(data);
}
QByteArray pseudoRandom(int size,quint32 seed) {
    QByteArray data(size,Qt::Uninitialized);
    quint32 x=seed;
    for(int i=0;i<size;++i){x=x*1664525u+1013904223u;data[i]=char(x>>24);}
    return data;
}
// Desert_Stones/{Blender,ZBrush,FBX,GLB,Unreal/DesertStonesProject,Previews} + junk that must be excluded.
QString makeProject(const QString& base,const QString& name=QStringLiteral("Desert_Stones")) {
    const QString root=QDir(base).filePath(name);
    writeFile(root+"/Blender/desert_stones.blend","BLENDER-v300");
    writeFile(root+"/Blender/desert_stones.blend1","backup");
    writeFile(root+"/ZBrush/stones.ztl","ZTL");
    writeFile(root+"/FBX/stone_01.fbx",pseudoRandom(200000,1));
    writeFile(root+"/FBX/Textures/stone_01_BaseColor.png",pseudoRandom(5000,2));
    writeFile(root+"/FBX/cache.tmp","temp");
    writeFile(root+"/FBX/.git/HEAD","ref");
    writeFile(root+"/GLB/stone_01.glb","glTF");
    const QString ue=root+"/Unreal/DesertStonesProject";
    writeFile(ue+"/DesertStonesProject.uproject","{}");
    writeFile(ue+"/Config/DefaultEngine.ini","[x]");
    writeFile(ue+"/Content/Stones/SM_Stone.uasset","uasset");
    writeFile(ue+"/Content/Saved/KeepMe.uasset","user folder named Saved inside Content");
    writeFile(ue+"/Plugins/StoneTools/StoneTools.uplugin","{}");
    writeFile(ue+"/Plugins/StoneTools/Binaries/Win64/StoneTools.dll","MZ");
    writeFile(ue+"/Plugins/StoneTools/Intermediate/Build/x.obj","obj");
    writeFile(ue+"/Saved/Logs/log.txt","log");
    writeFile(ue+"/Intermediate/ProjectFiles/a.vcxproj","proj");
    writeFile(ue+"/DerivedDataCache/a.ddc","ddc");
    writeFile(root+"/Previews/preview_01.png",pseudoRandom(3000,3));
    writeFile(root+"/Output/old_archive.zip","not a real archive");
    return root;
}
QMap<QString,QByteArray> hashTree(const QString& root) {
    QMap<QString,QByteArray> hashes;
    QDirIterator it(root,QDir::Files|QDir::Hidden|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);
    while(it.hasNext()) {
        const QString path=it.next();
        QFile f(path);
        if(f.open(QIODevice::ReadOnly))hashes.insert(QDir(root).relativeFilePath(path),QCryptographicHash::hash(f.readAll(),QCryptographicHash::Sha256)+QByteArray::number(QFileInfo(path).lastModified().toMSecsSinceEpoch()));
    }
    return hashes;
}
QStringList partialFiles(const QString& folder) {
    QStringList found;
    QDirIterator it(folder,{"*"+ExclusionRules::temporarySuffix()},QDir::Files|QDir::Hidden,QDirIterator::Subdirectories);
    while(it.hasNext())found<<it.next();
    return found;
}
const DetectedPackage* packageOf(const ScanResult& r,const QString& key) {
    for(const auto& p:r.packages)if(p.category==key)return &p;
    return nullptr;
}
}

class MeshFlowTests : public QObject {
    Q_OBJECT
    ToolRegistry registry;
    PathPolicy policy;
    std::unique_ptr<ToolDispatcher> dispatcher;
private slots:
    void initTestCase() {
        Package::registerTools(registry);
        registerPlannedTools(registry);
        dispatcher=std::make_unique<ToolDispatcher>(registry,policy);
    }

    void exclusionPatterns() {
        ExclusionRules rules(defaultExclusions());
        QVERIFY(rules.excludesDirectory(".git"));
        QVERIFY(rules.excludesDirectory("Textures/.git"));
        QVERIFY(rules.excludesDirectory("a/b/__pycache__"));
        QVERIFY(rules.excludesFile("scene.blend1"));
        QVERIFY(rules.excludesFile("sub/x.TMP"));
        QVERIFY(!rules.excludesFile("scene.blend"));
        QVERIFY(!rules.excludesFile("Saved"));          // "Saved/" is a folder rule only
        QVERIFY(rules.excludesFile("a.zip"+ExclusionRules::temporarySuffix()));
        ExclusionRules off(defaultExclusions(),false);
        QVERIFY(!off.excludesFile("scene.blend1"));
        QVERIFY(off.excludesFile("a.zip"+ExclusionRules::temporarySuffix())); // own partial files always
        ExclusionRules custom({"# comment","Unreal/Saved/","*.psd",""});
        QCOMPARE(custom.patterns().size(),2);
        QVERIFY(custom.excludesDirectory("Unreal/Saved"));
        QVERIFY(!custom.excludesDirectory("Other/Saved"));
        QVERIFY(custom.excludesFile("layers/paint.PSD"));
    }

    void unrealProtection() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        auto rules=ExclusionRules(defaultExclusions()+QStringList{"*.uproject","Content/","Binaries/"});
        rules.protectUnrealProjects(root+"/Unreal");
        QVERIFY(rules.excludesDirectory("DesertStonesProject/Saved"));
        QVERIFY(rules.excludesDirectory("DesertStonesProject/Intermediate"));
        QVERIFY(rules.excludesDirectory("DesertStonesProject/DerivedDataCache"));
        QVERIFY(!rules.excludesDirectory("DesertStonesProject/Content"));
        QVERIFY(!rules.excludesDirectory("DesertStonesProject/Content/Saved"));
        QVERIFY(!rules.excludesFile("DesertStonesProject/DesertStonesProject.uproject"));
        QVERIFY(!rules.excludesDirectory("DesertStonesProject/Plugins"));
        QVERIFY(rules.excludesDirectory("DesertStonesProject/Plugins/StoneTools/Intermediate"));
        QVERIFY(!rules.excludesFile("DesertStonesProject/Config/x.tmp")); // file rules never apply in Unreal
    }

    void scannerFindsCategories() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        BuildSettings settings;
        settings.projectRoot=root;
        settings.exclusions=defaultExclusions();
        const auto result=PackageScanner::scan(settings);
        QCOMPARE(result.projectName,QStringLiteral("Desert_Stones"));
        QCOMPARE(result.packages.size(),6);
        for(const auto& p:result.packages) {QVERIFY2(p.found,qPrintable(p.category));QVERIFY(p.include);QCOMPARE(p.status,QStringLiteral("Ready"));}
        QCOMPARE(packageOf(result,"FBX")->fileCount,2);       // fbx + texture; .tmp and .git excluded
        QCOMPARE(packageOf(result,"Blender")->fileCount,1);   // .blend1 excluded
        // Unreal: uproject, ini, 2 uassets, uplugin, plugin dll; no Saved / Intermediate / DDC.
        QCOMPARE(packageOf(result,"Unreal")->fileCount,6);
        QVERIFY(packageOf(result,"FBX")->warnings.isEmpty());
        // Output folder sits in the project root and is not a category; nothing reads it.
        for(const auto& p:result.packages)QVERIFY(!p.sourceFolder.contains("/Output"));
    }

    void scannerWarnings() {
        QTemporaryDir temp;
        const QString root=temp.path()+"/Bare";
        writeFile(root+"/FBX/readme.txt","no meshes here");
        writeFile(root+"/Blender/notes.txt","no blend file");
        BuildSettings settings;
        settings.projectRoot=root;
        const auto result=PackageScanner::scan(settings,{},QStringList{"FBX"});
        const auto* fbx=packageOf(result,"FBX");
        QVERIFY(fbx->warnings.join(' ').contains("No FBX files"));
        QVERIFY(fbx->warnings.join(' ').contains("No texture images"));
        QCOMPARE(fbx->status,QStringLiteral("Ready"));       // a warning, not an error
        QVERIFY(packageOf(result,"Blender")->warnings.join(' ').contains(".blend"));
        QVERIFY(!packageOf(result,"Blender")->include);     // not in the requested categories
        QVERIFY(!packageOf(result,"Unreal")->found);
        QVERIFY(!result.warnings.isEmpty());
        settings.largeArchiveBytes=10;
        QVERIFY(packageOf(PackageScanner::scan(settings),"FBX")->warnings.join(' ').contains("Unusually large"));
    }

    void buildAndValidate() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        const auto before=hashTree(root);
        QJsonObject args{{"project_root",root},{"compression_level",6},{"preserve_structure",true}};
        ToolContext context;
        const auto result=dispatcher->invokeSync("package.build_archives",args,Caller::Test,&context);
        QVERIFY2(result.ok,qPrintable(result.error));
        QCOMPARE(result.data.value("built").toInt(),6);
        const QString output=root+"/Output";
        for(const auto& key:categoryKeys())QVERIFY2(QFileInfo::exists(output+"/Desert_Stones_"+key+".zip"),qPrintable(key));
        QVERIFY(partialFiles(temp.path()).isEmpty());
        // Sources untouched (content and timestamps); the only new files are the archives.
        auto after=hashTree(root);
        for(const auto& key:categoryKeys())after.remove("Output/Desert_Stones_"+key+".zip");
        QCOMPARE(after,before);

        // Independent validation through the read-only tool.
        QJsonArray archives;
        for(const auto& key:categoryKeys())archives.append(output+"/Desert_Stones_"+key+".zip");
        const auto validation=dispatcher->invokeSync("package.validate_archives",{{"archives",archives}},Caller::Test);
        QVERIFY2(validation.ok,qPrintable(validation.error));

        // Structure: category folder at the root, textures travel with the FBX.
        ValidationExpectations expect;
        expect.rootFolder="FBX";
        expect.expectedEntries={"FBX/stone_01.fbx","FBX/Textures/stone_01_BaseColor.png"};
        const auto fbx=ArchiveValidator::validate(output+"/Desert_Stones_FBX.zip",expect);
        QVERIFY2(fbx.ok,qPrintable(fbx.errors.join('\n')));
        expect.rootFolder="Unreal";
        expect.expectedEntries={"Unreal/DesertStonesProject/DesertStonesProject.uproject","Unreal/DesertStonesProject/Config/DefaultEngine.ini",
            "Unreal/DesertStonesProject/Content/Stones/SM_Stone.uasset","Unreal/DesertStonesProject/Content/Saved/KeepMe.uasset",
            "Unreal/DesertStonesProject/Plugins/StoneTools/StoneTools.uplugin","Unreal/DesertStonesProject/Plugins/StoneTools/Binaries/Win64/StoneTools.dll"};
        const auto unreal=ArchiveValidator::validate(output+"/Desert_Stones_Unreal.zip",expect);
        QVERIFY2(unreal.ok,qPrintable(unreal.errors.join('\n')));
    }

    void flatStructureAndStore() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        const auto result=dispatcher->invokeSync("package.build_archives",{{"project_root",root},{"compression_level",0},
            {"preserve_structure",false},{"name_template","{project_name}-{format}-pack"},
            {"packages",QJsonArray{QJsonObject{{"category","FBX"},{"source_folder",root+"/FBX"}}}}},Caller::Test);
        QVERIFY2(result.ok,qPrintable(result.error));
        ValidationExpectations expect;
        expect.expectedEntries={"stone_01.fbx","Textures/stone_01_BaseColor.png"};
        const auto report=ArchiveValidator::validate(root+"/Output/Desert_Stones-FBX-pack.zip",expect);
        QVERIFY2(report.ok,qPrintable(report.errors.join('\n')));
    }

    void existingArchiveIsNotReplaced() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        writeFile(root+"/Output/Desert_Stones_GLB.zip","user's own file");
        const QJsonObject args{{"project_root",root},{"packages",QJsonArray{QJsonObject{{"category","GLB"},{"source_folder",root+"/GLB"}}}}};
        auto result=dispatcher->invokeSync("package.build_archives",args,Caller::Test);
        QVERIFY(!result.ok);
        QCOMPARE(result.data.value("archives").toArray().at(0).toObject().value("status").toString(),QStringLiteral("Skipped"));
        QFile kept(root+"/Output/Desert_Stones_GLB.zip");
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(),QByteArray("user's own file"));
        kept.close();
        auto overwrite=args;
        overwrite.insert("overwrite_existing",true);
        result=dispatcher->invokeSync("package.build_archives",overwrite,Caller::Test);
        QVERIFY2(result.ok,qPrintable(result.error));
        QVERIFY(ArchiveValidator::validate(root+"/Output/Desert_Stones_GLB.zip").ok);
    }

    void outputInsideCategoryIsNotPacked() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        const QString output=root+"/FBX/Output";
        writeFile(output+"/stale.zip","old");
        const auto result=dispatcher->invokeSync("package.build_archives",{{"project_root",root},{"output_dir",output},
            {"packages",QJsonArray{QJsonObject{{"category","FBX"},{"source_folder",root+"/FBX"}}}}},Caller::Test);
        QVERIFY2(result.ok,qPrintable(result.error));
        const auto report=ArchiveValidator::validate(output+"/Desert_Stones_FBX.zip");
        QVERIFY(report.ok);
        QCOMPARE(report.fileEntries,2);
    }

    void cancelRemovesOnlyPartialFiles() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        writeFile(root+"/FBX/big_01.fbx",pseudoRandom(4*1024*1024,7));
        const auto before=hashTree(root);
        std::atomic_bool cancel=false;
        ToolContext context;
        context.cancelFlag=&cancel;
        context.onProgress=[&](const ToolProgress& p){if(p.bytesDone>1024*1024)cancel=true;};
        const auto result=dispatcher->invokeSync("package.build_archives",{{"project_root",root},{"compression_level",1},
            {"packages",QJsonArray{QJsonObject{{"category","GLB"},{"source_folder",root+"/GLB"}},
                                   QJsonObject{{"category","FBX"},{"source_folder",root+"/FBX"}}}}},Caller::Test,&context);
        QVERIFY(result.cancelled);
        QVERIFY(partialFiles(temp.path()).isEmpty());
        // The GLB archive finished before the cancel and is kept; the FBX one never appears.
        QVERIFY(ArchiveValidator::validate(root+"/Output/Desert_Stones_GLB.zip").ok);
        QVERIFY(!QFileInfo::exists(root+"/Output/Desert_Stones_FBX.zip"));
        auto after=hashTree(root);
        after.remove("Output/Desert_Stones_GLB.zip");
        QCOMPARE(after,before);   // nothing of the user's touched
    }

    void validatorDetectsDamage() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        const auto result=dispatcher->invokeSync("package.build_archives",{{"project_root",root},{"compression_level",0},
            {"packages",QJsonArray{QJsonObject{{"category","FBX"},{"source_folder",root+"/FBX"}}}}},Caller::Test);
        QVERIFY(result.ok);
        const QString zip=root+"/Output/Desert_Stones_FBX.zip";
        QFile file(zip);
        QVERIFY(file.open(QIODevice::ReadWrite));
        file.seek(5000);              // inside the stored stone_01.fbx data
        const char flipped=char(~file.peek(1).at(0));
        file.write(&flipped,1);
        file.close();
        const auto report=ArchiveValidator::validate(zip);
        QVERIFY(!report.ok);
        QVERIFY2(report.errors.join(' ').contains("CRC"),qPrintable(report.errors.join('\n')));
        writeFile(temp.path()+"/garbage.zip","PK not really");
        QVERIFY(!ArchiveValidator::validate(temp.path()+"/garbage.zip").ok);
    }

    void unicodeAndLongPaths() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path(),QStringLiteral("Камни_砂漠"));
        QString deep=root+"/FBX/Textures";
        while(deep.size()<300)deep+=QStringLiteral("/очень_длинная_папка_long_folder");
        writeFile(deep+"/текстура_ü.png",pseudoRandom(1000,9));
        QVERIFY(QFileInfo::exists(deep+"/текстура_ü.png"));
        const auto result=dispatcher->invokeSync("package.build_archives",{{"project_root",root},
            {"packages",QJsonArray{QJsonObject{{"category","FBX"},{"source_folder",root+"/FBX"}}}}},Caller::Test);
        QVERIFY2(result.ok,qPrintable(result.error));
        const auto report=ArchiveValidator::validate(root+QStringLiteral("/Output/Камни_砂漠_FBX.zip"));
        QVERIFY2(report.ok,qPrintable(report.errors.join('\n')));
        QCOMPARE(report.fileEntries,3);
    }

    void agentPolicy() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        policy.revokeAll();
        auto refused=dispatcher->invokeSync("package.scan_project",{{"project_root",root}},Caller::Agent);
        QVERIFY(!refused.ok);
        QVERIFY(refused.error.contains("outside"));
        policy.allow(root);
        auto allowed=dispatcher->invokeSync("package.scan_project",{{"project_root",root}},Caller::Agent);
        QVERIFY2(allowed.ok,qPrintable(allowed.error));
        QVERIFY(!dispatcher->invokeSync("package.scan_project",{{"project_root",root},{"output_dir",temp.path()+"/../elsewhere"}},Caller::Agent).ok);
        // Writing tools need the user's confirmation; agents cannot run them directly.
        QVERIFY(!dispatcher->invokeSync("package.build_archives",{{"project_root",root}},Caller::Agent).ok);
        QVERIFY(!QFileInfo::exists(root+"/Output/Desert_Stones_FBX.zip"));
        // Planned tools are listed but never executable.
        const auto planned=dispatcher->invokeSync("blender.run_retopology",{},Caller::Ui);
        QVERIFY(!planned.ok);
        QVERIFY(planned.error.contains("not available"));
        policy.revokeAll();
    }

    void registryAndMcp() {
        for(const auto* id:{"package.scan_project","package.build_archives","package.validate_archives"})
            QVERIFY(registry.descriptor(id)->available);
        for(const auto* id:{"blender.import_mesh","blender.run_retopology","blender.generate_lods","blender.bake_textures",
                            "unreal.import_assets","unreal.setup_materials","unreal.configure_nanite"})
            QVERIFY2(registry.contains(id) && !registry.descriptor(id)->available,id);
        RegistryMcpAdapter mcp(*dispatcher);
        const auto tools=mcp.listTools().value("tools").toArray();
        QCOMPARE(tools.size(),3);
        QStringList names;
        for(const auto& t:tools)names<<t.toObject().value("name").toString();
        QVERIFY(names.contains("package_scan_project"));
        QVERIFY(!names.join(' ').contains('.'));
        const auto call=mcp.callTool("package_build_archives",{{"project_root","C:/nowhere"}});
        QVERIFY(call.value("isError").toBool());
    }

    void presetsAndNames() {
        QCOMPARE(presets().size(),4);
        QVERIFY(preset("fab") && preset("gumroad") && preset("meshflow_standard") && preset("custom"));
        BuildSettings s;
        s.packageName="Desert_Stones";
        QCOMPARE(archiveName(s,"FBX"),QStringLiteral("Desert_Stones_FBX.zip"));
        s.nameTemplate="{project_name}/{format}:v1";
        QCOMPARE(archiveName(s,"GLB"),QStringLiteral("Desert_Stones_GLB_v1.zip"));
    }

    void asyncDispatch() {
        QTemporaryDir temp;
        const QString root=makeProject(temp.path());
        auto* call=dispatcher->invokeAsync("package.scan_project",{{"project_root",root}},Caller::Ui);
        QSignalSpy finished(call,&ToolCall::finished);
        QVERIFY(finished.wait(10000));
        const auto result=finished.first().first().value<ToolResult>();
        QVERIFY(result.ok);
        QCOMPARE(result.data.value("packages").toArray().size(),6);
    }
};

QTEST_GUILESS_MAIN(MeshFlowTests)
#include "MeshFlowTests.moc"
