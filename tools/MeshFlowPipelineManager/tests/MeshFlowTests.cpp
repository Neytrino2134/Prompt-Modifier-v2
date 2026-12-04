// MeshFlow core tests. Every test builds a tiny synthetic project in a temporary folder.
#include "core/ActivityTracker.h"
#include "core/AgentJobs.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include "modules/Queue/TaskQueue.h"
#include "modules/Remote/RemoteService.h"
#include "core/McpAdapter.h"
#include "core/PlannedTools.h"
#include "core/ToolDispatcher.h"
#include "modules/BlenderProcessing/BlenderTools.h"
#include "modules/BlenderProcessing/JobReport.h"
#include "modules/Cleanup/CleanupCore.h"
#include "modules/Cleanup/CleanupTools.h"
#include "modules/Cleanup/PackBackup.h"
#include "modules/Projects/PackCreator.h"
#include "modules/Tripo/TripoPack.h"
#include "modules/Tripo/TripoTools.h"
#include "modules/BlenderProcessing/SourceAssetNaming.h"
#include "mz.h"
#include "mz_os.h"
#include "mz_strm.h"
#include "mz_zip.h"
#include "mz_zip_rw.h"
#include "modules/EmergencyStop/EmergencyStop.h"
#include "modules/Projects/ProductCatalog.h"
#include "modules/MediaGallery/MediaGallery.h"
#include "modules/Motion/MotionBridge.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/Marketplace/ListingEditor.h"
#include "modules/Marketplace/ListingPresets.h"
#include "modules/UnrealIntegration/UnrealPipeline.h"
#include <QSettings>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include "modules/PackageBuilder/ArchiveValidator.h"
#include "modules/PackageBuilder/ExclusionRules.h"
#include "modules/PackageBuilder/PackageBuilderTools.h"
#include "modules/PackageBuilder/PackagePresets.h"
#include "modules/PackageBuilder/PackageScanner.h"
#include "modules/PackageBuilder/ZipArchiveWriter.h"
#include <QCryptographicHash>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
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
        for(const auto& key:categoryKeys(Layout::Classic))QVERIFY2(QFileInfo::exists(output+"/Desert_Stones_"+key+".zip"),qPrintable(key));
        QVERIFY(partialFiles(temp.path()).isEmpty());
        // Sources untouched (content and timestamps); the only new files are the archives.
        auto after=hashTree(root);
        for(const auto& key:categoryKeys(Layout::Classic))after.remove("Output/Desert_Stones_"+key+".zip");
        QCOMPARE(after,before);

        // Independent validation through the read-only tool.
        QJsonArray archives;
        for(const auto& key:categoryKeys(Layout::Classic))archives.append(output+"/Desert_Stones_"+key+".zip");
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

    void agentJobs() {
        // Jobs of the local channel run through the dispatcher and leave a job file with the outcome.
        AgentJobs jobs(*dispatcher);
        QSignalSpy changed(&jobs,&AgentJobs::jobChanged);
        const auto listId=jobs.submit({{"jobId","test-list-tools"},{"tool","meshflow.list_tools"}},nullptr);
        QCOMPARE(listId,QStringLiteral("test-list-tools"));
        QFile listed(AgentJobs::jobPath(listId));
        QVERIFY(listed.open(QIODevice::ReadOnly));
        const auto list=QJsonDocument::fromJson(listed.readAll()).object();
        QCOMPARE(list.value("state").toString(),QStringLiteral("done"));
        QVERIFY(!list.value("data").toObject().value("tools").toArray().isEmpty());
        listed.close();
        QFile::remove(listed.fileName());
        // A refused call (unknown tool) finishes as failed, asynchronously.
        const auto badId=jobs.submit({{"jobId","test-unknown"},{"tool","nope.tool"}},nullptr);
        QTRY_VERIFY(std::any_of(changed.cbegin(),changed.cend(),[&](const QList<QVariant>& a){return a.at(0).toString()==badId && a.at(2).toString()==QLatin1String("failed");}));
        QFile bad(AgentJobs::jobPath(badId));
        QVERIFY(bad.open(QIODevice::ReadOnly));
        QVERIFY(QJsonDocument::fromJson(bad.readAll()).object().value("error").toString().contains("Unknown tool"));
        bad.close();
        QFile::remove(bad.fileName());
    }

    void mediaGalleryMeshInfo() {
        using namespace MeshFlow::Media;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/03_Small_Rocks";
        QDir().mkpath(pack+"/!Unreal/FBX");
        QFile mesh(pack+"/!Unreal/FBX/MeshInfo_FBX.json");
        QVERIFY(mesh.open(QIODevice::WriteOnly));
        const auto role=[](double tris){return QJsonObject{{"triangles",QJsonObject{{"average",tris}}}};};
        mesh.write(QJsonDocument(QJsonObject{{"AssetName","Small_Rocks"},{"NameIndex","03"},{"meshflow_lod_preset","standard"},{"lod_count",5},{"schema_version",2},
            {"fab_technical_details",QJsonObject{{"geometry",QJsonObject{{"assets",20},{"statistics_by_role",QJsonObject{
                {"LOD0",role(2999.9)},{"LOD1",role(1498.5)},{"LOD2",role(749.4)},{"LOD3",role(348.8)},{"LOD4",role(149.7)}}}}}}}}).toJson());
        mesh.close();
        QCOMPARE(QFileInfo(packMeshInfo(pack)).fileName(),kMeshInfoName);
        const auto summary=meshInfoSummary(packMeshInfo(pack));
        QCOMPARE(summary.value("pack").toString(),QStringLiteral("03_Small_Rocks"));
        QCOMPARE(summary.value("preset").toString(),QStringLiteral("standard"));
        QCOMPARE(summary.value("lod_wording").toString(),QStringLiteral("5 LODs (LOD0–LOD4)"));
        QCOMPARE(summary.value("lod_triangles_per_asset").toArray().first().toInt(),3000);
        // Collecting the Photoshop export into the pack leaves the pack data behind.
        QDir().mkpath(temp.path()+"/export");
        for(const auto& name:{QStringLiteral("01_Thumbnail.jpg"),kMeshInfoName}) {QFile f(temp.path()+"/export/"+name);QVERIFY(f.open(QIODevice::WriteOnly));f.write("x");}
        const auto copied=copyFolder(temp.path()+"/export",temp.path()+"/gallery",true,nullptr,{},{kMeshInfoName,kProjectInfoName});
        QCOMPARE(copied.copied,qint64(1));
        QVERIFY(!QFileInfo::exists(temp.path()+"/gallery/"+kMeshInfoName));
    }

    void listingEditor() {
        using namespace MeshFlow::Market;
        // QSettings needs the test's own application name, or presets would land in the user's real folder.
        QCoreApplication::setOrganizationName("MeshFlow");
        QCoreApplication::setApplicationName("MeshFlowTests");
        QTemporaryDir temp;
        QSettings().setValue("marketplace/presets_root",temp.path()+"/presets");
        QVERIFY(presetsRoot().startsWith(QDir::cleanPath(temp.path())));
        const QString pack=temp.path()+"/03_Small_Rocks";
        QDir().mkpath(pack+"/Output");
        QFile ue(pack+"/Output/Pack_03_Small_Rocks_ProjectInfoUE.json");
        QVERIFY(ue.open(QIODevice::WriteOnly));
        ue.write(QJsonDocument(QJsonObject{{"geometry",QJsonObject{{"assets",20},{"unique_meshes",40},{"lods",6},{"nanite_enabled",true},
            {"has_collision",true},{"collision_type","Auto-generated"},{"bounding_box_size",QJsonObject{{"min",73.9},{"max",132.0},{"average",80.0}}}}},
            {"representations",QJsonObject{{"MID_Nanite",QJsonObject{{"mesh_count",20},{"triangles",QJsonObject{{"min",9090},{"max",11594},{"average",10396}}}}}}}}).toJson());
        ue.close();
        QFile zip(pack+"/Output/Pack_03_Small_Rocks_UE_Project_5_8.zip");
        QVERIFY(zip.open(QIODevice::WriteOnly));zip.write("PK");zip.close();
        const auto facts=packFacts(pack);
        QCOMPARE(facts.value("assets").toInt(),20);
        QCOMPARE(facts.value("lod_wording").toString(),QStringLiteral("6 LODs (LOD0–LOD5)"));
        QCOMPARE(facts.value("size_largest_side_m").toObject().value("max").toDouble(),1.3);
        // The template keeps placeholders: validation refuses it until the text is written.
        QStringList warnings;
        QVERIFY(validateListing(listingTemplate(),&warnings).join(' ').contains("placeholder"));
        QJsonObject manifest=listingTemplate();
        auto product=manifest.value("product").toObject();
        product.insert("title","Small Red Desert Rocks – 20 Nanite Rocks with LODs");
        product.insert("description","# Small Red Desert Rocks\n\n- 20 rocks\n- 6 LODs (LOD0–LOD5)");
        product.insert("tags",QJsonArray{"Desert","Red Rock"});
        manifest.insert("product",product);
        QVERIFY(validateListing(manifest).join(' ').contains("more than one word"));
        product.insert("tags",QJsonArray{"Desert","Rock","Red","Rock"});
        manifest.insert("product",product);
        // Agents save through listing.save: the files come from Output, the pack copy is written.
        ToolRegistry registry;
        MeshFlow::Market::registerTools(registry);
        PathPolicy policy;
        ToolDispatcher dispatcher(registry,policy);
        dispatcher.setAgentAutoApprove(true);
        CallOptions granted;granted.grantedRoots<<pack;
        QVERIFY(!dispatcher.invokeSync("listing.save",{{"pack_root",pack},{"manifest",manifest}},Caller::Agent).ok);   // outside the granted folders
        const auto saved=dispatcher.invokeSync("listing.save",{{"pack_root",pack},{"manifest",manifest},{"kind","agent"}},Caller::Agent,nullptr,granted);
        QVERIFY2(saved.ok,qPrintable(saved.error));
        const auto copy=loadPresetFile(listingDataPath(pack));
        QCOMPARE(copy.value("product").toObject().value("tags").toArray().size(),3);   // duplicate removed
        QVERIFY(copy.value("files").toObject().value("unrealProject").toString().endsWith("_UE_Project_5_8.zip"));
        QCOMPARE(presetHistory(pack).first().kind,QStringLiteral("agent"));
        const auto read=dispatcher.invokeSync("listing.get",{{"pack_root",pack}},Caller::Agent,nullptr,granted);
        QVERIFY(read.ok && read.data.value("validation").toObject().value("ok").toBool());
        QVERIFY(!dispatcher.invokeSync("listing.create",{{"pack_root",pack}},Caller::Agent,nullptr,granted).ok);   // exists, no force
        const auto presets=listPresets();
        QVERIFY(std::any_of(presets.begin(),presets.end(),[](const QJsonValue& row){return row.toObject().value("pack").toString()==QLatin1String("03_Small_Rocks");}));
        QSettings().remove("marketplace/presets_root");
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
        // Agent control mode: no dialog, but the path policy still applies; per-call roots extend it.
        dispatcher->setAgentAutoApprove(true);
        QVERIFY(dispatcher->checkCall("package.build_archives",{{"project_root",root}},Caller::Agent).isEmpty());
        policy.revokeAll();
        QVERIFY(dispatcher->checkCall("package.build_archives",{{"project_root",root}},Caller::Agent).contains("outside"));
        CallOptions granted;granted.grantedRoots<<root;
        QVERIFY(dispatcher->checkCall("package.build_archives",{{"project_root",root}},Caller::Agent,granted).isEmpty());
        QVERIFY(policy.allowedRoots().isEmpty());   // per-call roots do not stay granted
        dispatcher->setAgentAutoApprove(false);
        CallOptions approved;approved.approved=true;approved.grantedRoots<<root;
        QVERIFY(dispatcher->checkCall("package.build_archives",{{"project_root",root}},Caller::Agent,approved).isEmpty());
        policy.allow(root);
        // Planned tools are listed but never executable.
        const auto planned=dispatcher->invokeSync("library.index_assets",{},Caller::Ui);
        QVERIFY(!planned.ok);
        QVERIFY(planned.error.contains("not available"));
        policy.revokeAll();
    }

    void registryAndMcp() {
        for(const auto* id:{"package.scan_project","package.build_archives","package.validate_archives"})
            QVERIFY(registry.descriptor(id)->available);
        for(const auto* id:{"library.index_assets"})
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

    void marketplaceOutput() {
        using namespace MeshFlow::Market;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/01_Desert_Rocks";
        const QString out=pack+"/Output";
        for(const auto* zip:{"Blend_Lowpoly","Blend_Highpoly","FBX","GLB","GLTF","ZBrush","UE_Project","UEFN_Source"})
            writeFile(out+QStringLiteral("/Pack_01_Desert_Rocks_%1.zip").arg(QLatin1String(zip)),"zip");
        for(const auto* json:{"MeshInfo_BlendFinal","MeshInfo_BlendGenerated","MeshInfo_FBX","MeshInfo_GLTF","MeshInfo_ZTL","ProjectInfoUE","ProjectInfoUEFN"})
            writeFile(out+QStringLiteral("/Pack_01_Desert_Rocks_%1.json").arg(QLatin1String(json)),"{}");
        writeFile(pack+"/MediaGallery/FAB/01_Thumbnail.jpg","jpg");
        const auto data=inspectOutput(pack);
        QVERIFY(data.value("output_exists").toBool());
        QCOMPARE(data.value("archives").toArray().size(),8);
        QCOMPARE(data.value("missing_reports").toArray(),QJsonArray{"MeshInfo_GLB.json"});
        QVERIFY(data.value("missing_archives").toArray().isEmpty());
        QCOMPARE(data.value("media_gallery").toObject().value("images").toInt(),1);
        for(const auto& f:data.value("formats").toArray()) {
            const auto o=f.toObject();
            if(o.value("format").toString()=="Unreal Engine")QCOMPARE(o.value("report").toString(),QStringLiteral("Pack_01_Desert_Rocks_ProjectInfoUE.json"));
            if(o.value("format").toString()=="UEFN Source")QCOMPARE(o.value("report").toString(),QStringLiteral("Pack_01_Desert_Rocks_ProjectInfoUEFN.json"));
            if(o.value("format").toString()=="Blender")QCOMPARE(o.value("archives").toArray().size(),2);
        }
        // Replace on Fab: the format's archives, renamed copies included, nothing of other formats.
        writeFile(out+"/Pack_01_Desert_Rocks_UE_Project_5_8.zip","zip");
        const auto ue=formatArchives(pack,"Unreal Engine");
        QCOMPARE(ue.size(),2);
        for(const auto& path:ue)QVERIFY(QFileInfo(path).fileName().contains("_UE_Project"));
        QCOMPARE(formatArchives(pack,"UEFN Source").size(),1);
        QCOMPARE(formatArchives(pack,"Blender").size(),2);
        QVERIFY(formatArchives(pack,"Unknown").isEmpty());
        // GLB and the .gltf export keep their own archives.
        QCOMPARE(uploadArchives(pack,"format_glb").size(),1);
        QCOMPARE(uploadArchives(pack,"format_gltf_file").size(),1);
        QVERIFY(uploadArchives(pack,"format_gltf_file").first().endsWith("_GLTF.zip"));
        QCOMPARE(listingId("/portal/listings/9a0d81b2-594a-477d-9621-bf8199e9436c/edit"),QStringLiteral("9a0d81b2-594a-477d-9621-bf8199e9436c"));
        QVERIFY(isListingEditor("/portal/listings/9a0d81b2-594a-477d-9621-bf8199e9436c"));
        QVERIFY(!isListingEditor("/portal/listings"));
        QVERIFY(!isListingEditor("/listings/9a0d81b2-594a-477d-9621-bf8199e9436c/edit"));

        // Upload to Fab: sub-steps in order, state stored in <pack>/Marketplace/FabUpload.json.
        QCOMPARE(uploadSteps().first().id,QStringLiteral("create"));
        QCOMPARE(uploadSteps().size(),14);
        // 3D preview: the first exported GLB, unless MediaGallery/FAB holds a chosen one.
        QVERIFY(previewModel(pack).isEmpty());
        writeFile(pack+"/!Unreal/GLB/SM_Rock_02.glb","glb");
        writeFile(pack+"/!Unreal/GLB/SM_Rock_01.glb","glb");
        QCOMPARE(QFileInfo(previewModel(pack)).fileName(),QStringLiteral("SM_Rock_01.glb"));
        writeFile(pack+"/MediaGallery/FAB/Preview.glb","glb");
        QCOMPARE(QFileInfo(previewModel(pack)).fileName(),QStringLiteral("Preview.glb"));
        writeFile(pack+"/MediaGallery/FAB/Second.glb","glb");
        QVERIFY(previewModel(pack).isEmpty());
        QCOMPARE(uploadSteps().last().id,QStringLiteral("submit"));
        QVERIFY(loadUploadState(pack).isEmpty());
        QString error;
        auto state=withUploadStep(QJsonObject{{"listing_id","abc-123-def"}},"create","done","Draft abc-123-def");
        QVERIFY2(saveUploadState(pack,state,&error),qPrintable(error));
        QVERIFY(QFileInfo::exists(pack+"/Marketplace/FabUpload.json"));
        const auto loaded=loadUploadState(pack);
        QCOMPARE(loaded.value("listing_id").toString(),QStringLiteral("abc-123-def"));
        QCOMPARE(loaded.value("steps").toObject().value("create").toObject().value("status").toString(),QStringLiteral("done"));
        // A pack with a listing is not given a second one without force (refused before any bridge call).
        ToolRegistry registry;
        MeshFlow::Market::registerTools(registry);
        PathPolicy policy;
        policy.allow(pack);
        ToolDispatcher dispatcher(registry,policy);
        QVERIFY(!dispatcher.invokeSync("market.create_listing",{{"pack_root",pack}},Caller::Agent).ok);   // needs confirmation
        // Agent control mode runs Fab steps without dialogs, but never Submit for review on its own.
        dispatcher.setAgentAutoApprove(true);
        QVERIFY(dispatcher.checkCall("market.fill_formats",{},Caller::Agent).isEmpty());
        QVERIFY(dispatcher.checkCall("market.submit_for_review",{},Caller::Agent).contains("explicit approval"));
        CallOptions yes;yes.approved=true;
        QVERIFY(dispatcher.checkCall("market.submit_for_review",{},Caller::Agent,yes).isEmpty());
        dispatcher.setAgentAutoApprove(false);
        const auto refused=dispatcher.invokeSync("market.create_listing",{{"pack_root",pack}},Caller::Ui);
        QVERIFY(!refused.ok && refused.error.contains("already has Fab listing abc-123-def"));
        // Stage 2 needs the pack's listing data first.
        QCOMPARE(listingDataPath(pack),QDir::cleanPath(pack+"/Marketplace/FabListing.json"));
        const auto noData=dispatcher.invokeSync("market.fill_info",{{"pack_root",pack}},Caller::Ui);
        QVERIFY(!noData.ok && noData.error.contains("FabListing.json"));
        // Stage 3: root images only; 01_Thumbnail* is the thumbnail, the rest in numeric order.
        for(const auto* name:{"01_Thumbnail_A.jpg","10_Render.jpg","02_Presentation.jpg","notes.txt","Cards/03_Card.jpg"})
            writeFile(pack+"/MediaGallery/FAB/"+QLatin1String(name),"img");
        const auto media=mediaPlan(pack);
        // The pack above already has 01_Thumbnail.jpg: both are found, and the upload then asks for exactly one.
        QCOMPARE(media.value("thumbnails").toArray(),(QJsonArray{"01_Thumbnail.jpg","01_Thumbnail_A.jpg"}));
        QCOMPARE(media.value("gallery").toArray(),(QJsonArray{"02_Presentation.jpg","10_Render.jpg"}));
        // Stage 4: a format step needs a known step id; several archives need the file named.
        const auto badStep=dispatcher.invokeSync("market.add_format",{{"pack_root",pack},{"step","format_usdz"}},Caller::Ui);
        QVERIFY(!badStep.ok && badStep.error.contains("Unknown format step"));
        const auto several=dispatcher.invokeSync("market.add_format",{{"pack_root",pack},{"step","format_ue"}},Caller::Ui);
        QVERIFY(!several.ok && several.error.contains("Several Unreal Engine archives"));
        // The Unreal project version comes from ProjectInfoUE; no target platforms → the development ones.
        writeFile(out+"/Pack_01_Desert_Rocks_ProjectInfoUE.json",R"({"compatibility_and_file_information":{"version_title":"Pack_01_Desert_Rocks",
            "supported_engine_versions":["5.8"],"supported_target_platforms":[],"supported_development_platforms":["Windows"]}})");
        const auto version=unrealProjectVersion(pack);
        QCOMPARE(version.value("versionTitle").toString(),QStringLiteral("Pack_01_Desert_Rocks"));
        QCOMPARE(version.value("engineVersions").toArray(),QJsonArray{"5.8"});
        QCOMPARE(version.value("targetPlatforms").toArray(),QJsonArray{"Windows"});
        // Listing presets: imported from the pack, autosaved, versioned, linked to the listing.
        {
            QCoreApplication::setOrganizationName("MeshFlow");
            QCoreApplication::setApplicationName("MeshFlowTests");
            QSettings().setValue("marketplace/presets_root",temp.path()+"/Presets");
            writeFile(pack+"/Marketplace/FabListing.json",R"({"schemaVersion":"1.0","product":{"title":"Rocks v1","tags":["Rock"]}})");
            QString source;
            auto preset=loadLatestPreset(pack,&source);
            QCOMPARE(source,QStringLiteral("pack"));
            QCOMPARE(preset.value("product").toObject().value("title").toString(),QStringLiteral("Rocks v1"));
            QCOMPARE(presetHistory(pack).size(),1);                    // the import is a version
            auto product=preset.value("product").toObject();
            product.insert("title","Rocks v2");
            preset.insert("product",product);
            QString error;
            QVERIFY2(savePreset(pack,preset,"autosave",&error),qPrintable(error));
            QCOMPARE(presetHistory(pack).size(),1);                    // autosave: latest only
            QCOMPARE(loadLatestPreset(pack,&source).value("product").toObject().value("title").toString(),QStringLiteral("Rocks v2"));
            QCOMPARE(source,QStringLiteral("preset"));
            // The fill step reads the pack copy: it follows the latest preset.
            QFile copy(pack+"/Marketplace/FabListing.json");
            QVERIFY(copy.open(QIODevice::ReadOnly));
            QVERIFY(copy.readAll().contains("Rocks v2"));
            copy.close();
            QTest::qWait(1100);                                         // history names have second resolution
            QVERIFY(savePreset(pack,preset,"saved",&error));
            const auto history=presetHistory(pack);
            QCOMPARE(history.size(),2);
            QCOMPARE(history.first().kind,QStringLiteral("saved"));
            QCOMPARE(loadPresetFile(history.last().file).value("product").toObject().value("title").toString(),QStringLiteral("Rocks v1"));
            // The pack's listing id (FabUpload.json above) is indexed for Detect Open Listing.
            QCOMPARE(QDir::cleanPath(packForListing("abc-123-def")),QDir::cleanPath(QFileInfo(pack).absoluteFilePath()));
            QVERIFY(packForListing("unknown-listing").isEmpty());
            QSettings().remove("marketplace/presets_root");
        }
        // Blender uploads only the Lowpoly archive.
        const auto blender=uploadArchives(pack,"format_blender");
        QCOMPARE(blender.size(),1);
        QVERIFY(blender.first().endsWith("_Blend_Lowpoly.zip"));
    }

    void marketplaceBridgeClient() {
        using namespace MeshFlow::Market;
        // A fake Agent Bridge: checks the token, answers the status, and runs one operation that needs a poll.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList requests;
        QByteArray lastAuth;
        int polls=0;
        connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* socket=server.nextPendingConnection()) {
                auto buffer=std::make_shared<QByteArray>();
                connect(socket,&QTcpSocket::readyRead,socket,[&,socket,buffer]{
                    buffer->append(socket->readAll());
                    const int end=buffer->indexOf("\r\n\r\n");
                    if(end<0)return;
                    const QByteArray head=buffer->left(end);
                    const auto length=QRegularExpression(QStringLiteral("(?i)content-length:\\s*(\\d+)")).match(QString::fromLatin1(head));
                    if(length.hasMatch() && buffer->size()<end+4+length.captured(1).toInt())return;
                    const QByteArray line=head.left(head.indexOf("\r\n"));
                    const auto auth=QRegularExpression(QStringLiteral("(?i)authorization:\\s*([^\\r\\n]+)")).match(QString::fromLatin1(head));
                    lastAuth=auth.captured(1).toLatin1();
                    requests<<QString::fromLatin1(line);
                    QJsonObject reply;
                    int code=200;
                    if(lastAuth!="Bearer test-token") {code=401;reply={{"success",false},{"error","Missing or invalid access token."}};}
                    else if(line.startsWith("GET /api/status"))
                        reply={{"success",true},{"status","completed"},{"result",QJsonObject{{"bridge",QJsonObject{{"connected",true}}},
                               {"panelVersion","0.6.1"},{"busy",QJsonValue::Null},{"page",QJsonObject{{"path","/portal/listings/9a0d81b2-594a-477d-9621-bf8199e9436c/edit"},{"title","Rocks"}}},
                               {"product",QJsonObject{{"loaded",true},{"title","Rocks"},{"valid",true}}}}}};
                    else if(line.startsWith("POST /api/automation/execute"))
                        reply={{"success",false},{"operationId","op_001"},{"status","running"}};
                    else if(line.startsWith("GET /api/operations/op_001"))
                        reply=++polls<2?QJsonObject{{"id","op_001"},{"status","running"}}
                                       :QJsonObject{{"id","op_001"},{"status","completed"},{"result",QJsonObject{{"ok",true},{"results",QJsonObject{{"FBX",QJsonObject{{"updated",12},{"issues",QJsonArray{}}}}}}}}};
                    else {code=404;reply={{"success",false},{"error","Unknown endpoint."}};}
                    const QByteArray body=QJsonDocument(reply).toJson(QJsonDocument::Compact);
                    socket->write("HTTP/1.1 "+QByteArray::number(code)+(code==200?" OK":" Error")+"\r\nContent-Type: application/json\r\nContent-Length: "
                                  +QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body);
                    socket->disconnectFromHost();
                });
            }
        });
        BridgeConfig config;
        config.port=server.serverPort();
        config.token="test-token";
        BridgeClient client(config);
        QString error;
        QStringList notes;
        QVERIFY2(client.connect(&error,&notes),qPrintable(error));
        QCOMPARE(client.port(),int(server.serverPort()));
        QVERIFY(client.panelConnected());
        QCOMPARE(client.status().value("product").toObject().value("title").toString(),QStringLiteral("Rocks"));
        std::atomic_bool cancel=false;
        const auto outcome=client.execute("fab_fill_formats",{},&cancel,&error,20000);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QCOMPARE(outcome.value("status").toString(),QStringLiteral("completed"));
        QCOMPARE(outcome.value("result").toObject().value("results").toObject().value("FBX").toObject().value("updated").toInt(),12);
        QCOMPARE(polls,2);
        QVERIFY(requests.contains("POST /api/automation/execute HTTP/1.1"));
        QCOMPARE(lastAuth,QByteArray("Bearer test-token"));
        // execute() refuses to run before connect() found a bridge.
        BridgeClient unconnected(config);
        error.clear();
        unconnected.execute("fab_get_status",{},&cancel,&error);
        QVERIFY(!error.isEmpty());
    }

    // A new pack from a source ZIP: the free number, safe unpacking, the category.
    void newAssetPackFromZip() {
        using namespace MeshFlow::Projects;
        QTemporaryDir temp;
        const QString library=temp.path()+"/library";
        for(const auto* name:{"01_A","02_B","03_C","04_D","05_E","06b_F","07_G","11_H","!Other"})QVERIFY(QDir().mkpath(library+"/"+name));
        QCOMPARE(freePackNumber(library),8);
        QCOMPARE(packFolderName(8,"meteorite  rocks!"),QStringLiteral("08_Meteorite_Rocks"));
        QVERIFY(packFolderName(8,"Камни").isEmpty());
        QCOMPARE(nameFromArchive("D:/x/Fantasy_meteorite_rocks_110_2x2_2026-12-01_12-53-50.zip"),QStringLiteral("Fantasy meteorite rocks"));
        QCOMPARE(nameFromArchive("Batch_Grid_2x2_20_images_2026-09-01_03-52-26.zip").isEmpty(),false);

        const auto zip=[&temp](const QString& name,const QList<QPair<QString,QByteArray>>& entries) {
            const QString path=temp.path()+"/"+name;
            void* writer=mz_zip_writer_create();
            mz_zip_writer_open_file(writer,path.toUtf8().constData(),0,0);
            for(const auto& entry:entries) {
                const QByteArray file=entry.first.toUtf8();
                mz_zip_file info={};
                info.filename=file.constData();
                info.version_madeby=MZ_VERSION_MADEBY;
                info.compression_method=MZ_COMPRESS_METHOD_DEFLATE;
                info.flag=MZ_ZIP_FLAG_UTF8;
                mz_zip_writer_add_buffer(writer,const_cast<char*>(entry.second.constData()),int32_t(entry.second.size()),&info);
            }
            mz_zip_writer_close(writer);
            mz_zip_writer_delete(&writer);
            return path;
        };
        const QString good=zip("Rocks_4_2x2_2026-12-01_10-00-00.zip",{
            {"wrap/Rocks_001_2x2/Rocks_001_000.png","a"},{"wrap/Rocks_002_2x2/Rocks_002_000.png","b"},
            {"wrap/Rocks_Batch_MultiGrid_Manifest.json","{}"},{"__MACOSX/x","junk"}});
        QString error;
        NewPack pack;
        pack.library=library;pack.name="Meteorite Rocks";pack.category="Space  Environment";pack.zip=good;
        const auto created=createPack(pack,&error);
        QVERIFY2(!created.isEmpty(),qPrintable(error));
        const QString root=library+"/08_Meteorite_Rocks";
        QCOMPARE(created.value("root").toString(),root);
        QCOMPARE(created.value("folders").toInt(),2);
        QCOMPARE(created.value("images").toInt(),2);
        QVERIFY(QFileInfo(root+"/Rocks_001_2x2/Rocks_001_000.png").isFile());   // the wrapping folder is gone
        QVERIFY(QFileInfo(root+"/Rocks_Batch_MultiGrid_Manifest.json").isFile());
        QVERIFY(QFileInfo(root+"/Rocks_4_2x2_2026-12-01_10-00-00.zip").isFile());
        QVERIFY(!QFileInfo::exists(root+"/__MACOSX") && !QFileInfo::exists(root+"/!SourceFiles"));
        QCOMPARE(inspectPack(root).value("category").toString(),QStringLiteral("Space Environment"));
        QCOMPARE(freePackNumber(library),9);

        // Taken numbers, foreign folder names and paths leaving the pack are refused; nothing stays.
        pack.number=7;
        QVERIFY(createPack(pack,&error).isEmpty() && error.contains("07_G"));
        pack.number=9;pack.folderName="12_Wrong";
        QVERIFY(createPack(pack,&error).isEmpty() && error.contains("start with"));
        pack.folderName="09_..\\x";
        QVERIFY(createPack(pack,&error).isEmpty());
        pack.folderName.clear();
        pack.zip=zip("evil.zip",{{"ok/a.png","a"},{"../escape.png","b"}});
        QVERIFY(createPack(pack,&error).isEmpty() && error.contains("Unsafe"));
        QVERIFY(!QFileInfo::exists(temp.path()+"/escape.png"));
        pack.zip=temp.path()+"/missing.zip";
        QVERIFY(createPack(pack,&error).isEmpty());
        QCOMPARE(QDir(library).entryList(QDir::Dirs|QDir::Hidden|QDir::NoDotAndDotDot).size(),10);   // 9 before + the new pack

        // The category can be changed later without touching the publication state.
        ProjectStore store(temp.path()+"/projects.json");
        const auto record=store.setState(root,{{"category","Fantasy Environment"}},&error);
        QCOMPARE(record.value("category").toString(),QStringLiteral("Fantasy Environment"));
    }

    // Preparation renames the asset folders: the frame manifest moves along, stamped or not.
    void sourceNamingTakesTheUnstampedManifest() {
        QTemporaryDir temp;
        const QString pack=temp.path()+"/08_Meteorite_Rocks";
        writeFile(pack+"/!SourceFiles/Fantasy_rocks_001_2x2/Fantasy_rocks_001_000.png","a");
        writeFile(pack+"/Fantasy_rocks_Batch_MultiGrid_Manifest.json",
                  R"({"format":"PromptModifier2.Frames","frames":[{"file":"Fantasy_rocks_001_2x2/Fantasy_rocks_001_000.png","frame":1}]})");
        writeFile(pack+"/08_Meteorite_Rocks_import_manifest.json",R"({"files":[]})");
        const auto result=MeshFlow::Blender::normalizeSourceAssets(pack);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.data.value("manifest_renames").toInt(),1);
        QFile moved(pack+"/!SourceFiles/Fantasy_rocks_Batch_MultiGrid_Manifest.json");
        QVERIFY(moved.open(QIODevice::ReadOnly));
        const QString file=QJsonDocument::fromJson(moved.readAll()).object().value("frames").toArray().first().toObject().value("file").toString();
        QCOMPARE(file,QStringLiteral("Meteorite_Rocks_001_2x2/Fantasy_rocks_001_000.png"));
        QVERIFY(QFileInfo(pack+"/!SourceFiles/"+file).isFile());
        QVERIFY(QFileInfo(pack+"/08_Meteorite_Rocks_import_manifest.json").isFile());
    }

    // The Tripo preset of a pack: built from the asset folders, edited like the panel's slots,
    // jobs taken over and downloads moved next to their asset.
    void tripoPreset() {
        namespace Tripo=MeshFlow::Tripo;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/25_Meteorite_Rocks";
        for(const QString asset:{"Meteorite_Rocks_001_2x2","Meteorite_Rocks_002_2x2"})
            for(int i=0;i<5;++i)writeFile(QStringLiteral("%1/!SourceFiles/%2/rock_00%3.png").arg(pack,asset).arg(i),"png"+QByteArray::number(i));
        QString error;
        bool exists=true;
        auto preset=Tripo::loadPreset(pack,&error,&exists);
        QVERIFY2(!preset.isEmpty(),qPrintable(error));
        QVERIFY(!exists);
        QCOMPARE(preset.value("folder").toString(),QStringLiteral("25_Meteorite_Rocks"));
        const auto first=[&preset]{return preset.value("assets").toArray().first().toObject();};
        QCOMPARE(preset.value("assets").toArray().size(),2);
        QCOMPARE(first().value("files").toObject().value("front").toString(),QStringLiteral("rock_001.png"));
        QCOMPARE(first().value("files").toObject().value("back").toString(),QStringLiteral("rock_002.png"));
        QCOMPARE(first().value("files").toObject().value("right").toString(),QStringLiteral("rock_004.png"));

        const QString name="Meteorite_Rocks_001";
        QVERIFY2(Tripo::editPreset(pack,preset,{{"assets",QJsonArray{name}},{"swap",QJsonArray{"left","right"}}},&error),qPrintable(error));
        QCOMPARE(first().value("files").toObject().value("left").toString(),QStringLiteral("rock_004.png"));
        QVERIFY(Tripo::editPreset(pack,preset,{{"assets",QJsonArray{name}},{"view","right"},{"enabled",false}},&error));
        QCOMPARE(first().value("disabled").toArray(),QJsonArray{"right"});
        // A file assigned to another slot trades places with it.
        QVERIFY(Tripo::editPreset(pack,preset,{{"assets",QJsonArray{name}},{"view","front"},{"file","rock_002.png"}},&error));
        QCOMPARE(first().value("files").toObject().value("back").toString(),QStringLiteral("rock_001.png"));
        writeFile(temp.path()+"/outside.png","other");
        QVERIFY(Tripo::editPreset(pack,preset,{{"assets",QJsonArray{name}},{"view","left"},{"import_file",temp.path()+"/outside.png"}},&error));
        QVERIFY(QFileInfo(pack+"/!SourceFiles/Meteorite_Rocks_001_2x2/outside.png").isFile());
        QVERIFY(!Tripo::editPreset(pack,preset,{{"view","left"},{"file",""}},&error));
        QVERIFY(Tripo::savePreset(pack,preset,&error));
        QVERIFY(Tripo::presetPath(pack).endsWith("/25_Meteorite_Rocks-tripo-preset.json"));
        QCOMPARE(Tripo::loadPreset(pack,&error,&exists),preset);
        QVERIFY(exists);

        const QString id="418b7382-2cbc-42f5-8015-723b3e1c9ba2",folder="!SourceFiles/Meteorite_Rocks_001_2x2";
        const auto queued=[&](const QJsonObject& job){return QJsonArray{QJsonObject{{"folder",folder},{"job",job}}};};
        QCOMPARE(Tripo::mergeJobs(preset,queued({{"status","submitting"}})),1);
        QCOMPARE(Tripo::mergeJobs(preset,queued({{"status","submitted"},{"modelId",id}})),1);
        QCOMPARE(Tripo::mergeJobs(preset,queued({{"status","submitting"}})),0);
        const QString download=temp.path()+"/Downloads/Meteorite_Rocks_001_2x2.glb";
        // A download sorter has moved the file into a type folder meanwhile.
        const QString sorted=temp.path()+"/Downloads/GLB/Meteorite_Rocks_001_2x2.glb";
        writeFile(sorted,"glb");
        QCOMPARE(Tripo::findDownload(download),sorted);
        QCOMPARE(Tripo::mergeJobs(preset,queued({{"status","exported"},{"modelId",id},{"file",download}})),1);
        const auto imported=Tripo::importDownloads(pack,preset);
        const QString model=pack+"/"+folder+"/Meteorite_Rocks_001.glb";
        QCOMPARE(imported,QStringList{model});
        QVERIFY(QFileInfo(model).isFile() && !QFileInfo::exists(sorted));
        // The panel keeps reporting the download path: the imported file stays recorded.
        QCOMPARE(Tripo::mergeJobs(preset,queued({{"status","exported"},{"modelId",id},{"file",download}})),0);
        QCOMPARE(Tripo::importDownloads(pack,preset),QStringList());
        const auto view=Tripo::describePreset(pack,preset,true).value("assets").toArray();
        QCOMPARE(view.first().toObject().value("status").toString(),QStringLiteral("exported"));
        QCOMPARE(view.first().toObject().value("model").toString(),model);
        QCOMPARE(view.last().toObject().value("status").toString(),QStringLiteral("ready"));

        ToolRegistry tools;
        Tripo::registerTools(tools);
        // Paid generation always needs the user's approval.
        QVERIFY(tools.descriptor("tripo.queue_generate")->alwaysAsk && tools.descriptor("tripo.single_generate")->alwaysAsk);
        QVERIFY(!tools.descriptor("tripo.queue_stop")->writesFiles && !tools.descriptor("tripo.queue_stop")->requiresConfirmation);
    }

    // The pack's maps as the Unreal importer finds them; ORM and emission are optional.
    void unrealTextureStatus() {
        using namespace MeshFlow;
        QTemporaryDir temp;
        const QString unreal=temp.path()+"/!Unreal/";
        QVERIFY(Unreal::textureStatus(temp.path()).isEmpty());
        writeFile(unreal+"MeshInfo.json",R"({"meshes":[
            {"asset":"A_01","textures":[{"role":"Normal","convention":"DirectX","path":"FBX/Textures/T_A_01_Normal_DirectX.png"},
                {"role":"Emissive","path":"FBX/Textures/T_A_01_BaseColor.png"},{"role":"ORM","path":"FBX/Textures/gone.png"}]},
            {"asset":"A_02"}]})");
        for(const auto* name:{"T_A_01_BaseColor.png","T_A_01_Normal_DirectX.png","T_A_01_ORM.png","T_A_01_EmissionStrength.png",
                              "T_A_02_Normal.png","T_B_01_BaseColor.png","T_B_01_Normal_OpenGL.png"})
            writeFile(unreal+"FBX/Textures/"+name,"x");
        const auto status=Unreal::textureStatus(temp.path());
        const auto totals=status.value("totals").toObject();
        QCOMPARE(totals.value("assets").toInt(),2);
        QCOMPARE(totals.value("base_color").toInt(),1);   // A_02 has none: found by name only when it exists
        QCOMPARE(totals.value("normal").toInt(),2);
        QCOMPARE(totals.value("normal_dx").toInt(),1);
        QCOMPARE(totals.value("normal_gl").toInt(),1);    // an unlabeled normal counts as OpenGL
        QCOMPARE(totals.value("orm").toInt(),0);          // listed in MeshInfo but unreadable
        QCOMPARE(totals.value("emission").toInt(),1);
        QCOMPARE(status.value("other_files").toInt(),2);
    }

    // The emergency stop: agents are refused, waiting calls never start, UEFN gets its flag.
    void emergencyStop() {
        using namespace MeshFlow;
        ToolRegistry registry;
        std::atomic_int ran=0;
        std::atomic_bool release=false;
        ToolDescriptor busy;
        busy.id="test.write";busy.module="test";busy.writesFiles=true;busy.requiresConfirmation=true;
        registry.registerTool(busy,[&](const QJsonObject&,ToolContext&){
            ++ran;
            while(!release)QThread::msleep(5);
            return ToolResult::success({});
        });
        ToolDescriptor read;
        read.id="test.read";read.module="test";
        registry.registerTool(read,[](const QJsonObject&,ToolContext&){return ToolResult::success({});});
        PathPolicy policy;
        ToolDispatcher dispatcher(registry,policy);
        QList<ToolResult> results;
        for(int i=0;i<dispatcher.maxConcurrentCalls()+1;++i) {
            auto* call=dispatcher.invokeAsync("test.write",{{"pack_root","D:/p"}},Caller::Ui);
            connect(call,&ToolCall::finished,this,[&results](const ToolResult& r){results<<r;});
        }
        QTRY_COMPARE(ran.load(),dispatcher.maxConcurrentCalls());
        QCOMPARE(dispatcher.activeArguments().size(),dispatcher.maxConcurrentCalls()+1);
        QSignalSpy halted(&dispatcher,&ToolDispatcher::haltedChanged);
        dispatcher.setHalted(true);
        dispatcher.setHalted(true);
        dispatcher.cancelAll();
        release=true;
        QTRY_COMPARE(results.size(),dispatcher.maxConcurrentCalls()+1);
        QCOMPARE(ran.load(),dispatcher.maxConcurrentCalls());   // the waiting call never started
        QCOMPARE(halted.size(),1);
        QVERIFY(dispatcher.checkCall("test.write",{},Caller::Agent,{true,{}}).contains("Emergency stop")); // approval does not pass it
        QVERIFY(dispatcher.checkCall("test.write",{},Caller::Agent).contains("Emergency stop"));
        QVERIFY(dispatcher.checkCall("test.read",{},Caller::Agent).isEmpty());
        QVERIFY(dispatcher.checkCall("test.write",{},Caller::Ui).isEmpty());
        Queue::TaskQueue queue(dispatcher);
        queue.start();
        QVERIFY(queue.halted() && !queue.isRunning());
        dispatcher.setHalted(false);
        QVERIFY(!dispatcher.checkCall("test.write",{},Caller::Agent).contains("Emergency stop"));

        QTemporaryDir temp;
        const QString output=temp.path()+"/!Unreal/FinalProject/";
        writeFile(output+"P_UEFN_1/BatchReport.json",R"({"status":"running"})");
        writeFile(output+"P_UEFN_0/BatchReport.json",R"({"status":"passed"})");
        const auto folders=Emergency::requestUefnStop({temp.path(),temp.path(),QString()});
        QCOMPARE(folders.size(),1);
        QVERIFY(QFileInfo(output+"P_UEFN_1/STOP").isFile());
        QVERIFY(!QFileInfo::exists(output+"P_UEFN_0/STOP"));
        QVERIFY(Emergency::exporterKillScript().contains("export_uefn.py"));
        const QString kill=Emergency::editorKillScript(8008,8001);
        QVERIFY(kill.contains("8008,8001") && kill.contains("-like 'UnrealEditor*'"));
    }

    // Workflow progress and non-critical remarks of the Unreal plugin, up to the notification.
    void unrealProgressAndWarnings() {
        using namespace MeshFlow;
        const auto status=QJsonDocument::fromJson(R"({"status":"passed","warnings":["Rock_12: LOD0 differs"],"progress":{
            "percent":44,"step":2,"steps":3,"title":"Asset renders · LOD","done":15,"total":20,"unit":"images","phases":[
            {"title":"Import · LOD","status":"done","done":20,"total":20,"unit":"meshes"},
            {"title":"Asset renders · LOD","status":"running","done":15,"total":20,"unit":"images"},
            {"title":"Package ZIP","status":"pending"}]}})").object();
        const auto progress=Unreal::workflowProgress(status);
        QCOMPARE(progress.overall,0.44);
        QCOMPARE(progress.current,QStringLiteral("Step 2/3 · Asset renders · LOD · 15/20 images"));
        QCOMPARE(progress.tasks.split('\n').size(),3);
        QVERIFY(progress.tasks.startsWith(QStringLiteral("✓  Import · LOD  20/20 meshes")));
        QVERIFY(Unreal::workflowProgress({{"stage","LOD • import"}}).current.isEmpty());
        QCOMPARE(Unreal::workflowWarnings(status),QStringList{"Rock_12: LOD0 differs"});
        QCOMPARE(Unreal::workflowWarnings({{"result",QJsonObject{{"warnings",QJsonArray{"x"}}}}}),QStringList{"x"});
        ActivityEntry entry;
        entry.title="Run UE Workflow";
        entry.module="unreal";
        entry.state=ActivityState::Done;
        entry.warnings=2;
        entry.detail="Rock_12: LOD0 differs";
        const QString hidden=Remote::RemoteService::notificationText(entry,"Pack",false);
        QVERIFY(hidden.startsWith(QStringLiteral("⚠️ MeshFlow: finished with warnings")));
        QVERIFY(hidden.contains("Warnings: 2") && !hidden.contains("Rock_12"));
        QVERIFY(Remote::RemoteService::notificationText(entry,"Pack",true).contains("Rock_12"));
        entry.warnings=0;
        QVERIFY(Remote::RemoteService::notificationText(entry,"Pack",false).contains("task completed"));
    }

    // The product catalog and the related-products section of a listing.
    void productCatalogAndRelatedLinks() {
        using namespace MeshFlow::Projects;
        QTemporaryDir temp;
        ProductCatalog catalog(temp.path()+"/products.json");
        QString error;
        QVERIFY(catalog.save({{"title","X"},{"url","not a link"}},&error).isEmpty());
        QVERIFY(error.contains("web address"));
        QVERIFY(catalog.save({{"title"," "},{"url","https://www.fab.com/listings/a"}},&error).isEmpty());
        const auto one=catalog.save({{"title","Desert Rocks"},{"url","https://www.fab.com/listings/a"},{"theme","Desert Rocks"},
                                     {"pack_root","D:/Packs/01"}},&error);
        const auto two=catalog.save({{"title","Red Rocks"},{"url","https://www.fab.com/listings/b"},{"theme","Desert Rocks"},
                                     {"pack_root","D:/Packs/02"}},&error);
        const auto tool=catalog.save({{"title","A tool"},{"url","https://example.com/tool"}},&error);
        QCOMPARE(one.value("kind").toString(),QStringLiteral("pack"));
        QCOMPARE(tool.value("kind").toString(),QStringLiteral("other"));
        QCOMPARE(catalog.products().size(),3);
        // The same link updates; keys left out stay; another entry cannot take it.
        QCOMPARE(catalog.save({{"title","Desert Rocks Pack"},{"url","https://www.fab.com/listings/a"}},&error).value("theme").toString(),
                 QStringLiteral("Desert Rocks"));
        QCOMPARE(catalog.products().size(),3);
        QVERIFY(catalog.save({{"id",two.value("id")},{"title","Red"},{"url","https://www.fab.com/listings/a"}},&error).isEmpty());
        // A pack's listing never links to itself; the theme comes first.
        const auto related=relatedProducts(catalog.products(),"D:/Packs/01");
        QCOMPARE(related.size(),2);
        QCOMPARE(related.first().toObject().value("title").toString(),QStringLiteral("Red Rocks"));
        const QString block=relatedBlock(related,"Desert Rocks");
        QVERIFY(block.startsWith(RelatedHeading));
        QVERIFY(block.contains("### More Desert Rocks packs") && block.contains("### Other products"));
        QVERIFY(block.contains("- Red Rocks – https://www.fab.com/listings/b"));
        // Set, replaced and removed without touching the rest.
        const QString text="# Pack\n\nBody.";
        const QString with=withRelatedBlock(text,block);
        QCOMPARE(with,text+"\n\n"+block);
        QCOMPARE(withRelatedBlock(with,block),with);
        QCOMPARE(withRelatedBlock(with+"\n## After\ntail",{}),text+"\n\n## After\ntail");
        QVERIFY(relatedBlock({},"x").isEmpty());
        QVERIFY(catalog.remove(tool.value("id").toString(),&error));
        QVERIFY(!catalog.remove("nope",&error));
        QCOMPARE(catalog.products().size(),2);
    }

    // The templates hold 20 assets: a 12-asset pack leaves out the pages that would be empty.
    void fabGalleryFitsAssetCount() {
        using namespace MeshFlow::Market;
        QCOMPARE(pageFirstAsset("43_Asset_Multi_View_x6_04.jpg"),19);
        QCOMPARE(pageFirstAsset("57_Unreal_Render_07.jpg"),13);
        QCOMPARE(pageFirstAsset("50_Unreal_Render_All.jpg"),0);
        QCOMPARE(pageFirstAsset("04_Image_Gallery_12_Assets.jpg"),0);
        QTemporaryDir temp;
        const QString pack=temp.path()+"/07_Rocks",media=pack+"/MediaGallery/FAB/";
        writeFile(media+"01_Thumbnail_A.jpg","t");
        QStringList pages{"02_Presentation.jpg","04_Image_Gallery_12_Assets.jpg","36_Cards_All_MID.jpg","50_Unreal_Render_All.jpg",
                          "71_Unreal_Collision.jpg","72_Unreal_MeshWire_LOW.jpg"};
        for(int i=1;i<=4;++i)pages<<QStringLiteral("%1_Asset_Multi_View_x6_0%2.jpg").arg(39+i).arg(i);
        for(int i=1;i<=10;++i)pages<<QStringLiteral("%1_Unreal_Render_%2.jpg").arg(50+i).arg(i,2,10,QChar('0'));
        for(const auto& page:pages)writeFile(media+page,"p");
        QCOMPARE(packAssetCount(pack),0);
        QCOMPARE(mediaPlan(pack).value("gallery").toArray().size(),pages.size());     // unknown count: everything
        writeFile(pack+"/!Blend/MeshInfo_BlendFinal.json",R"({"assets":[{},{},{},{},{},{},{},{},{},{},{},{}]})");
        QCOMPARE(packAssetCount(pack),12);
        auto plan=mediaPlan(pack);
        QStringList skipped;
        for(const auto& page:plan.value("skipped").toArray())skipped<<page.toString();
        QCOMPARE(skipped,(QStringList{"42_Asset_Multi_View_x6_03.jpg","43_Asset_Multi_View_x6_04.jpg","57_Unreal_Render_07.jpg",
                                      "58_Unreal_Render_08.jpg","59_Unreal_Render_09.jpg","60_Unreal_Render_10.jpg"}));
        QCOMPARE(plan.value("gallery").toArray().size(),pages.size()-6);
        writeFile(pack+"/Output/Pack_ProjectInfoUE.json",R"({"geometry":{"assets":20}})");
        plan=mediaPlan(pack);
        QVERIFY(plan.value("skipped").toArray().isEmpty());
        QCOMPARE(plan.value("gallery").toArray().size(),pages.size());
    }

    // A finished MeshFlow Motion gallery replaces the Photoshop one, and none of its pages are left out.
    void fabGalleryFromMotion() {
        using namespace MeshFlow::Market;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/07_Rocks",old=pack+"/MediaGallery/FAB/",motion=pack+"/Output/MediaGallery/FAB/";
        writeFile(pack+"/!Blend/MeshInfo_BlendFinal.json",R"({"assets":[{},{},{},{},{},{},{},{},{},{},{},{}]})");
        writeFile(old+"01_Thumbnail_A.jpg","t");
        writeFile(old+"02_Photoshop.jpg","p");
        writeFile(motion+"01_Thumbnail_A.jpg","t");
        QStringList pages{"02_Presentation.jpg"};
        for(int i=1;i<=10;++i)pages<<QStringLiteral("%1_Unreal_Render_%2.jpg").arg(50+i).arg(i,2,10,QChar('0'));
        for(const auto& page:pages)writeFile(motion+page,"p");

        // Without its manifest the Motion folder is an unfinished set.
        QVERIFY(!fabGallery(pack).motion);
        auto plan=mediaPlan(pack);
        QCOMPARE(plan.value("source").toString(),QStringLiteral("photoshop"));
        QCOMPARE(plan.value("gallery").toArray(),QJsonArray{"02_Photoshop.jpg"});
        QCOMPARE(mediaArguments(plan,"gallery",false).value("assetCount").toInt(),12);
        QVERIFY(!mediaArguments(plan,"thumbnail",true).contains("assetCount"));
        QVERIFY(mediaArguments(plan,"thumbnail",true).value("replace").toBool());
        // The Photoshop folder is what the pack inspector, the thumbnail lookup and the listing facts see.
        const auto photoshopMedia=MeshFlow::Projects::inspectPack(pack).value("stages").toObject().value("media").toObject();
        QVERIFY(photoshopMedia.value("detail").toString().startsWith("Photoshop gallery: 1 thumbnail, 1 gallery"));
        QCOMPARE(MeshFlow::Projects::referenceImages(pack),QStringList{QDir::cleanPath(old+"01_Thumbnail_A.jpg")});
        const auto photoshopFacts=packFacts(pack).value("media").toObject();
        QCOMPARE(photoshopFacts.value("source").toString(),QStringLiteral("photoshop"));
        QCOMPARE(photoshopFacts.value("folder").toString(),QDir::toNativeSeparators(QDir::cleanPath(pack+"/MediaGallery/FAB")));
        QCOMPARE(photoshopFacts.value("gallery").toInt(),1);

        writeFile(motion+"gallery.manifest.json","{}");
        QCOMPARE(fabGallery(pack).path,QDir::cleanPath(pack+"/Output/MediaGallery/FAB"));
        plan=mediaPlan(pack);
        QCOMPARE(plan.value("source").toString(),QStringLiteral("motion"));
        QCOMPARE(plan.value("gallery").toArray(),QJsonArray::fromStringList(pages));
        QVERIFY(plan.value("skipped").toArray().isEmpty());
        QVERIFY(!mediaArguments(plan,"gallery",true).contains("assetCount"));
        QCOMPARE(mediaArguments(plan,"gallery",true).value("folder"),plan.value("folder"));
        QCOMPARE(inspectOutput(pack).value("media_gallery").toObject().value("images").toInt(),pages.size()+1);
        const auto media=MeshFlow::Projects::inspectPack(pack).value("stages").toObject().value("media").toObject();
        QCOMPARE(media.value("state").toString(),QStringLiteral("done"));
        QVERIFY(media.value("detail").toString().startsWith("Motion gallery: 1 thumbnail"));
        QCOMPARE(MeshFlow::Projects::referenceImages(pack),QStringList{QDir::cleanPath(motion+"01_Thumbnail_A.jpg")});
        const auto motionFacts=packFacts(pack).value("media").toObject();
        QCOMPARE(motionFacts.value("source").toString(),QStringLiteral("motion"));
        QCOMPARE(motionFacts.value("folder").toString(),QDir::toNativeSeparators(QDir::cleanPath(pack+"/Output/MediaGallery/FAB")));
        QCOMPARE(motionFacts.value("gallery").toInt(),pages.size());
        // The 3D preview is the Photoshop one when Motion's folder has no .glb.
        writeFile(old+"Preview.glb","glb");
        QCOMPARE(previewModel(pack),QDir::cleanPath(old+"Preview.glb"));
        writeFile(motion+"Motion.glb","glb");
        QCOMPARE(previewModel(pack),QDir::cleanPath(motion+"Motion.glb"));
    }

    // No bridge answers: the launcher is called once and the new bridge is used.
    void fabBridgeAutoStart() {
        using namespace MeshFlow::Market;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const quint16 port=server.serverPort();
        server.close();                                   // nothing listens yet
        connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* socket=server.nextPendingConnection()) {
                connect(socket,&QTcpSocket::readyRead,socket,[socket]{
                    if(!socket->peek(65536).contains("\r\n\r\n"))return;
                    socket->readAll();
                    const QByteArray body=R"({"success":true,"result":{"bridge":{"connected":true}}})";
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "+QByteArray::number(body.size())
                                  +"\r\nConnection: close\r\n\r\n"+body);
                    socket->disconnectFromHost();
                });
            }
        });
        BridgeConfig config;
        config.port=port;
        config.token="test-token";
        config.scanPorts=false;                           // never the real bridge of this machine
        int launches=0;
        QString error;
        QStringList notes;
        {
            BridgeClient client(config);                  // no launcher: nothing starts
            QVERIFY(!client.connect(&error,&notes));
            QVERIFY(error.contains("No FAB Publisher bridge"));
        }
        setBridgeLauncher([&](const BridgeConfig& c,QString*){++launches;return server.listen(QHostAddress::LocalHost,quint16(c.port));});
        auto off=config;
        off.autoStart=false;
        QVERIFY(!BridgeClient(off).connect(&error,&notes));
        QCOMPARE(launches,0);
        BridgeClient client(config);
        QVERIFY2(client.connect(&error,&notes),qPrintable(error));
        QCOMPARE(launches,1);
        QVERIFY(client.started() && client.panelConnected() && error.isEmpty());
        QVERIFY(notes.join(' ').contains("started it"));
        BridgeClient next(config);                        // it answers now
        QVERIFY(next.connect(&error,&notes));
        QCOMPARE(launches,1);
        QVERIFY(!next.started());
        setBridgeLauncher({});
    }

    void unrealWorkflow() {
        using namespace MeshFlow::Unreal;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/02_Stylized_Desert_Rocks_Red";
        writeFile(pack+"/!Unreal/FBX/SM_Rock_01_MID.fbx","fbx");
        const QString ueExport=pack+"/!Unreal/FinalProject/02_Stylized_Desert_Rocks_Red_Unreal_2026-11-23_10-00-00";
        // A fake Unreal MCP: session header, one event-stream answer, a job that needs two polls.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList calls;
        QString startOptions;
        QByteArray sessionSeen;
        int polls=0;
        connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* socket=server.nextPendingConnection()) {
                auto buffer=std::make_shared<QByteArray>();
                connect(socket,&QTcpSocket::readyRead,socket,[&,socket,buffer]{
                    buffer->append(socket->readAll());
                    const int end=buffer->indexOf("\r\n\r\n");
                    if(end<0)return;
                    const QString head=QString::fromLatin1(buffer->left(end));
                    const auto length=QRegularExpression(QStringLiteral("(?i)content-length:\\s*(\\d+)")).match(head);
                    if(!length.hasMatch() || buffer->size()<end+4+length.captured(1).toInt())return;
                    const auto session=QRegularExpression(QStringLiteral("(?i)mcp-session-id:\\s*([^\\r\\n]+)")).match(head);
                    if(session.hasMatch())sessionSeen=session.captured(1).toLatin1();
                    const auto request=QJsonDocument::fromJson(buffer->mid(end+4)).object();
                    const QString method=request.value("method").toString();
                    QJsonObject result;
                    bool stream=false;
                    if(method=="initialize")result={{"protocolVersion","2024-11-05"}};
                    else {
                        const auto a=request.value("params").toObject().value("arguments").toObject();
                        const QString tool=a.value("tool_name").toString();
                        calls<<tool;
                        QJsonObject value;
                        if(tool=="readiness") {value={{"plugin_version","0.35.5"},{"project","D:/UE/Project"},{"active_run",QJsonValue::Null}};stream=true;}
                        else if(tool=="start_ue_workflow") {
                            startOptions=a.value("arguments").toObject().value("options_json").toString();
                            value={{"started",true},{"ready",true},{"job_id","0123456789abcdef0123456789abcdef"},{"steps",QJsonArray{QJsonArray{"LOD","import"},QJsonArray{"LOD","package"}}}};
                        } else if(tool=="workflow_status") {
                            if(++polls<2)value={{"status","running"},{"stage","LOD import"}};
                            else {
                                writeFile(ueExport+"/Pack_Red_Project.zip","zip");
                                writeFile(ueExport+"/ProjectInfoUE.json","{}");
                                writeFile(ueExport+"/Pack_Red_Renders/overview.png","png");
                                value={{"status","passed"},{"stage","done"},{"result",QJsonObject{{"zip_path",ueExport+"/Pack_Red_Project.zip"}}}};
                            }
                        }
                        const QJsonObject outer{{"returnValue",QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact))}};
                        result={{"content",QJsonArray{QJsonObject{{"type","text"},{"text",QString::fromUtf8(QJsonDocument(outer).toJson(QJsonDocument::Compact))}}}}};
                    }
                    const QByteArray json=QJsonDocument(QJsonObject{{"jsonrpc","2.0"},{"id",request.value("id")},{"result",result}}).toJson(QJsonDocument::Compact);
                    const QByteArray body=stream?"event: message\ndata: "+json+"\n\n":json;
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: "+QByteArray(stream?"text/event-stream":"application/json")+
                                  "\r\nMcp-Session-Id: s-42\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body);
                    socket->disconnectFromHost();
                });
            }
        });
        McpClient client(server.serverPort());
        QString error;
        QVERIFY2(client.initialize(&error),qPrintable(error));
        const auto ready=client.pipeline("readiness",{},5000,&error).toObject();
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QCOMPARE(ready.value("plugin_version").toString(),QStringLiteral("0.35.5"));
        QCOMPARE(sessionSeen,QByteArray("s-42"));

        // Quick Start options become plan_ue_workflow keys; diagnostics only with a view mode.
        UnrealConfig config;
        config.uePort=server.serverPort();
        config.images={"overview","MID"};
        const auto options=config.ueOptions(pack,"prepare");
        QCOMPARE(options.value("finalize").toBool(),true);
        QCOMPARE(options.value("images").toArray(),(QJsonArray{"overview","MID"}));
        QCOMPARE(options.value("diagnostic_targets").toArray(),QJsonArray{"overview"});
        QVERIFY(!options.contains("lod"));
        QVERIFY(!config.ueOptions(pack,"delivery").contains("images"));
        // QSettings needs an organization; the tests use their own application name, never MeshFlow's.
        QCoreApplication::setOrganizationName("MeshFlow");
        QCoreApplication::setApplicationName("MeshFlowTests");
        config.save();
        // Never reach a real Unreal Editor: the tool must use the fake server's port.
        if(UnrealConfig::load().uePort!=int(server.serverPort()))QFAIL("Unreal settings were not saved; refusing to call a real Unreal port.");

        ToolRegistry unrealRegistry;
        MeshFlow::Unreal::registerTools(unrealRegistry);
        PathPolicy unrealPolicy;
        ToolDispatcher unrealDispatcher(unrealRegistry,unrealPolicy);
        QVERIFY(!unrealDispatcher.invokeSync("unreal.run_ue",{{"pack_root",pack}},Caller::Agent).ok);  // needs the user's confirmation
        QStringList stages;
        auto* call=unrealDispatcher.invokeAsync("unreal.run_ue",{{"pack_root",pack},{"operation","prepare"}},Caller::Ui);
        ToolResult result;
        bool done=false;
        connect(call,&ToolCall::logMessage,this,[&](LogLevel,const QString& m){if(m.startsWith("Stage: "))stages<<m.mid(7);});
        connect(call,&ToolCall::finished,this,[&](const ToolResult& r){result=r;done=true;});
        QTRY_VERIFY_WITH_TIMEOUT(done,30000);
        QVERIFY2(result.ok,qPrintable(result.error));
        QCOMPARE(polls,2);
        QCOMPARE(stages,(QStringList{"LOD import","done"}));
        QVERIFY(QJsonDocument::fromJson(startOptions.toUtf8()).object().value("source").toString().endsWith("02_Stylized_Desert_Rocks_Red"));
        const auto exports=result.data.value("exports").toObject();
        const auto latest=exports.value("latest").toObject().value("Unreal").toObject();
        QCOMPARE(latest.value("zips").toArray(),QJsonArray{"Pack_Red_Project.zip"});
        QCOMPARE(latest.value("renders").toInt(),1);
        QCOMPARE(latest.value("project_info").toArray(),QJsonArray{"ProjectInfoUE.json"});
        QVERIFY(exports.value("latest").toObject().value("UEFN").toObject().isEmpty());
        QSettings().remove("unreal");
        // Empty settings: UE 5.8 port and the MeshFlow_AssetPack hub.
        QCOMPARE(UnrealConfig::load().uePort,8008);
        QVERIFY(UnrealConfig::load().uefnProject.endsWith("MeshFlow_AssetPack/MeshFlow_AssetPack.uefnproject"));

        // Hub folders: template folders stay, Pack_* are removable, anything else blocks the export.
        const QString hub=temp.path()+"/Hub";
        for(const auto& f:{"Collections","Developers","__ExternalActors__","__ExternalObjects__","Pack_01_Rocks","Pack_02_Red","Mine"})
            QVERIFY(QDir().mkpath(hub+"/Content/"+f));
        QStringList other;
        QCOMPARE(MeshFlow::Unreal::hubPackFolders(hub+"/Hub.uefnproject",&other),(QStringList{"Pack_01_Rocks","Pack_02_Red"}));
        QCOMPARE(other,QStringList{"Mine"});
        QVERIFY(MeshFlow::Unreal::hubPackFolders(QString()).isEmpty());
    }

    void mediaGallery() {
        QTemporaryDir temp;
        const QString pack=temp.path()+"/01_Desert_Rocks";
        writeFile(pack+"/!Renders/Collection_01/Image_Hero_01_MID_transparent.png","new-hero");
        writeFile(pack+"/!Renders/Collection_02/Image_Dimensions_02.png","dims");
        const QString final=pack+"/!Unreal/FinalProject";
        writeFile(final+"/2026-11-21_21-21-38/Pack_01_Desert_Rocks_Renders/old.png","undated");
        writeFile(final+"/01_Desert_Rocks_Unreal_2026-11-21_21-00-00/Pack_01_Desert_Rocks_Renders/MESH_01_Lit.png","older");
        writeFile(final+"/01_Desert_Rocks_Unreal_2026-11-21_23-20-36/Pack_01_Desert_Rocks_Renders/MESH_01_Lit.png","newest");
        writeFile(final+"/01_Desert_Rocks_Unreal_2026-11-21_23-20-36/Pack_01_Desert_Rocks_Renders/manifest.json","{}");
        writeFile(final+"/01_Desert_Rocks_Unreal_2026-11-22_01-00-00/ProjectInfo.json","{}");  // newer, no renders yet
        writeFile(final+"/01_Desert_Rocks_UEFN_2026-11-23_00-00-00/Pack_01_Desert_Rocks_Renders/x.png","uefn is not used");

        const auto sources=Media::findSources(pack);
        QCOMPARE(QFileInfo(sources.renders).fileName(),QStringLiteral("!Renders"));
        QCOMPARE(QFileInfo(sources.unrealExport).fileName(),QStringLiteral("01_Desert_Rocks_Unreal_2026-11-21_23-20-36"));
        QCOMPARE(QFileInfo(sources.unrealRenders).fileName(),QStringLiteral("Pack_01_Desert_Rocks_Renders"));
        QCOMPARE(sources.galleryFolder,QDir::cleanPath(pack+"/MediaGallery/FAB"));

        // Replace files, keep extra ones unless asked.
        const QString target=temp.path()+"/TempAssets/!Renders";
        writeFile(target+"/Collection_01/Image_Hero_01_MID_transparent.png","old-hero");
        writeFile(target+"/Collection_01/Image_Hero_01_MID.png","linked by the template");
        auto copied=Media::copyFolder(sources.renders,target,false,nullptr);
        QVERIFY2(copied.errors.isEmpty(),qPrintable(copied.errors.join('\n')));
        QCOMPARE(copied.copied,qint64(2));
        QFile hero(target+"/Collection_01/Image_Hero_01_MID_transparent.png");
        QVERIFY(hero.open(QIODevice::ReadOnly));
        QCOMPARE(hero.readAll(),QByteArray("new-hero"));
        hero.close();
        QVERIFY(QFileInfo::exists(target+"/Collection_01/Image_Hero_01_MID.png"));
        QVERIFY(partialFiles(target).isEmpty());
        copied=Media::copyFolder(sources.renders,target,true,nullptr);
        QCOMPARE(copied.removed,qint64(1));
        QVERIFY(!QFileInfo::exists(target+"/Collection_01/Image_Hero_01_MID.png"));
        QCOMPARE(Media::folderStats(target).files,qint64(2));

        // Refusals: overlap and drive roots.
        QVERIFY(!Media::checkCopyPair(sources.renders,sources.renders+"/sub").isEmpty());
        QVERIFY(!Media::checkCopyPair(sources.renders,pack).isEmpty());
        QVERIFY(!Media::checkCopyPair(sources.renders,QDir::rootPath()).isEmpty());
        QVERIFY(!Media::checkCopyPair(temp.path()+"/missing",target).isEmpty());
        QVERIFY(Media::findSources(temp.path()+"/missing").renders.isEmpty());
    }

    void presetsAndNames() {
        QCOMPARE(presets().size(),4);
        QVERIFY(preset("fab") && preset("gumroad") && preset("meshflow_standard") && preset("custom"));
        BuildSettings s;
        s.packageName="Desert_Stones";
        QCOMPARE(archiveName(s,"FBX"),QStringLiteral("Desert_Stones_FBX.zip"));
        s.nameTemplate="{project_name}/{format}:v1";
        QCOMPARE(archiveName(s,"GLB"),QStringLiteral("Desert_Stones_GLB_v1.zip"));
        // Prefix, index and name.
        const auto parts=splitFolderName("01_Desert_Rocks");
        QCOMPARE(parts.index,QStringLiteral("01"));
        QCOMPARE(parts.name,QStringLiteral("Desert_Rocks"));
        QVERIFY(splitFolderName("Desert_Rocks").index.isEmpty());
        QCOMPARE(splitFolderName("Desert_Rocks").name,QStringLiteral("Desert_Rocks"));
        QCOMPARE(splitFolderName("12 - Cliffs").name,QStringLiteral("Cliffs"));
        BuildSettings pack;
        pack.namePrefix="Pack";
        pack.packageIndex="01";
        pack.packageName="Desert_Rocks";
        QCOMPARE(fullPackageName(pack),QStringLiteral("Pack_01_Desert_Rocks"));
        QCOMPARE(infoFileName(pack,"MeshInfo_FBX.json"),QStringLiteral("Pack_01_Desert_Rocks_MeshInfo_FBX.json"));
        QCOMPARE(archiveName(pack,"FBX"),QStringLiteral("Pack_01_Desert_Rocks_FBX.zip"));
        pack.nameTemplate="{name_prefix}-{package_index}-{name}-{format}";
        QCOMPARE(archiveName(pack,"GLB"),QStringLiteral("Pack-01-Desert_Rocks-GLB.zip"));
        pack.packageIndex.clear();
        QCOMPARE(fullPackageName(pack),QStringLiteral("Pack_Desert_Rocks"));
        const auto back=BuildSettings::fromJson(pack.toJson());
        QCOMPARE(back.namePrefix,QStringLiteral("Pack"));
        QCOMPARE(fullPackageName(BuildSettings{}),QStringLiteral("Package"));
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

    // MeshFlow pack: "!" folders, !Blend split into lowpoly and Generated highpoly.
    void meshflowPackLayout() {
        QTemporaryDir temp;
        const QString root=temp.path()+"/01_Desert_Rocks";
        writeFile(root+"/01-Source.blend","SOURCE");
        writeFile(root+"/!Blend/Desert_Stones_01_01.blend","LOW1");
        writeFile(root+"/!Blend/Desert_Stones_01_02.blend","LOW2");
        writeFile(root+"/!Blend/Generated.001.blend",pseudoRandom(30000,4));
        writeFile(root+"/!Blend/Generated.002.blend",pseudoRandom(30000,5));
        writeFile(root+"/!Blend/Desert_Stones_01_01.blend1","backup");
        writeFile(root+"/!Unreal/FBX/SM_Desert_Stones_01_01_LOD0.fbx","fbx");
        writeFile(root+"/!Unreal/FBX/Textures/T_Desert_Stones_01_01_BaseColor.png","png");
        writeFile(root+"/!Unreal/GLB/Desert_Stones_01_01.glb","glb");
        writeFile(root+"/!Unreal/GLTF/SM_Desert_Stones_01_01.gltf","{\"asset\":{\"version\":\"2.0\"}}");
        writeFile(root+"/!Unreal/GLTF/MeshInfo_GLTF.json","{\"gltf\":1}");
        // !Unreal/FinalProject: exports stamped in their names; the newest with a ZIP wins.
        const QString final=root+"/!Unreal/FinalProject";
        const auto makeZip=[&](const QString& path,const QByteArray& content) {
            writeFile(temp.path()+"/zip-src/payload.bin",content);
            QDir().mkpath(QFileInfo(path).absolutePath());
            ZipArchiveWriter writer;
            QVERIFY(writer.open(path,6));
            QVERIFY(writer.addFile(temp.path()+"/zip-src/payload.bin","Project/payload.bin"));
            QVERIFY(writer.close());
        };
        makeZip(final+"/2026-11-03_18-47-47/Old_Project.zip","undated");
        makeZip(final+"/01_Desert_Rocks_Unreal_2026-11-21_21-00-00/Pack_01_Desert_Rocks_Project.zip","older");
        makeZip(final+"/01_Desert_Rocks_Unreal_2026-11-21_23-20-36/Pack_01_Desert_Rocks_Project_5_8.zip",pseudoRandom(20000,7));
        makeZip(final+"/01_Desert_Rocks_Unreal_2026-11-21_23-20-36/Pack_01_Desert_Rocks_Renders.zip","renders");
        makeZip(final+"/01_Desert_Rocks_Unreal_2026-11-21_23-20-36/Pack_01_Desert_Rocks_Project/Inner_Project.zip","unpacked");
        makeZip(final+"/01_Desert_Rocks_UEFN_2026-11-21_23-24-24/01_Desert_Rocks_UEFN_Source.zip",pseudoRandom(15000,8));
        writeFile(final+"/01_Desert_Rocks_UEFN_2026-11-22_00-00-00/UEFNSourceReport.json","{}");  // newer, no ZIP yet
        writeFile(final+"/01_Desert_Rocks_UEFN_2026-11-22_00-00-00/ProjectInfoUEFN.json","{\"newer\":1}");
        QDir(temp.path()+"/zip-src").removeRecursively();
        // Info JSON next to each category; MeshInfo_GLB.json is missing on purpose.
        writeFile(root+"/!Blend/MeshInfo_BlendFinal.json","{\"blend\":\"final\"}");
        writeFile(root+"/!Blend/MeshInfo_BlendGenerated.json","{\"blend\":\"generated\"}");
        writeFile(root+"/!Unreal/FBX/MeshInfo_FBX.json","{\"fbx\":1}");
        writeFile(root+"/!ZBrush/ZTL/MeshInfo_ZTL.json","{\"ztl\":1}");
        writeFile(final+"/01_Desert_Rocks_Unreal_2026-11-21_21-00-00/ProjectInfoUE.json","{\"old\":1}");
        writeFile(final+"/01_Desert_Rocks_Unreal_2026-11-21_23-20-36/ProjectInfoUE.json","{\"ue\":\"latest\"}");
        writeFile(final+"/01_Desert_Rocks_UEFN_2026-11-21_23-24-24/ProjectInfoUEFN.json","{\"uefn\":\"latest\"}");
        writeFile(root+"/!Unreal/!Desert_Rocks_FBX.zip","old");
        writeFile(root+"/!ZBrush/ZTL/Desert_Stones_01_01.ztl","ztl");
        writeFile(root+"/!ZBrush/Mesh/Generated.001/high.obj",pseudoRandom(5000,6));
        writeFile(root+"/!ZBrush/job.json","{}");
        writeFile(root+"/!Renders/r.png","png");
        writeFile(root+"/!SourceFiles/source.glb","glb");
        writeFile(root+"/!Notes/readme.txt","x");
        const auto sourceBefore=hashTree(root);

        BuildSettings settings;
        settings.projectRoot=root;
        settings.packageName="Desert_Rocks";
        settings.exclusions=defaultExclusions();
        const auto scan=PackageScanner::scan(settings);
        QVERIFY(scan.layout==Layout::MeshFlow);
        QCOMPARE(scan.packages.size(),9);
        QVERIFY(!packageOf(scan,"Blend_Resculpt")->found);           // an older pack: nothing reported
        QVERIFY(!scan.warnings.join(' ').contains("Blend_Resculpt"));
        const auto* project=packageOf(scan,"UE_Project");
        QVERIFY(project && project->found);
        QCOMPARE(QFileInfo(project->sourceFolder).fileName(),QStringLiteral("01_Desert_Rocks_Unreal_2026-11-21_23-20-36"));
        QCOMPARE(project->fileCount,1);                             // not Renders.zip, not the unpacked folder
        const auto* uefn=packageOf(scan,"UEFN_Source");
        QVERIFY(uefn && uefn->found);
        QCOMPARE(QFileInfo(uefn->sourceFolder).fileName(),QStringLiteral("01_Desert_Rocks_UEFN_2026-11-21_23-24-24"));
        QCOMPARE(uefn->fileCount,1);
        QCOMPARE(packageOf(scan,"Blend_Lowpoly")->fileCount,2);     // .blend1 excluded, Generated belongs to highpoly
        QCOMPARE(packageOf(scan,"Blend_Highpoly")->fileCount,2);
        // The sculpting set is its own archive and stays out of the final lowpoly one.
        writeFile(root+"/!Blend/Resculpting.001.blend","r");
        writeFile(root+"/!Blend/MeshInfo_BlendResculpting.json","{}");
        {
            const auto with=PackageScanner::scan(settings);
            QCOMPARE(packageOf(with,"Blend_Lowpoly")->fileCount,2);
            QCOMPARE(packageOf(with,"Blend_Highpoly")->fileCount,2);
            QCOMPARE(packageOf(with,"Blend_Resculpt")->fileCount,1);
            QVERIFY(packageOf(with,"Blend_Resculpt")->include && packageOf(with,"Blend_Resculpt")->warnings.isEmpty());
        }
        QFile::remove(root+"/!Blend/Resculpting.001.blend");
        QFile::remove(root+"/!Blend/MeshInfo_BlendResculpting.json");
        QCOMPARE(packageOf(scan,"ZBrush")->fileCount,2);            // only !ZBrush/ZTL (with its MeshInfo)
        QCOMPARE(packageOf(scan,"FBX")->fileCount,3);               // FBX with its Textures and MeshInfo
        QVERIFY(packageOf(scan,"GLB")->warnings.join(' ').contains("MeshInfo_GLB.json not found"));
        QCOMPARE(packageOf(scan,"GLB")->fileCount,1);
        QCOMPARE(packageOf(scan,"GLTF")->fileCount,2);              // .gltf with its MeshInfo_GLTF.json
        QVERIFY(packageOf(scan,"GLTF")->warnings.isEmpty());
        for(const auto& p:scan.packages)if(p.category!="Blend_Resculpt")QVERIFY2(p.include,qPrintable(p.category));
        QVERIFY(!packageOf(scan,"Previews") && !packageOf(scan,"Unreal") && !packageOf(scan,"Blender"));
        QVERIFY(scan.warnings.join(' ').contains("!Notes"));
        const QString notes=scan.notes.join('\n');
        QVERIFY(notes.contains("!Renders is skipped") && notes.contains("!SourceFiles is skipped"));
        QVERIFY(!notes.contains("FinalProject/") && notes.contains("!Desert_Rocks_FBX.zip") && notes.contains("job.json"));
        QVERIFY(notes.contains("01_Desert_Rocks_UEFN_2026-11-21_23-24-24"));
        QCOMPARE(scan.meshTempFiles,qint64(1));
        QCOMPARE(scan.meshTempBytes,qint64(5000));

        // Without .ztl files the Mesh folder is kept, whatever the option says.
        QJsonObject args=settings.toJson();
        args.insert("clear_mesh_temp",true);
        args.insert("packages",QJsonArray{QJsonObject{{"category","GLB"},{"source_folder",root+"/!Unreal/GLB"}}});
        QFile::rename(root+"/!ZBrush/ZTL/Desert_Stones_01_01.ztl",root+"/!ZBrush/ZTL/hold.bin");
        auto kept=dispatcher->invokeSync("package.build_archives",args,Caller::Ui);
        QVERIFY2(kept.ok,qPrintable(kept.error));
        QVERIFY(!kept.data.value("mesh_temp").toObject().value("cleared").toBool());
        QVERIFY(QFileInfo::exists(root+"/!ZBrush/Mesh/Generated.001/high.obj"));
        QFile::rename(root+"/!ZBrush/ZTL/hold.bin",root+"/!ZBrush/ZTL/Desert_Stones_01_01.ztl");

        // Full build: every archive verified, then !ZBrush/Mesh goes to the Recycle Bin.
        args.remove("packages");
        args.insert("overwrite_existing",true);
        const auto built=dispatcher->invokeSync("package.build_archives",args,Caller::Ui);
        QVERIFY2(built.ok,qPrintable(built.error));
        QCOMPARE(built.data.value("built").toInt(),8);
        QCOMPARE(ArchiveValidator::validate(root+"/Output/Desert_Rocks_GLTF.zip").fileEntries,2);
        QVERIFY(QFileInfo::exists(root+"/Output/Desert_Rocks_MeshInfo_GLTF.json"));
        const auto mesh=built.data.value("mesh_temp").toObject();
        QVERIFY2(mesh.value("cleared").toBool(),qPrintable(mesh.value("reason").toString()));
        QVERIFY(!QFileInfo::exists(root+"/!ZBrush/Mesh"));
        const QString output=root+"/Output";
        const auto low=ArchiveValidator::validate(output+"/Desert_Rocks_Blend_Lowpoly.zip");
        QVERIFY2(low.ok,qPrintable(low.errors.join('\n')));
        QCOMPARE(low.fileEntries,2);
        QCOMPARE(ArchiveValidator::validate(output+"/Desert_Rocks_Blend_Highpoly.zip").fileEntries,2);
        QCOMPARE(ArchiveValidator::validate(output+"/Desert_Rocks_ZBrush.zip").fileEntries,2);
        // Info JSON files are copied to the output under their own names, Unreal/UEFN from the newest export.
        const auto readText=[](const QString& path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};
        QCOMPARE(readText(output+"/Desert_Rocks_MeshInfo_BlendFinal.json"),QByteArray("{\"blend\":\"final\"}"));
        QCOMPARE(readText(output+"/Desert_Rocks_MeshInfo_BlendGenerated.json"),QByteArray("{\"blend\":\"generated\"}"));
        QCOMPARE(readText(output+"/Desert_Rocks_MeshInfo_FBX.json"),QByteArray("{\"fbx\":1}"));
        QCOMPARE(readText(output+"/Desert_Rocks_MeshInfo_ZTL.json"),QByteArray("{\"ztl\":1}"));
        QCOMPARE(readText(output+"/Desert_Rocks_ProjectInfoUE.json"),QByteArray("{\"ue\":\"latest\"}"));
        QCOMPARE(readText(output+"/Desert_Rocks_ProjectInfoUEFN.json"),QByteArray("{\"uefn\":\"latest\"}"));
        QVERIFY(!QFileInfo::exists(output+"/Desert_Rocks_MeshInfo_GLB.json"));
        QCOMPARE(QDir(output).entryList({"MeshInfo_*","ProjectInfo*"},QDir::Files).size(),0);
        QCOMPARE(QDir(output).entryList({"*.meshflow-partial"},QDir::Files).size(),0);
        QString glbWarnings;
        for(const auto& a:built.data.value("archives").toArray())
            if(a.toObject().value("category").toString()=="GLB")glbWarnings=a.toObject().value("warnings").toVariant().toStringList().join(' ');
        QVERIFY(glbWarnings.contains("MeshInfo_GLB.json not found"));
        // Export ZIPs are copied byte for byte under the package name.
        const auto sameBytes=[](const QString& a,const QString& b){QFile fa(a),fb(b);return fa.open(QIODevice::ReadOnly) && fb.open(QIODevice::ReadOnly) && fa.readAll()==fb.readAll();};
        // The engine version of the UE project ZIP stays in the name.
        QVERIFY(sameBytes(output+"/Desert_Rocks_UE_Project_5_8.zip",final+"/01_Desert_Rocks_Unreal_2026-11-21_23-20-36/Pack_01_Desert_Rocks_Project_5_8.zip"));
        QVERIFY(!QFileInfo::exists(output+"/Desert_Rocks_UE_Project.zip"));
        QCOMPARE(engineVersionSuffix("Pack_02_Red_Project_5_9.zip"),QStringLiteral("_5_9"));
        QCOMPARE(engineVersionSuffix("Pack_02_Red_Project.zip"),QString());
        QCOMPARE(engineVersionSuffix("Pack_02_Red_Renders.zip"),QString());
        QCOMPARE(withEngineVersion("X_UE_Project.zip","_5_8"),QStringLiteral("X_UE_Project_5_8.zip"));
        QCOMPARE(withEngineVersion("X_UE_Project_5_8.zip","_5_8"),QStringLiteral("X_UE_Project_5_8.zip"));
        QCOMPARE(withEngineVersion("X_UE_Project.zip",QString()),QStringLiteral("X_UE_Project.zip"));
        QVERIFY(sameBytes(output+"/Desert_Rocks_UEFN_Source.zip",final+"/01_Desert_Rocks_UEFN_2026-11-21_23-24-24/01_Desert_Rocks_UEFN_Source.zip"));
        // Sources other than the cleared temp folder are untouched, the root blend included.
        auto after=hashTree(root);
        for(auto it=after.begin();it!=after.end();)it=it.key().startsWith("Output/")?after.erase(it):std::next(it);
        auto before=sourceBefore;
        before.remove("!ZBrush/Mesh/Generated.001/high.obj");
        QCOMPARE(after,before);
    }

    // --- Blender Processing (AI Retopo Toolkit bridge), synthetic files only ---------
    void blenderNames() {
        using namespace MeshFlow::Blender;
        QCOMPARE(defaultAssetName("D:/Work/Packs/!Test3"),QStringLiteral("Test3"));
        QCOMPARE(defaultAssetName("D:/Work/Packs/07_Desert_Rocks_Arc_TEST"),QStringLiteral("Desert_Rocks_Arc_TEST"));
        QCOMPARE(defaultAssetName("D:/Work/Packs/!12 - cliffs"),QStringLiteral("Cliffs"));
        QCOMPARE(defaultAssetName("D:/Work/Packs/03"),QStringLiteral("03"));        // nothing but the number
        QCOMPARE(defaultAssetName("D:/Work/Packs/3D_Rocks"),QStringLiteral("3D_Rocks"));
        QCOMPARE(defaultAssetName("D:/Work/Packs/! desert rocks-2 !"),QStringLiteral("Desert_Rocks_2"));
        QCOMPARE(normalizeAssetName("  old   barrels.v2 "),QStringLiteral("Old_Barrels_V2"));
        QCOMPARE(normalizeAssetName("!!!"),QString());
        QCOMPARE(QDir::fromNativeSeparators(workingBlendPath("D:/Work/!Test3","Test3")),QStringLiteral("D:/Work/!Test3/Test3.blend"));
        const auto id=newJobId();
        QVERIFY(isValidJobId(id));
        QVERIFY(!isValidJobId(id.toUpper()) || id==id.toUpper());
        QVERIFY(!isValidJobId("../../etc"));
    }

    void blenderSourceCheck() {
        using namespace MeshFlow::Blender;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/!Pack";
        writeFile(pack+"/01_Frame/mesh (1).glb","glTF");
        writeFile(pack+"/01_Frame/preview.png","png");
        writeFile(pack+"/02_Frame/rock.FBX","fbx");
        auto ok=checkSource(pack,defaultAssetName(pack),"AUTO");
        QVERIFY2(ok.errors.isEmpty(),qPrintable(ok.errors.join('\n')));
        QCOMPARE(ok.meshes.size(),2);
        QCOMPARE(QFileInfo(ok.blendPath).fileName(),QStringLiteral("Pack.blend"));
        QCOMPARE(checkSource(pack,"Pack","GLB").meshes.size(),1);
        QVERIFY(!checkSource(pack,"Pack","OBJ").errors.isEmpty());          // no OBJ meshes
        QVERIFY(!checkSource(temp.path()+"/missing","X","AUTO").errors.isEmpty());
        QVERIFY(!checkSource("relative/folder","X","AUTO").errors.isEmpty());
        QVERIFY(!checkSource(pack,"!!","AUTO").errors.isEmpty());            // unusable name
        writeFile(pack+"/Pack_import_manifest.json","{}");                    // a run already happened here
        QVERIFY(checkSource(pack,"Pack","AUTO").errors.join(' ').contains("already exists"));
    }

    void blenderPipelineOptions() {
        using namespace MeshFlow::Blender;
        PipelineOptions initial;                                 // the start dialog's defaults
        QVERIFY(initial.zbrush() && initial.skipRebake && initial.resize && initial.tempCleanup && initial.render);
        QVERIFY(initial.exportFbx && initial.exportGlb && initial.exportGltf && initial.versionIndex==1);
        QCOMPARE(initial.toJson().value("glb_mode").toString(),QStringLiteral("ASSET_POSITIONS"));
        QCOMPARE(initial.toJson().value("gltf_mode").toString(),QStringLiteral("SOURCE_AND_LODS"));
        QVERIFY(!initial.toJson().contains("resculpt_blend"));  // Unreal preset only
        PipelineOptions defaults;
        defaults.preset="UNREAL";
        auto json=defaults.toJson();
        QCOMPARE(json.value("preset").toString(),QStringLiteral("UNREAL"));
        QVERIFY(json.value("resculpt_blend").toBool());
        QCOMPARE(json.value("name_index").toString(),QStringLiteral("00"));
        QCOMPARE(json.value("version_index").toString(),QStringLiteral("01"));
        QCOMPARE(json.value("fbx_normal_maps").toString(),QStringLiteral("BOTH"));
        QVERIFY(!json.contains("skip_rebake"));                 // ZBrush-only keys stay out
        QVERIFY(!defaults.stages().join(' ').contains("ZBrush"));

        PipelineOptions zbrush;
        zbrush.preset="UNREAL_ZBRUSH";
        zbrush.skipRebake=true;
        zbrush.engine="UNITY";
        zbrush.nameIndex=3;
        zbrush.versionIndex=12;
        zbrush.exportFbx=false;
        json=zbrush.toJson();
        QVERIFY(json.value("skip_rebake").toBool());
        QVERIFY(!json.value("topology_guard_high").toBool());   // no guard without the rebake
        QCOMPARE(json.value("name_index").toString(),QStringLiteral("03"));
        const auto back=PipelineOptions::fromJson(json);
        QVERIFY(back.zbrush() && back.skipRebake && back.engine=="UNITY" && back.nameIndex==3 && back.versionIndex==12 && !back.exportFbx && back.exportGlb);
        QVERIFY(zbrush.stages().join(' ').contains("ZBrush"));
        QVERIFY(zbrush.problems().isEmpty());

        PipelineOptions bad;
        bad.exportFbx=bad.exportGlb=bad.exportGltf=false;
        QVERIFY(bad.problems().join(' ').contains("FBX, GLB"));
        bad.exportGltf=true;
        QVERIFY(bad.problems().isEmpty());
        bad.gltfMode="SEPARATE";                                 // a GLB layout
        QVERIFY(!bad.problems().isEmpty());
        bad=PipelineOptions{};
        bad.engine="UNITY";
        bad.glbMode="AUTO";                                      // Unreal only
        QVERIFY(!bad.problems().isEmpty());
        PipelineOptions switched;
        switched.render=switched.tempCleanup=switched.uvRepair=false;
        switched.exportGltf=true;switched.gltfEmbedTextures=true;
        const auto read=PipelineOptions::fromJson(switched.toJson());
        QVERIFY(!read.render && !read.tempCleanup && !read.uvRepair && read.exportGltf && read.gltfEmbedTextures);
        QVERIFY(!read.stages().contains("Auto Render") && !read.stages().contains("Clear Temporary Files"));
        bad=PipelineOptions{};
        bad.engine="UNITY";
        bad.nameIndex=100;                                       // Unity name index has two digits
        QVERIFY(!bad.problems().isEmpty());
        bad=PipelineOptions{};
        bad.fbxNormalMaps="SIDEWAYS";
        QVERIFY(!bad.problems().isEmpty());
    }

    void blenderSessionProtocol() {
        using namespace MeshFlow::Blender;
        QTemporaryDir temp;
        const Session session(temp.path());
        const auto id=newJobId();
        QVERIFY(!session.submit(id,"status.get",{}).isEmpty());              // no session.json yet
        writeFile(temp.path()+"/session.json",QJsonDocument(QJsonObject{{"protocol",1},{"pid",42},{"updated_at",nowUnix()-5},{"blend",""}}).toJson());
        QDir(temp.path()).mkpath("inbox");
        QVERIFY(session.info().has_value());
        QVERIFY(qAbs(session.heartbeatAge(nowUnix())-5)<1.5);
        QCOMPARE(session.submit(id,"pipeline.start",{{"source_dir","D:/x"}}),QString());
        QVERIFY(!QFileInfo::exists(temp.path()+"/inbox/"+id+".tmp"));
        QFile request(temp.path()+"/inbox/"+id+".json");
        QVERIFY(request.open(QIODevice::ReadOnly));
        const auto json=QJsonDocument::fromJson(request.readAll()).object();
        QCOMPARE(json.value("protocol").toInt(),1);
        QCOMPARE(json.value("action").toString(),QStringLiteral("pipeline.start"));
        QCOMPARE(json.value("arguments").toObject().value("source_dir").toString(),QStringLiteral("D:/x"));
        QCOMPARE(session.status(id).value("state").toString(),QStringLiteral("pending"));
        writeFile(temp.path()+"/jobs/"+id+"/status.json",QJsonDocument(QJsonObject{{"id",id},{"state","running"}}).toJson());
        QCOMPARE(session.status(id).value("state").toString(),QStringLiteral("running"));
        QCOMPARE(session.status("bad").value("state").toString(),QStringLiteral("failed"));
    }

    void blenderObserve() {
        using namespace MeshFlow::Blender;
        const double now=nowUnix();
        const QJsonObject fresh{{"updated_at",now-1}},old{{"updated_at",now-120}};
        QVERIFY(observe({},false,{{"state","pending"}},true,now).state==JobState::Launching);
        QVERIFY(observe(fresh,true,{{"state","pending"}},true,now).state==JobState::Pending);
        QVERIFY(observe(fresh,true,{{"state","running"}},true,now).state==JobState::Running);
        QVERIFY(observe(fresh,true,{{"state","paused"}},true,now).state==JobState::Paused);
        const auto stalled=observe(old,true,{{"state","running"}},true,now);
        QVERIFY(stalled.state==JobState::Running);
        QVERIFY(stalled.stalled);
        // A worker that exits mid-job is never reported as completed.
        QVERIFY(observe(fresh,true,{{"state","running"}},false,now).state==JobState::Interrupted);
        QVERIFY(observe({},false,{{"state","pending"}},false,now).state==JobState::Interrupted);
        QVERIFY(observe(fresh,true,{{"state","completed"}},false,now).state==JobState::Completed);
        const auto failed=observe(fresh,true,{{"state","failed"},{"error","No supported source meshes found"}},true,now);
        QVERIFY(failed.state==JobState::Failed);
        QCOMPARE(failed.message,QStringLiteral("No supported source meshes found"));
        QVERIFY(observe(fresh,true,{{"state","dispatched"}},true,now).state==JobState::Dispatched);
    }

    void blenderJobStoreAndEvents() {
        using namespace MeshFlow::Blender;
        QTemporaryDir temp;
        JobStore store(temp.path()+"/store");
        const QString sessionDir=temp.path()+"/session";
        writeFile(sessionDir+"/session.json",QJsonDocument(QJsonObject{{"pid",QCoreApplication::applicationPid()},{"updated_at",nowUnix()}}).toJson());
        JobRecord record;
        record.jobId=newJobId();
        record.sessionDir=sessionDir;
        record.pid=QCoreApplication::applicationPid();             // a live process
        record.sourceDir="D:/Packs/!Test2";
        record.assetName="Test2";
        record.blendPath="D:/Packs/!Test2/Test2.blend";
        record.startedAt=nowUnix();
        record.state=JobState::Pending;
        QVERIFY(store.save(record,true));
        QCOMPARE(store.active()->jobId,record.jobId);

        const QString status=sessionDir+"/jobs/"+record.jobId+"/status.json";
        writeFile(status,QJsonDocument(QJsonObject{{"id",record.jobId},{"state","running"},
            {"progress",QJsonObject{{"phase",1},{"batch_total_count",2},{"batch_imported_count",1}}}}).toJson());
        record=refreshJob(store,record);
        QVERIFY(record.state==JobState::Running);
        QVERIFY(store.events().isEmpty());

        const QJsonObject phase1{{"ok",true},{"summary",QJsonObject{{"total_files",2},{"successful_files",2}}}};
        const QJsonObject phase2{{"ok",true},{"summary",QJsonObject{{"total_files",2},{"successful_files",2}}}};
        writeFile(status,QJsonDocument(QJsonObject{{"id",record.jobId},{"state","completed"},{"blend",record.blendPath},
            {"phase1",phase1},{"phase2",phase2},{"phase1_report","D:/r/p1"},{"phase2_report","D:/r/p2"},
            {"assets",QJsonArray{QJsonObject{{"collection","Test2_01_01_Collection"}},QJsonObject{{"collection","Test2_01_02_Collection"}}}}}).toJson());
        record=refreshJob(store,record);
        QVERIFY(record.state==JobState::Completed);
        record=refreshJob(store,record);                             // terminal: nothing new
        auto events=store.events();
        QCOMPARE(events.size(),1);
        QCOMPARE(events[0].value("event").toString(),QStringLiteral("pipeline.completed"));
        const auto payload=events[0].value("payload").toObject();
        QCOMPARE(payload.value("phase1_successful").toInt(),2);
        QCOMPARE(payload.value("phase2_successful").toInt(),2);
        QCOMPARE(payload.value("assets").toInt(),2);
        QCOMPARE(payload.value("verification").toString(),QStringLiteral("pending"));
        // Delivery is deduplicated by job id, also across a "restart" (a new store object).
        JobStore reopened(temp.path()+"/store");
        QVERIFY(!reopened.emitEvent("pipeline.completed",*reopened.job(record.jobId),{}));
        QCOMPARE(reopened.events().size(),1);
        QVERIFY(reopened.job(record.jobId)->state==JobState::Completed);

        // A worker that is gone while the job runs: interrupted, with its own event.
        JobRecord lost=record;
        lost.jobId=newJobId();
        lost.pid=0;
        lost.state=JobState::Running;
        lost.lastStatus={};
        writeFile(sessionDir+"/jobs/"+lost.jobId+"/status.json",QJsonDocument(QJsonObject{{"id",lost.jobId},{"state","running"}}).toJson());
        QFile::remove(sessionDir+"/session.json");
        lost=refreshJob(store,lost);
        QVERIFY(lost.state==JobState::Interrupted);
        QVERIFY(store.hasEvent("pipeline.interrupted",lost.jobId));
        QVERIFY(!store.hasEvent("pipeline.completed",lost.jobId));
    }

    void blenderTools() {
        QTemporaryDir temp;
        ToolRegistry blenderRegistry;
        Blender::registerTools(blenderRegistry,temp.path()+"/store");
        PathPolicy blenderPolicy;
        ToolDispatcher blenderDispatcher(blenderRegistry,blenderPolicy);
        for(const auto* id:{"blender.pipeline_start","blender.pipeline_status","blender.job_status","blender.assets_list","blender.assets_rerender",
                            "blender.assets_relod","blender.assets_rebake","blender.assets_rename","blender.assets_reexport","blender.operators_list","blender.operators_describe",
                            "blender.operator_run","blender.settings_describe","blender.settings_set","blender.scripts_list","blender.script_run"})
            QVERIFY2(blenderRegistry.contains(id) && blenderRegistry.descriptor(id)->available,id);
        QVERIFY(blenderRegistry.descriptor("blender.pipeline_start")->requiresConfirmation);
        QVERIFY(!blenderRegistry.descriptor("blender.assets_list")->requiresConfirmation);
        QVERIFY(blenderRegistry.descriptor("blender.assets_reexport")->requiresConfirmation);
        // A bad source path is refused before any Blender is started.
        const auto bad=blenderDispatcher.invokeSync("blender.pipeline_start",{{"source_dir",temp.path()+"/no_such_pack"}},Caller::Ui);
        QVERIFY(!bad.ok);
        QVERIFY(!QFileInfo::exists(temp.path()+"/store/jobs.json"));
        // Agents need the user's confirmation for the pipeline.
        blenderPolicy.allow(temp.path());
        QVERIFY(!blenderDispatcher.invokeSync("blender.pipeline_start",{{"source_dir",temp.path()}},Caller::Agent).ok);
        // Without a worker the asset tools explain what is missing instead of hanging.
        const auto noWorker=blenderDispatcher.invokeSync("blender.assets_list",{},Caller::Ui);
        QVERIFY(!noWorker.ok);
        QVERIFY(noWorker.error.contains("No Blender worker"));
        QVERIFY(!blenderDispatcher.invokeSync("blender.pipeline_status",{},Caller::Ui).ok);
        const QString id=Blender::newJobId();
        const QDir session(temp.path()+"/portable-session");
        QVERIFY(QDir().mkpath(session.filePath("jobs/"+id)));
        const auto write=[&session](const QString& name,const QJsonObject& object) {
            QFile file(session.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(object).toJson())>0;
        };
        QVERIFY(write("session.json",{{"protocol",1},{"pid",0},{"updated_at",Blender::nowUnix()}}));
        QVERIFY(write("jobs/"+id+"/status.json",{{"protocol",1},{"id",id},{"action","pipeline.start"},
            {"state","completed"},{"timings",QJsonObject{{"total_seconds",553.024}}}}));
        const QJsonObject args{{"job_id",id},{"session_dir",session.absolutePath()}};
        const auto portable=blenderDispatcher.invokeSync("blender.pipeline_status",args,Caller::Agent);
        QVERIFY2(portable.ok,qPrintable(portable.error));
        QCOMPARE(portable.data.value("state").toString(),QStringLiteral("completed"));
        const auto status=portable.data.value("last_status").toObject();
        QCOMPARE(status.value("timings").toObject().value("total_seconds").toDouble(),553.024);
        QVERIFY(!blenderDispatcher.invokeSync("blender.pipeline_status",
            {{"job_id",id},{"session_dir",temp.path()+"/../outside"}},Caller::Agent).ok);
    }
    void activityTracker() {
        QTemporaryDir temp;
        ToolRegistry tools;
        const auto add=[&tools](const QString& id,bool writes,std::function<ToolResult()> body) {
            ToolDescriptor d;
            d.id=id;d.module="test";d.title=id.toUpper();d.writesFiles=writes;d.requiresConfirmation=writes;
            tools.registerTool(d,[body](const QJsonObject&,ToolContext& context){context.info("working");return body();});
        };
        add("test.write",true,[]{return ToolResult::success({});});
        add("test.read",false,[]{return ToolResult::success({});});
        add("test.fail",true,[]{return ToolResult::failure("broken\nsecond line");});
        add("test.cancel",true,[]{return ToolResult::cancel();});
        PathPolicy paths;
        ToolDispatcher calls(tools,paths);
        const QString history=temp.path()+"/activity.json";
        {
            ActivityTracker tracker(calls,history);
            QList<ActivityEntry> ended;
            connect(&tracker,&ActivityTracker::taskFinished,this,[&ended](const ActivityEntry& e){ended<<e;});
            const auto run=[&](const QString& id,Caller caller) {
                auto* call=calls.invokeAsync(id,{},caller);
                QSignalSpy finished(call,&ToolCall::finished);
                QVERIFY(finished.wait(10000));
            };
            run("test.write",Caller::Ui);
            run("test.read",Caller::Ui);   // quick and read-only: silent
            run("test.cancel",Caller::Ui); // cancelled: silent
            run("test.fail",Caller::Ui);
            run("test.write",Caller::Agent); // refused (no approval): never started
            QCOMPARE(ended.size(),2);
            QVERIFY(ended.at(0).state==ActivityState::Done);
            QCOMPARE(ended.at(0).title,QStringLiteral("TEST.WRITE"));
            QCOMPARE(ended.at(0).detail,QStringLiteral("working"));
            QVERIFY(ended.at(1).state==ActivityState::Failed);
            QCOMPARE(ended.at(1).detail,QStringLiteral("broken"));
            QCOMPARE(tracker.recentDone().size(),1);
            QVERIFY(tracker.running().isEmpty());
            QCOMPARE(tracker.queuedCount(),0);

            // A job outside of the core: only a running one reports its end.
            tracker.finishExternal("job:old",true,{},1000);
            QCOMPARE(ended.size(),2);
            tracker.setExternal("job:1","Pipeline","blender","phase 1",0.25,5000);
            QCOMPARE(tracker.running().size(),1);
            QVERIFY(tracker.running().first().durationMs>=5000);
            tracker.finishExternal("job:1",true,"done",7000);
            tracker.finishExternal("job:1",true,"done",7000);
            QCOMPARE(ended.size(),3);
            QCOMPARE(tracker.recentDone().first().title,QStringLiteral("Pipeline"));
            for(int i=0;i<12;++i) {
                tracker.setExternal("job:n","Job","blender",{},-1);
                tracker.finishExternal("job:n",true,{},1);
            }
            QCOMPARE(tracker.recentDone().size(),ActivityTracker::kRecentLimit);
        }
        // The recent successful tasks survive a restart.
        ActivityTracker again(calls,history);
        QCOMPARE(again.recentDone().size(),ActivityTracker::kRecentLimit);
        QCOMPARE(again.recentDone().first().title,QStringLiteral("Job"));
        ToolDescriptor start;
        start.id="blender.pipeline_start";start.writesFiles=true;
        QVERIFY(!ActivityTracker::notable(start,60000));
        ToolDescriptor read;
        read.id="x.read";
        QVERIFY(!ActivityTracker::notable(read,ActivityTracker::kLongTaskMs-1));
        QVERIFY(ActivityTracker::notable(read,ActivityTracker::kLongTaskMs));
    }
    // Stages, measured time, unique assets and publication state of one synthetic pack.
    void projectInspectionAndStatistics() {
        using namespace MeshFlow::Projects;
        QTemporaryDir temp;
        const QString library=temp.path()+"/library";
        const QString pack=library+"/01_Desert_Rocks";
        QDir().mkpath(library+"/notes");                 // not a pack
        writeFile(pack+"/pack.layout.json","{}");
        writeFile(pack+"/batch_reports/20261127_014828_aa/summary.json",R"({"phase":1,"timings":{"phase1_seconds":300,"phase2_seconds":null}})");
        writeFile(pack+"/batch_reports/20261127_015344_bb_phase2/summary.json",
                  R"({"phase":2,"timings":{"phase1_seconds":300,"phase2_seconds":200,"handoff_seconds":1}})");
        writeFile(pack+"/!Blend/MeshInfo_BlendFinal.json",R"({"assets":[{"name":"a"},{"name":"b"},{"name":"c"}],"totals":{"meshes":18}})");
        writeFile(pack+"/!Unreal/FinalProject/01_Desert_Rocks_Unreal_2026-11-25_10-00-00/PipelineReportUE.json",
                  R"({"status":"partial","elapsed_seconds":100,"started_at_utc":"2026-11-25T05:00:00+00:00"})");
        writeFile(pack+"/!Unreal/FinalProject/01_Desert_Rocks_Unreal_2026-11-25_11-00-00/PipelineReportUE.json",
                  R"({"status":"passed","elapsed_seconds":50,"started_at_utc":"2026-11-25T06:00:00+00:00"})");
        writeFile(pack+"/Marketplace/FabUpload.json",
                  R"({"listing_id":"abc-123-def","steps":{"submit":{"status":"done","at":"2026-11-27T00:06:43"}}})");
        QCOMPARE(findPacks(library),QStringList{pack});

        auto record=inspectPack(pack);
        const auto stage=[&record](const char* id){return record.value("stages").toObject().value(id).toObject();};
        QCOMPARE(record.value("assets").toInt(),3);
        QCOMPARE(stage("blender").value("state").toString(),QStringLiteral("done"));
        QCOMPARE(stage("blender").value("seconds").toDouble(),501.0);
        QCOMPARE(stage("unreal").value("state").toString(),QStringLiteral("done"));
        QCOMPARE(stage("unreal").value("seconds").toDouble(),150.0);
        QCOMPARE(stage("unreal").value("runs").toInt(),2);
        QCOMPARE(stage("uefn").value("state").toString(),QStringLiteral("none"));
        QVERIFY(stage("uefn").value("seconds").isNull());     // not measured is not zero
        QCOMPARE(stage("draft").value("state").toString(),QStringLiteral("done"));
        QCOMPARE(record.value("publication").toObject().value("status").toString(),QStringLiteral("in_review"));
        QCOMPARE(record.value("machine_seconds").toDouble(),651.0);
        // MID and LOW of an asset are one asset: the Unreal report wins over mesh lists.
        writeFile(pack+"/Output/Pack_ProjectInfoUE.json",R"({"geometry":{"assets":2,"unique_meshes":4}})");
        QCOMPARE(inspectPack(pack).value("assets").toInt(),2);
        QVERIFY(!QFileInfo::exists(projectFilePath(pack)));  // inspecting writes nothing
        // An older export without a timing report still counts as done, with no time.
        writeFile(pack+"/!Unreal/FinalProject/01_Desert_Rocks_UEFN_2026-11-20_10-00-00/ProjectInfoUEFN.json","{}");
        writeFile(pack+"/!Unreal/FinalProject/01_Desert_Rocks_UEFN_2026-11-20_10-00-00/Source.zip","zip");
        record=inspectPack(pack);
        QCOMPARE(stage("uefn").value("state").toString(),QStringLiteral("done"));
        QVERIFY(stage("uefn").value("seconds").isNull());

        ProjectStore store(temp.path()+"/projects.json");
        QString error;
        QCOMPARE(store.scan(library,&error).value("packs").toArray().size(),1);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QVERIFY(store.setState(pack,{{"status","sold"}},&error).isEmpty());
        QVERIFY(error.contains("status must be"));
        error.clear();
        record=store.setState(pack,{{"status","published"},{"notes","ok"}},&error);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QCOMPARE(record.value("publication").toObject().value("source").toString(),QStringLiteral("manual"));
        QCOMPARE(record.value("publication").toObject().value("published_at").toString(),QDate::currentDate().toString(Qt::ISODate));
        QCOMPARE(record.value("publication").toObject().value("submitted_at").toString(),QStringLiteral("2026-11-27T00:06:43"));
        store.recordRun(pack,"package","package.build_archives",QDateTime::currentDateTime(),12.5,true,false);
        store.scan(library,&error);
        record=store.packs().first().toObject();
        QCOMPARE(stage("package").value("seconds").toDouble(),12.5);
        auto totals=statistics(store.packs());
        QCOMPARE(totals.value("packs").toInt(),1);
        QCOMPARE(totals.value("assets").toInt(),2);
        QCOMPARE(totals.value("seconds_per_asset").toDouble(),(651.0+12.5)/2);
        // A test pack can be left out; a vanished pack stays in the database.
        store.setState(pack,{{"excluded",true},{"status","auto"}},&error);
        QCOMPARE(statistics(store.packs()).value("packs").toInt(),0);
        QCOMPARE(store.packs().first().toObject().value("publication").toObject().value("status").toString(),QStringLiteral("in_review"));
        QVERIFY(QDir(pack).removeRecursively());
        store.scan(library,&error);
        QVERIFY(store.packs().first().toObject().value("missing").toBool());
        QCOMPARE(durationText(-1),QStringLiteral("—"));
        QCOMPARE(durationText(3720),QStringLiteral("1 h 02 min"));
        QCOMPARE(RunRecorder::stageOfTool("market.add_format"),QStringLiteral("draft"));
        QVERIFY(RunRecorder::stageOfTool("unreal.run_ue").isEmpty());
    }

    // The queue runs the stages through the tools, skips satisfied ones and passes blocked packs.
    void taskQueue() {
        using namespace MeshFlow::Queue;
        QTemporaryDir temp;
        const QString first=temp.path()+"/01_First",second=temp.path()+"/02_Second";
        writeFile(first+"/!SourceFiles/a.glb","glb");
        writeFile(second+"/!SourceFiles/a.glb","glb");
        ToolRegistry tools;
        QStringList calls;
        const auto add=[&tools](const QString& id,ToolHandler handler) {
            ToolDescriptor d;d.id=id;d.module="test";d.title=id;
            tools.registerTool(d,std::move(handler));
        };
        QMutex mutex;
        const auto note=[&](const QString& text){QMutexLocker lock(&mutex);calls<<text;};
        add("blender.prepare_pack",[&](const QJsonObject& a,ToolContext&){note("prepare "+QFileInfo(a.value("source_dir").toString()).fileName());return ToolResult::success({});});
        add("blender.pipeline_start",[&](const QJsonObject& a,ToolContext&){
            const QString root=QDir::fromNativeSeparators(a.value("source_dir").toString());
            // Options queued with a pack apply to that pack only.
            if(a.value("options").toObject().value("lod_preset").toString()==(root.endsWith("01_First")?"detailed":"standard"))note("options ok "+QFileInfo(root).fileName());
            note("blender "+QFileInfo(root).fileName());
            if(root.endsWith("02_Second"))return ToolResult::failure("remesh failed");
            return ToolResult::success({{"job_id","job"},{"pid",0}});
        });
        add("blender.job_status",[&](const QJsonObject&,ToolContext&){return ToolResult::success({{"state","completed"}});});
        add("unreal.run_ue",[&](const QJsonObject& a,ToolContext&){
            const QString root=a.value("pack_root").toString();
            note("unreal "+QFileInfo(root).fileName());
            writeFile(root+"/!Unreal/FinalProject/x_Unreal_1/PipelineReportUE.json",R"({"status":"passed","elapsed_seconds":1})");
            return ToolResult::success({});
        });
        add("unreal.run_uefn",[&](const QJsonObject&,ToolContext&){note("uefn");return ToolResult::success({});}); // leaves no report
        // The media stage renders with Motion when Motion is found (checked at the end of this test).
        add("motion.gallery_render",[&](const QJsonObject& a,ToolContext&){
            const QString root=a.value("pack_root").toString();
            writeFile(root+"/Output/MediaGallery/FAB/gallery.manifest.json","{}");
            writeFile(root+"/Output/MediaGallery/FAB/01_Thumbnail.jpg","jpg");
            writeFile(root+"/Output/MediaGallery/FAB/02_A.jpg","jpg");
            return ToolResult::success({});
        });
        // Pin "Motion not found" (a configured exe that does not exist never falls back to an installed one).
        QCoreApplication::setOrganizationName("MeshFlow");
        QCoreApplication::setApplicationName("MeshFlowTests");
        QSettings().setValue("motion/executable",temp.path()+"/missing/MeshFlow Motion.exe");
        QVERIFY(!Motion::motionStatus().value("available").toBool());
        PathPolicy paths;
        ToolDispatcher dispatcher(tools,paths);
        const QString state=temp.path()+"/queue.json";
        {
            TaskQueue queue(dispatcher,state);
            queue.setPollInterval(20);
            QCOMPARE(queue.add({first},{"unreal","blender","prepare","media"},{{"lod_preset","detailed"}}),1);
            QCOMPARE(queue.add({second},{"unreal","blender","prepare","media"}),1);
            QCOMPARE(queue.items().first().steps.first().stage,QStringLiteral("prepare")); // pipeline order
            QVERIFY(!queue.writesToFab());
            QSignalSpy stopped(&queue,&TaskQueue::stopped);
            queue.start();
            QVERIFY(stopped.wait(10000));
            const auto& a=queue.items().at(0);
            const auto& b=queue.items().at(1);
            QCOMPARE(a.steps.at(0).status,StepStatus::Done);
            QCOMPARE(a.steps.at(1).status,StepStatus::Done);   // blender followed to completion
            QCOMPARE(a.steps.at(2).status,StepStatus::Done);   // unreal verified by its report
            // Motion renders the gallery; without Motion the step waits for the manual Photoshop work.
            QCOMPARE(a.steps.at(3).status,StepStatus::Waiting);
            QVERIFY(a.steps.at(3).message.contains("MeshFlow Motion is not installed"));
            QCOMPARE(b.steps.at(1).status,StepStatus::Failed);
            QCOMPARE(b.steps.at(2).status,StepStatus::Pending); // blocked behind the failure
            QCOMPARE(calls,(QStringList{"prepare 01_First","options ok 01_First","blender 01_First","unreal 01_First",
                                        "prepare 02_Second","options ok 02_Second","blender 02_Second"}));
            QCOMPARE(stopped.first().at(1).toInt(),2);

            // The gallery appears: Retry passes the manual step without calling anything.
            writeFile(first+"/MediaGallery/FAB/01_Thumbnail.jpg","jpg");
            writeFile(first+"/MediaGallery/FAB/02_A.jpg","jpg");
            queue.retry(0);
            queue.start();
            QVERIFY(stopped.wait(10000));
            QVERIFY(queue.items().at(0).finished());
            QCOMPARE(calls.size(),7);
            // The summary counts only the packs of this run, not the blocked one left alone.
            QCOMPARE(stopped.last().at(0).toInt(),1);
            QCOMPARE(stopped.last().at(1).toInt(),0);
            // A tool that reports success without the result is a failure; existing results are skipped.
            queue.clearFinished();
            queue.remove(0);
            QVERIFY(queue.items().isEmpty());
            queue.add({first},{"unreal","uefn"});
            queue.start();
            QVERIFY(stopped.wait(10000));
            QCOMPARE(queue.items().at(0).steps.at(0).message,QStringLiteral("Already done"));
            QCOMPARE(queue.items().at(0).steps.at(1).status,StepStatus::Failed);
        }
        // With Motion found, the media stage renders the gallery through motion.gallery_render.
        {
            writeFile(temp.path()+"/Motion/MeshFlow Motion.exe","exe");
            QSettings().setValue("motion/executable",temp.path()+"/Motion/MeshFlow Motion.exe");
            const QString third=temp.path()+"/03_Third";
            writeFile(third+"/!SourceFiles/a.glb","glb");
            TaskQueue queue(dispatcher,temp.path()+"/queue-motion.json");
            queue.setPollInterval(20);
            QCOMPARE(queue.add({third},{"media"}),1);
            QSignalSpy stopped(&queue,&TaskQueue::stopped);
            queue.start();
            QVERIFY(stopped.wait(10000));
            QCOMPARE(queue.items().at(0).steps.at(0).status,StepStatus::Done);
            QVERIFY(QFileInfo::exists(third+"/Output/MediaGallery/FAB/gallery.manifest.json"));
        }
        QSettings().remove("motion/executable");
        // The queue survives a restart.
        TaskQueue again(dispatcher,state);
        QCOMPARE(again.items().size(),1);
        QCOMPARE(again.items().at(0).steps.at(1).status,StepStatus::Failed);
        QVERIFY(!again.isRunning());
    }
    // The embedded bot against a loopback stand-in of the Telegram Bot API.
    void telegramRemote() {
        using namespace MeshFlow::Remote;
        const QString token="123456:abcdefghijklmnopqrstuvwxyz_ABC";
        BotConfig config{token,42,42};
        const auto update=[](qint64 id,qint64 user,qint64 chat,const QString& text){
            return QJsonObject{{"update_id",id},{"message",QJsonObject{{"from",QJsonObject{{"id",user}}},{"chat",QJsonObject{{"id",chat}}},{"text",text}}}};
        };
        QCOMPARE(TelegramBot::authorizedText(update(1,42,42,"/status extra"),config,"bot"),QStringLiteral("/status"));
        QCOMPARE(TelegramBot::authorizedText(update(1,42,42,"/status@bot"),config,"bot"),QStringLiteral("/status"));
        QVERIFY(TelegramBot::authorizedText(update(1,42,42,"/status@other"),config,"bot").isEmpty());
        QCOMPARE(TelegramBot::authorizedText(update(1,42,42,"/retry  2"),config,"bot"),QStringLiteral("/retry 2"));
        QCOMPARE(TelegramBot::authorizedText(update(1,42,42,"/pack@bot 3"),config,"bot"),QStringLiteral("/pack 3"));
        QCOMPARE(TelegramBot::authorizedText(update(1,42,42,"/retry all"),config,"bot"),QStringLiteral("/retry"));
        QVERIFY(TelegramBot::authorizedText(update(1,7,42,"/status"),config,"bot").isEmpty());
        QVERIFY(TelegramBot::authorizedText(update(1,42,7,"/status"),config,"bot").isEmpty());
        // Paths never leave the computer; details are opt-in.
        ActivityEntry entry;
        entry.title="Build Archives";entry.state=ActivityState::Failed;entry.durationMs=65000;
        entry.detail="Cannot write D:\\Work\\secret pack\\Output\\a.zip";
        const auto plain=RemoteService::notificationText(entry,"01_Rocks",false);
        QVERIFY(plain.contains("Build Archives") && plain.contains("1 min 05 s"));
        QVERIFY(!plain.contains("01_Rocks") && !plain.contains("Cannot write"));
        ActivityEntry named=entry;
        named.title="Blender pipeline · 01_Rocks";               // a pack name inside the title
        QVERIFY(!RemoteService::notificationText(named,"01_Rocks",false).contains("01_Rocks"));
        named.durationMs=12;                                      // the queue summary
        QVERIFY(!RemoteService::notificationText(named,{},false).contains("Duration"));
        QVERIFY(RemoteService::notificationText(named,"01_Rocks",true).contains("Blender pipeline · 01_Rocks"));
        const auto detailed=RemoteService::notificationText(entry,"01_Rocks",true);
        QVERIFY(detailed.contains("01_Rocks") && detailed.contains("Cannot write <path>"));
        QVERIFY(!detailed.contains("secret"));

        // Fake API: one stranger and one owner command, then an empty poll; the first
        // notification send is rate limited and must be retried.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList sentTexts;
        int polls=0,sends=0;
        connect(&server,&QTcpServer::newConnection,this,[&]{
            while(auto* socket=server.nextPendingConnection()) {
                auto buffer=std::make_shared<QByteArray>();
                connect(socket,&QTcpSocket::readyRead,this,[&,socket,buffer]{
                    buffer->append(socket->readAll());
                    const int head=buffer->indexOf("\r\n\r\n");
                    if(head<0)return;
                    static const QRegularExpression length("content-length: *(\\d+)",QRegularExpression::CaseInsensitiveOption);
                    const int size=length.match(QString::fromLatin1(buffer->left(head))).captured(1).toInt();
                    if(buffer->size()<head+4+size)return;
                    const QByteArray line=buffer->left(buffer->indexOf('\r'));
                    const auto body=QJsonDocument::fromJson(buffer->mid(head+4,size)).object();
                    buffer->clear();
                    QJsonObject reply{{"ok",true}};
                    QByteArray status="200 OK";
                    if(line.contains("answerCallbackQuery"))reply.insert("result",true);
                    else if(line.contains("getMe"))reply.insert("result",QJsonObject{{"username","bot"}});
                    else if(line.contains("getUpdates")) {
                        QJsonArray updates;
                        if(polls++==0)updates={update(10,7,7,"/status"),update(11,42,42,"/ping"),QJsonObject{{"update_id",12},{"callback_query",QJsonObject{{"id","q"},{"from",QJsonObject{{"id",42}}},{"data","ok:gone"},{"message",QJsonObject{{"message_id",5},{"chat",QJsonObject{{"id",42}}}}}}}}};
                        else if(polls>2)return; // later polls stay open like a real long poll
                        reply.insert("result",updates);
                    } else {
                        sentTexts<<body.value("text").toString();
                        QCOMPARE(body.value("chat_id").toInteger(),42);
                        if(body.value("text").toString().startsWith("NOTE") && sends++==0) {
                            status="429 Too Many Requests";
                            reply={{"ok",false},{"error_code",429},{"parameters",QJsonObject{{"retry_after",1}}}};
                        }
                    }
                    const QByteArray json=QJsonDocument(reply).toJson(QJsonDocument::Compact);
                    socket->write("HTTP/1.1 "+status+"\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                                  +QByteArray::number(json.size())+"\r\n\r\n"+json);
                    socket->disconnectFromHost();
                });
            }
        });
        QTemporaryDir temp;
        QString stored=token;
        const TokenStore tokens{[&]{return stored;},[&](const QString& t){stored=t;return true;},[&]{stored.clear();return true;}};
        ToolRegistry registry;
        PathPolicy policy;
        ToolDispatcher dispatcher(registry,policy);
        ActivityTracker tracker(dispatcher);
        const QUrl endpoint(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
        {
            RemoteService service(tracker,nullptr,temp.path(),tokens,nullptr,endpoint);
            QVERIFY(!service.settings().enabled);
            service.notify("NOTE while disabled");
            QCOMPARE(service.pending(),0);
            auto settings=service.settings();
            settings.userId=42;settings.chatId=42;
            QString error;
            QVERIFY(!service.apply(settings,"not-a-token",&error));
            QVERIFY(service.apply(settings,{},&error));
            QVERIFY2(service.start(&error),qPrintable(error));
            QTRY_VERIFY_WITH_TIMEOUT(sentTexts.join('|').contains("Pong"),10000);
            QCOMPARE(service.rejectedCount(),1);
            QCOMPARE(service.commandCount(),1);
            service.notify("NOTE one");
            QTRY_COMPARE_WITH_TIMEOUT(sentTexts.count("NOTE one"),2,20000); // retried after 429
            QTRY_COMPARE_WITH_TIMEOUT(service.pending(),0,10000);
            QVERIFY(service.deliveredCount()>=2);
            QTRY_VERIFY_WITH_TIMEOUT(sentTexts.join('|').contains("expired"),10000); // the button was answered
            QVERIFY(service.answer("/help").contains("/queue"));
            QVERIFY(service.answer("/run").contains("Unknown command"));
        }
        QFile file(temp.path()+"/telegram.json");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray saved=file.readAll();
        QVERIFY(!saved.contains(token.toUtf8()));           // the token is never written
        RemoteService again(tracker,nullptr,temp.path(),tokens,nullptr,endpoint);
        QVERIFY(again.settings().enabled);
        QCOMPARE(again.commandCount(),1);
        again.forgetToken();
        QVERIFY(stored.isEmpty() && !again.settings().enabled);
    }
    // Queue control from the chat: off by default, confirmed once, refused when unsafe.
    void telegramControlAndProgress() {
        using namespace MeshFlow::Remote;
        const QString token="123456:abcdefghijklmnopqrstuvwxyz_ABC";
        BotConfig config{token,42,42};
        const QJsonObject press{{"callback_query",QJsonObject{{"id","q"},{"from",QJsonObject{{"id",42}}},{"data","ok:abc"},
                                  {"message",QJsonObject{{"message_id",5},{"chat",QJsonObject{{"id",42}}}}}}}};
        QCOMPARE(TelegramBot::authorizedButton(press,config),QStringLiteral("ok:abc"));
        QVERIFY(TelegramBot::authorizedButton(press,BotConfig{token,7,42}).isEmpty());
        QVERIFY(TelegramBot::authorizedButton(press,BotConfig{token,42,7}).isEmpty());

        QTemporaryDir temp;
        const QString first=temp.path()+"/01_First",second=temp.path()+"/02_Second";
        QDir().mkpath(first);QDir().mkpath(second);
        ToolRegistry tools;
        std::atomic_bool release{false};
        ToolDescriptor d;d.id="unreal.run_ue";d.module="test";d.title="Slow Export";d.writesFiles=true;
        tools.registerTool(d,[&release](const QJsonObject&,ToolContext& context){
            context.progress({0.4,"working",0,0,0,0});
            while(!release.load() && !context.isCancelled())QThread::msleep(20);
            return context.isCancelled()?ToolResult::cancel():ToolResult::failure("broken");
        });
        PathPolicy paths;
        ToolDispatcher dispatcher(tools,paths);
        ActivityTracker tracker(dispatcher);
        Queue::TaskQueue queue(dispatcher);
        QString stored=token;
        const TokenStore tokens{[&]{return stored;},[](const QString&){return true;},[]{return true;}};
        RemoteService service(tracker,&queue,{},tokens);
        const auto button=[](const Reply& reply,int index){return reply.buttons.at(0).toArray().at(index).toObject().value("callback_data").toString();};

        queue.add({first},{"unreal"});
        QVERIFY(service.respond("/resume").text.contains("switched off"));   // off by default
        QVERIFY(service.respond("/resume").buttons.isEmpty());
        auto settings=service.settings();
        settings.control=true;settings.userId=42;settings.chatId=42;
        QString error;
        QVERIFY(service.apply(settings,{},&error));
        QVERIFY(service.respond("/pause").text.contains("not running"));
        QVERIFY(service.respond("/retry 9").text.contains("No such pack"));
        // Cancel, then the same button is dead.
        auto reply=service.respond("/resume");
        QCOMPARE(reply.buttons.size(),1);
        QVERIFY(service.press(button(reply,1)).text.contains("Nothing changed"));
        QVERIFY(service.press(button(reply,0)).text.contains("expired"));
        QVERIFY(!queue.isRunning());
        // A queue that would write to Fab is not started from the chat.
        queue.add({second},{"draft"});
        QVERIFY(service.respond("/resume").text.contains("on the computer"));
        queue.remove(1);
        reply=service.respond("/resume");
        QVERIFY(service.press(button(reply,0)).text.contains("started"));
        QVERIFY(queue.isRunning());
        QVERIFY(service.press(button(reply,0)).text.contains("expired")); // once only
        // Live progress shows the running task, without the pack name unless allowed.
        service.setLiveTiming(0,1);
        QTRY_VERIFY_WITH_TIMEOUT(service.liveText().contains("40 %"),5000);
        QVERIFY(service.liveText().contains("Slow Export") && service.liveText().contains("pack 1 of 1"));
        QVERIFY(!service.liveText().contains("01_First"));
        reply=service.respond("/stop");
        const auto stale=service.respond("/pause");
        QVERIFY(service.press(button(reply,0)).text.contains("Stop requested"));
        QTRY_VERIFY_WITH_TIMEOUT(!queue.isRunning(),5000);
        QVERIFY(service.press(button(stale,0)).text.contains("not running")); // the state is checked again
        QVERIFY(service.liveText().isEmpty());
        reply=service.respond("/retry 1");
        QVERIFY(service.press(button(reply,0)).text.contains("pending again"));
        QCOMPARE(queue.items().at(0).steps.at(0).status,Queue::StepStatus::Pending);
        // Switching control off kills buttons already in the chat.
        reply=service.respond("/resume");
        settings.control=false;
        QVERIFY(service.apply(settings,{},&error));
        QVERIFY(service.press(button(reply,0)).text.contains("expired"));
        QVERIFY(!queue.isRunning());
        release=true;
        QVERIFY(dispatcher.waitForIdle(5000));
    }
    // MeshFlow's own pack cleanup (no Blender): what goes, what stays, preview then delete.
    void packCleanupWithoutBlender() {
        using namespace MeshFlow::Cleanup;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/library/07_Rocks";
        const auto make=[&pack](const QString& name){writeFile(pack+'/'+name,"data");};
        const auto has=[&pack](const QString& name){return QFileInfo::exists(pack+'/'+name);};
        for(const auto* name:{"07_Rocks.blend","07_Rocks.blend1","07_Rocks_REF_01.png","07_Rocks_Generated_001.blend",
                              "07_Rocks_import_manifest.json","!SourceFiles/01_a/mesh.glb","!SourceFiles/old.blend1",
                              "01_Raw/keep.blend","!Blend/a.blend","!Blend/MeshInfo_BlendFinal.json","!Blend/Generated.001.blendAutosave1",
                              "!Renders/x.png","Textures/t.png","Bakes/b.png","batch_reports/r/summary.json","Output/pack.zip",
                              "Review/notes.txt"})make(name);
        QString error;
        // Finalize: checkpoints and backups go; reports, bakes, sources and outputs stay.
        auto scan=scanPack(pack,"TEMP",false,&error);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        auto list=preview(scan);
        QCOMPARE(list.value("files").toInt(),3);
        QCOMPARE(list.value("kept").toArray().size(),1);                     // Bakes
        QVERIFY(has("07_Rocks_Generated_001.blend"));                        // a preview deletes nothing
        cleanPack(pack,"TEMP",false,1,1,&error);
        QVERIFY(error.contains("changed since the preview"));
        error.clear();
        auto done=cleanPack(pack,"TEMP",false,scan.files(),scan.bytes(),&error);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QCOMPARE(done.value("deleted_files").toInt(),3);
        QVERIFY(!has("07_Rocks.blend1") && !has("07_Rocks_Generated_001.blend") && !has("!Blend/Generated.001.blendAutosave1"));
        for(const auto* name:{"07_Rocks.blend","!Blend/a.blend","!SourceFiles/old.blend1","01_Raw/keep.blend","Bakes/b.png",
                              "batch_reports/r/summary.json","Textures/t.png","07_Rocks_import_manifest.json"})QVERIFY2(has(name),name);
        QCOMPARE(scanPack(pack,"TEMP",true,&error).files(),1);
        // Phase 2 reset: the ! folders and Textures; Phase 1 results stay.
        make("07_Rocks_Generated_001.blend");
        scan=scanPack(pack,"PHASE2",false,&error);
        cleanPack(pack,"PHASE2",false,scan.files(),scan.bytes(),&error);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QVERIFY(!has("!Blend") && !has("!Renders") && !has("Textures"));
        QVERIFY(has("07_Rocks_Generated_001.blend") && has("batch_reports/r/summary.json") && has("!SourceFiles/01_a/mesh.glb"));
        // Start from scratch: the pack becomes restartable.
        make("!Unreal/a.fbx");
        scan=scanPack(pack,"ALL",false,&error);
        QVERIFY(preview(scan).value("restartable").toBool());
        done=cleanPack(pack,"ALL",false,scan.files(),scan.bytes(),&error);
        QVERIFY2(error.isEmpty() && done.value("errors").toArray().isEmpty(),qPrintable(error));
        QVERIFY(done.value("adopted_layout").toBool());
        for(const auto* name:{"!Unreal","Bakes","batch_reports","07_Rocks_Generated_001.blend","07_Rocks_import_manifest.json"})
            QVERIFY2(!has(name),name);
        for(const auto* name:{"07_Rocks.blend","07_Rocks_REF_01.png","!SourceFiles/01_a/mesh.glb","!SourceFiles/old.blend1",
                              "01_Raw/keep.blend","Output/pack.zip","Review/notes.txt","pack.layout.json"})QVERIFY2(has(name),name);
        QVERIFY(MeshFlow::Projects::loadProjectFile(pack).value("scene_reset_pending").toBool());
        make("!SoucreFiles/mesh.glb");
        QVERIFY(refusal(pack,"ALL").contains("!SoucreFiles"));
        QVERIFY(!refusal(temp.path(),"ALL").isEmpty());
    }
    // The Service page: backup saves and autosaves anywhere, deleted only if unchanged.
    void serviceBackupSearch() {
        using namespace MeshFlow::Cleanup;
        QTemporaryDir temp;
        const QString root=temp.path()+"/any";
        for(const auto* name:{"a.blend","a.blend1","a.BLEND12","a.blendAutosave2","deep/x/b.blendautosave","a.blend.txt",
                              "notes1","!SourceFiles/s.blend1"})writeFile(root+'/'+name,"data");
        QVERIFY(isBackupSave("a.blend1") && !isBackupSave("a.blend") && !isBackupSave("a.blendAutosave1"));
        QVERIFY(isAutosave("a.blendAutosave1") && !isAutosave("a.blend1"));
        QCOMPARE(findBackups(root,{}).size(),4);
        QCOMPARE(findBackups(root,{true,false,false}).size(),2);
        QCOMPARE(findBackups(root,{false,true,false}).size(),2);
        QCOMPARE(findBackups(root,{true,true,true}).size(),5);
        auto found=findBackups(root,{});
        Item changed=found.first();
        changed.bytes+=1;
        QVERIFY(removeBackup(changed,false).contains("Changed"));
        QVERIFY(removeBackup({root+"/a.blend","blendN",false,1,4,0},false).contains("Not a backup"));
        QVERIFY(removeBackup(found.first(),false).isEmpty());
        QCOMPARE(findBackups(root,{}).size(),3);
        QVERIFY(QFileInfo::exists(root+"/a.blend"));
        // The tools: an agent needs approval to delete.
        ToolRegistry tools;
        registerTools(tools,temp.path()+"/store");
        PathPolicy paths;
        ToolDispatcher dispatcher(tools,paths);
        dispatcher.setAgentAutoApprove(true);
        const auto result=dispatcher.invokeSync("service.scan_temp",{{"folder",root}},Caller::Test);
        QCOMPARE(result.data.value("count").toInt(),3);
        CallOptions options;
        options.grantedRoots={root};
        QVERIFY(dispatcher.invokeSync("service.delete_temp",{{"files",result.data.value("files")}},Caller::Agent,nullptr,options)
                    .error.contains("approval"));
    }

    // A whole pack: removed with a backup, out of the statistics, and restored.
    void packDeleteAndRestore() {
        using namespace MeshFlow::Cleanup;
        using namespace MeshFlow::Projects;
        QTemporaryDir temp;
        const QString library=temp.path()+"/library",pack=library+"/04_Test",other=library+"/05_Other",backups=temp.path()+"/backups";
        for(const auto& root:{pack,other}) {
            writeFile(root+"/!Blend/MeshInfo_BlendFinal.json",R"({"assets":[{"name":"a"},{"name":"b"}]})");
            writeFile(root+"/!SourceFiles/a/mesh.glb","mesh");
        }
        writeFile(library+"/notes/readme.txt","n");
        QVERIFY(packRemovalRefusal(pack,library,backups).isEmpty());
        QVERIFY(!packRemovalRefusal(library,library,backups).isEmpty());
        QVERIFY(!packRemovalRefusal(temp.path(),library,backups).isEmpty());
        QVERIFY(packRemovalRefusal(library+"/notes",library,backups).contains("does not look like"));
        QVERIFY(packRemovalRefusal(pack,library,pack+"/backups").contains("overlap"));
        QString error;
        ProjectStore store(temp.path()+"/projects.json");
        store.scan(library,&error);
        QCOMPARE(statistics(store.packs()).value("packs").toInt(),2);

        ToolRegistry tools;
        MeshFlow::Cleanup::registerTools(tools,temp.path()+"/jobs",temp.path()+"/projects.json",temp.path()+"/queue.json");
        PathPolicy paths;
        ToolDispatcher dispatcher(tools,paths);
        dispatcher.setAgentAutoApprove(true);
        const QJsonObject args{{"pack_root",pack},{"backup",true},{"backup_folder",backups}};
        CallOptions options;
        options.grantedRoots={temp.path()};
        QVERIFY(dispatcher.invokeSync("service.delete_pack",args,Caller::Agent,nullptr,options).error.contains("approval"));
        // The queue working on it keeps it.
        writeFile(temp.path()+"/queue.json",QJsonDocument(QJsonObject{{"items",QJsonArray{QJsonObject{{"pack_root",pack},
            {"steps",QJsonArray{QJsonObject{{"status","running"}}}}}}}}).toJson());
        QVERIFY(dispatcher.invokeSync("service.delete_pack",args,Caller::Test).error.contains("Task Queue"));
        QFile::remove(temp.path()+"/queue.json");
        const auto deleted=dispatcher.invokeSync("service.delete_pack",args,Caller::Test);
        QVERIFY2(deleted.ok,qPrintable(deleted.error));
        QVERIFY(!QFileInfo::exists(pack) && QFileInfo::exists(other));
        QCOMPARE(statistics(store.packs()).value("packs").toInt(),1);     // gone from the statistics
        auto list=listBackups(backups);
        QCOMPARE(list.size(),1);
        auto entry=list.first().toObject();
        QVERIFY(entry.value("restorable").toBool());
        QCOMPARE(entry.value("files").toInt(),2);
        QCOMPARE(entry.value("assets").toInt(),2);
        // Nothing is overwritten.
        writeFile(pack+"/new.txt","n");
        QVERIFY(!listBackups(backups).first().toObject().value("restorable").toBool());
        const QString id=entry.value("id").toString();
        QVERIFY(dispatcher.invokeSync("service.restore_pack",{{"id",id},{"backup_folder",backups}},Caller::Test).error.contains("already exists"));
        QDir(pack).removeRecursively();
        QVERIFY(dispatcher.invokeSync("service.restore_pack",{{"id","../library"},{"backup_folder",backups}},Caller::Test).error.contains("No such backup"));
        const auto restored=dispatcher.invokeSync("service.restore_pack",{{"id",id},{"backup_folder",backups}},Caller::Test);
        QVERIFY2(restored.ok,qPrintable(restored.error));
        QVERIFY(QFileInfo(pack+"/!SourceFiles/a/mesh.glb").isFile());
        QVERIFY(listBackups(backups).isEmpty());
        QCOMPARE(statistics(store.packs()).value("packs").toInt(),2);
        // Without a backup it is gone for good; a backup can be deleted too.
        QVERIFY(dispatcher.invokeSync("service.delete_pack",{{"pack_root",pack},{"backup",false},{"backup_folder",backups}},Caller::Test).ok);
        QVERIFY(listBackups(backups).isEmpty() && !QFileInfo::exists(pack));
        QVERIFY(dispatcher.invokeSync("service.delete_pack",{{"pack_root",other},{"backup",true},{"backup_folder",backups}},Caller::Test).ok);
        const QString second=listBackups(backups).first().toObject().value("id").toString();
        QVERIFY(removeBackupEntry(backups,second,&error));
        QVERIFY(listBackups(backups).isEmpty());
    }

    // MeshFlow's own report: an independent check of the files, and the pack status with it.
    void blenderJobReport() {
        using namespace MeshFlow::Blender;
        using namespace MeshFlow::Projects;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/04_Rocks";
        writeFile(pack+"/04_Rocks.blend","b");
        const QString first=pack+"/batch_reports/20261127_010000_aa",second=pack+"/batch_reports/20261127_020000_bb_phase2";
        const QByteArray ok=R"("total_files":2,"successful_files":2,"failed_files":0,"skipped_files":0})";
        writeFile(first+"/summary.json",R"({"phase":1,"status":"DONE",)"+ok);
        writeFile(second+"/summary.json",R"({"phase":2,"status":"COMPLETED",)"+ok);
        writeFile(pack+"/!Blend/MeshInfo_BlendFinal.json",R"({"assets":[{"name":"a"},{"name":"b"}]})");
        for(const auto* name:{"a.blend","b.blend"})writeFile(pack+"/!Blend/"+name,"b");
        for(const auto* name:{"a.fbx","b.fbx"})writeFile(pack+"/!Unreal/FBX/"+name,"f");
        JobRecord record;
        record.jobId=newJobId();
        record.sourceDir=pack;
        record.assetName="04_Rocks";
        record.blendPath=pack+"/04_Rocks.blend";
        record.state=JobState::Completed;
        record.startedAt=nowUnix()-60;
        record.finishedAt=nowUnix();
        PipelineOptions options;
        options.preset="UNREAL";
        options.exportGlb=false;
        options.exportGltf=false;
        options.render=false;
        record.lastStatus={{"phase1_report",first},{"phase2_report",second},{"options",options.toJson()}};
        auto report=buildJobReport(record);
        QVERIFY2(report.value("verdict").toString()=="verified",
                 qPrintable(QJsonDocument(report.value("problems").toArray()).toJson()));
        // A requested export that is missing is a problem, whatever Blender said.
        options.exportGlb=true;
        record.lastStatus.insert("options",options.toJson());
        report=buildJobReport(record);
        QCOMPARE(report.value("verdict").toString(),QStringLiteral("problems"));
        QVERIFY(report.value("problems").toArray().first().toString().contains("GLB export"));
        const QString path=writeJobReport(record);
        QVERIFY(path.contains("batch_reports/meshflow/"));
        QCOMPARE(writeJobReport(record),path);                  // written once
        QCOMPARE(jobReportPath(pack,record.jobId),path);
        auto phases=blenderPhases(pack);
        QVERIFY(!phases.value("finished").toBool());
        QCOMPARE(phases.value("phase2").toString(),QStringLiteral("failed"));
        QVERIFY(phases.value("sources").toObject().value("meshflow").toBool());
        // A later verified job replaces the verdict; its report also stands in alone.
        QFile::remove(path);
        writeFile(pack+"/!Unreal/GLB/a.glb","g");
        writeFile(pack+"/!Unreal/GLB/b.glb","g");
        record.jobId=newJobId();
        QVERIFY(!writeJobReport(record).isEmpty());
        QVERIFY(blenderPhases(pack).value("finished").toBool());
        QDir(first).removeRecursively();
        QDir(second).removeRecursively();
        QFile::remove(pack+"/!Blend/MeshInfo_BlendFinal.json");
        QVERIFY(blenderPhases(pack).value("finished").toBool());
        QDir(pack+"/!Blend").removeRecursively();               // outputs gone: not finished
        QVERIFY(!blenderPhases(pack).value("finished").toBool());
        record.state=JobState::Running;
        record.jobId=newJobId();
        QVERIFY(writeJobReport(record).isEmpty());
    }

    // The cover of a pack: its numbered references first, older names as a fallback.
    void packReferenceImages() {
        using namespace MeshFlow::Projects;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/07_Rocks_TEST";
        QDir().mkpath(pack);
        const auto names=[&pack]{
            QStringList list;
            for(const auto& path:referenceImages(pack))list<<QFileInfo(path).fileName();
            return list;
        };
        QVERIFY(names().isEmpty());
        writeFile(pack+"/MediaGallery/FAB/01_Thumbnail.jpg","t");
        QCOMPARE(names(),QStringList{"01_Thumbnail.jpg"});
        writeFile(pack+"/concept.png","c");
        QCOMPARE(names(),QStringList{"concept.png"});
        writeFile(pack+"/Stylized_Rock_Ref.png","r");
        QCOMPARE(names(),QStringList{"Stylized_Rock_Ref.png"});
        writeFile(pack+"/07_Rocks_TEST_REF_02.png","2");
        writeFile(pack+"/07_Rocks_TEST_REF_01.png","1");
        writeFile(pack+"/07_Rocks_TEST_REF_01.txt","x");
        QCOMPARE(names(),(QStringList{"07_Rocks_TEST_REF_01.png","07_Rocks_TEST_REF_02.png","Stylized_Rock_Ref.png"}));
        QVERIFY(referenceImages({}).isEmpty());
        // Source pictures: numbered folders before preparation, !SourceFiles after it.
        const auto sources=[&pack]{
            QStringList list;
            for(const auto& path:sourceImages(pack))list<<QDir(pack).relativeFilePath(path);
            return list;
        };
        QVERIFY(sources().isEmpty());
        writeFile(pack+"/02_Frame/b.png","b");
        writeFile(pack+"/notes/skip.png","n");
        QCOMPARE(sources(),QStringList{"02_Frame/b.png"});
        for(const auto* name:{"!SourceFiles/10/a.jpg","!SourceFiles/2/slice_10.png","!SourceFiles/2/slice_2.png",
                              "!SourceFiles/2/deep/c.webp","!SourceFiles/2/mesh.glb","!SourceFiles/top.png"})writeFile(pack+'/'+name,"x");
        QCOMPARE(sources(),(QStringList{"!SourceFiles/top.png","!SourceFiles/2/slice_2.png","!SourceFiles/2/slice_10.png",
                                        "!SourceFiles/2/deep/c.webp","!SourceFiles/10/a.jpg"}));
        QCOMPARE(sourceImages(pack,2).size(),2);
    }

    // Phase 1 / Phase 2 state of a pack, from the toolkit's manifests and reports.
    void blenderPhaseStates() {
        using namespace MeshFlow::Projects;
        QTemporaryDir temp;
        const QString pack=temp.path()+"/07_Rocks";
        QDir().mkpath(pack);
        const auto state=[&pack](const char* key){return blenderPhases(pack).value(key).toString();};
        QCOMPARE(state("phase1"),QStringLiteral("none"));
        QCOMPARE(state("phase2"),QStringLiteral("none"));
        writeFile(pack+"/batch_reports/20261127_010000_aa/summary.json",R"({"phase":1,"status":"RUNNING","timings":null})");
        QCOMPARE(state("phase1"),QStringLiteral("partial"));
        writeFile(pack+"/batch_reports/20261127_010000_aa/summary.json",R"({"phase":1,"status":"DONE","failed_files":1})");
        QCOMPARE(state("phase1"),QStringLiteral("failed"));
        writeFile(pack+"/batch_reports/20261127_020000_bb/summary.json",
                  R"({"phase":1,"status":"DONE","failed_files":0,"timings":{"phase1_seconds":300}})");
        writeFile(pack+"/!Blend/MeshInfo_BlendGenerated.json","{}");
        QCOMPARE(state("phase1"),QStringLiteral("done"));       // the newest report counts
        QCOMPARE(state("phase2"),QStringLiteral("none"));
        QVERIFY(!blenderPhases(pack).value("finished").toBool());
        QCOMPARE(inspectPack(pack).value("stages").toObject().value("blender").toObject().value("state").toString(),QStringLiteral("partial"));
        writeFile(pack+"/batch_reports/20261127_030000_cc_phase2/summary.json",
                  R"({"phase":2,"status":"COMPLETED","failed_files":0,"timings":{"phase2_seconds":200}})");
        writeFile(pack+"/!Blend/MeshInfo_BlendFinal.json","{}");
        QVERIFY(blenderPhases(pack).value("finished").toBool());
        QVERIFY(blenderPhases(pack).value("summary").toString().contains("Phase 2 finished"));
        QVERIFY(!blenderPhases(pack).value("finalized_at").toString().isEmpty());
        // A cleanup removes the reports: the manifests still say finished, the time is kept.
        const auto kept=blenderTimingArchive(pack);
        QCOMPARE(kept.value("seconds").toDouble(),500.0);
        QDir(pack+"/batch_reports").removeRecursively();
        QVERIFY(blenderPhases(pack).value("finished").toBool());
        QVERIFY(blenderTimingArchive(pack).isEmpty());
        QString error;
        QVERIFY(saveProjectFile(pack,{{"blender_archive",kept}},&error));
        const auto blender=inspectPack(pack).value("stages").toObject().value("blender").toObject();
        QCOMPARE(blender.value("state").toString(),QStringLiteral("done"));
        QCOMPARE(blender.value("seconds").toDouble(),500.0);
        // Cleanups: finalizing needs a finished pack, a reset needs the sources.
        using MeshFlow::Cleanup::refusal;
        QVERIFY(refusal(pack,"TEMP").contains("working .blend"));
        writeFile(pack+"/07_Rocks.blend","b");
        QVERIFY(refusal(pack,"TEMP").isEmpty());
        QVERIFY(refusal(pack,"ALL").contains("!SourceFiles"));
        writeFile(pack+"/!SourceFiles/a/mesh.glb","m");
        QVERIFY(refusal(pack,"ALL").isEmpty());
        // Later runs are counted beside the archived time, the same reports only once.
        writeFile(pack+"/batch_reports/20991127_010000_dd/summary.json",
                  R"({"phase":1,"status":"DONE","timings":{"phase1_seconds":40}})");
        QCOMPARE(inspectPack(pack).value("stages").toObject().value("blender").toObject().value("seconds").toDouble(),540.0);
        QVERIFY(keepBlenderTiming(pack,&error));
        QCOMPARE(loadProjectFile(pack).value("blender_archive").toObject().value("seconds").toDouble(),540.0);
        QCOMPARE(inspectPack(pack).value("stages").toObject().value("blender").toObject().value("seconds").toDouble(),540.0);
        QDir(pack+"/batch_reports").removeRecursively();
        QCOMPARE(inspectPack(pack).value("stages").toObject().value("blender").toObject().value("seconds").toDouble(),540.0);
        // A reset removes !Blend: nothing is finished any more.
        QVERIFY(refusal(pack,"TEMP").isEmpty());
        QDir(pack+"/!Blend").removeRecursively();
        QVERIFY(refusal(pack,"TEMP").contains("finished pack"));
        QVERIFY(!blenderPhases(pack).value("finished").toBool());
        QCOMPARE(state("phase1"),QStringLiteral("none"));
    }

    // Name Index from the folder, the pack's blend file and the Resize Before LODs options.
    void blenderPackHelpers() {
        using namespace MeshFlow::Blender;
        QCOMPARE(packNameIndex("D:/Packs/07_Desert_Rocks_Arc_TEST"),7);
        QCOMPARE(packNameIndex("D:/Packs/!12 - Cliffs"),12);
        QCOMPARE(packNameIndex("D:/Packs/03"),3);
        QCOMPARE(packNameIndex("D:/Packs/Desert_01"),-1);
        QCOMPARE(packNameIndex("D:/Packs/3D_Rocks"),-1);
        QCOMPARE(packNameIndex("D:/Packs/20260101_Rocks"),-1);
        QTemporaryDir temp;
        const QString pack=temp.path()+"/02_Rocks_Red";
        QDir().mkpath(pack);
        QVERIFY(packBlendFile(pack).isEmpty());
        writeFile(pack+"/02_Rock_Red.blend","b");           // older name: the only blend
        writeFile(pack+"/02_Rock_Red_Generated_001.blend","b");
        QVERIFY(packBlendFile(pack).endsWith("02_Rock_Red.blend"));
        writeFile(pack+"/other.blend","b");
        QVERIFY(packBlendFile(pack).isEmpty());             // ambiguous: none is guessed
        writeFile(pack+"/02_Rocks_Red.blend","b");
        QVERIFY(packBlendFile(pack).endsWith("02_Rocks_Red.blend"));
        PipelineOptions o;
        o.resize=false;
        QCOMPARE(o.toJson().value("resize").toBool(true),false);
        QVERIFY(!o.toJson().contains("resize_height"));
        QVERIFY(!o.stages().contains("Resize Before LODs"));
        o.resize=true;o.resizeHeight=2.5;o.resizeMode="EACH_HEIGHT";
        const auto back=PipelineOptions::fromJson(o.toJson());
        QVERIFY(back.resize);
        QCOMPARE(back.resizeHeight,2.5);
        QCOMPARE(back.resizeMode,QStringLiteral("EACH_HEIGHT"));
        QCOMPARE(back.stages().at(1),QStringLiteral("Resize Before LODs"));
        QVERIFY(back.summary().contains("2.500 m"));
        QVERIFY(back.problems().isEmpty());
        o.resizeHeight=0;
        QVERIFY(!o.problems().isEmpty());
    }
};

QTEST_GUILESS_MAIN(MeshFlowTests)
#include "MeshFlowTests.moc"
