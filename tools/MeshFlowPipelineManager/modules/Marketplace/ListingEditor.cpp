#include "ListingEditor.h"
#include "FabPublisher.h"
#include "ListingPresets.h"
#include "core/ToolRegistry.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <cmath>

namespace MeshFlow::Market {
namespace {
QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
QJsonObject readJson(const QString& path) {
    if(path.isEmpty())return {};
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
// The newest Output file whose name ends with suffix.
QString outputFile(const QString& packRoot,const QString& suffix) {
    const auto files=QDir(outputFolder(packRoot)).entryInfoList({QStringLiteral("*")+suffix},QDir::Files,QDir::Time);
    return files.isEmpty()?QString():files.first().absoluteFilePath();
}
QJsonObject range(const QJsonValue& stats,double scale=1.0,int digits=0) {
    const auto s=stats.toObject();
    if(!s.contains("min"))return {};
    const auto round=[&](double v){const double f=std::pow(10.0,digits);return std::round(v*scale*f)/f;};
    return {{"min",round(s.value("min").toDouble())},{"max",round(s.value("max").toDouble())},{"average",round(s.value("average").toDouble())}};
}
QJsonObject stringProperty(const QString& description) {return {{"type","string"},{"description",description}};}
QJsonObject boolProperty(const QString& description) {return {{"type","boolean"},{"description",description}};}
}

QJsonObject listingTemplate() {
    const QString description=QStringLiteral(
        "# {Style} {Pack name} – {N} Unique Assets\n\n"
        "{One or two sentences: what the assets are and where they fit.} Every asset ships in two game-ready versions and in multiple formats, "
        "so you can drop it straight into Unreal Engine 5 or take it to Blender, ZBrush, Fortnite (UEFN) and other tools.\n\n"
        "## Pack Contents\n"
        "- {N} unique models, {static meshes} static meshes in the Unreal project\n"
        "- Mid Poly versions with Nanite enabled for high-detail environments\n"
        "- Low Poly versions with {L} LODs (LOD0–LOD{L-1}) for performance-friendly scenes\n"
        "- Auto-generated convex collision on every mesh\n"
        "- Clean UVs and vertex colors\n"
        "- {master materials} master material(s) and {instances} material instances\n"
        "- {res} × {res} PBR textures (Base Color and Normal)\n"
        "- Real-world scale: {size range}\n\n"
        "## Included Formats\n"
        "- **Unreal Engine {version} project** – ready-to-use asset package\n"
        "- **UEFN source** – with a World Partition demo map\n"
        "- **Blender** – game-ready Mid Poly and Low Poly meshes\n"
        "- **FBX**, **GLB** and **glTF** – with LODs, for any engine or DCC\n"
        "- **ZBrush** – high-resolution ZTL sculpts\n\n"
        "## Technical Details\n"
        "- Unique assets: {N}\n"
        "- Unreal static meshes: {static meshes} ({N} Mid Poly with Nanite + {N} Low Poly)\n"
        "- Mid Poly triangles: about {min}–{max} per asset\n"
        "- LODs: {L} per low-poly mesh (LOD0–LOD{L-1})\n"
        "- Texture resolution: {res} × {res}\n"
        "- Normal map: DirectX (FBX / Unreal), OpenGL (GLB / glTF)\n"
        "- Collision: auto-generated convex hulls\n\n"
        "## Perfect For\n"
        "- {use 1}\n- {use 2}\n- {use 3}\n\n"
        "{Closing sentence.}");
    return {
        {"schemaVersion","1.0"},
        {"product",QJsonObject{{"title","{Style} {Pack name} – {N} Nanite {Assets} with LODs, Collision & 2K PBR"},
                               {"description",description},{"descriptionFormat","markdown"},
                               {"category","Environments / Desert"},
                               {"tags",QJsonArray{"Desert","Rock","Stone","Stylized","Environment","Nature","Landscape","Terrain","Pbr","Nanite","Lowpoly","Gameready","Lod"}},
                               {"aiGenerated",true}}},
        {"fab",QJsonObject{{"productType","3D"},{"categoryPath",QJsonArray{"Environments","Desert"}},{"replaceTags",true},
                           {"applyPricing",true},{"applyAiDisclosure",true},{"disallowAiTraining",false},
                           {"matureContent",false},{"forumPost",false},{"promotionalContent",false}}},
        {"pricing",QJsonObject{{"license","standard"},{"personal",18.99},{"professional",36.99}}},
        {"technical",QJsonObject{{"collision",true},{"nanite",true},{"lodCount",6},{"meshCount",0},{"textureResolution",2048}}},
        {"files",QJsonObject{{"unrealProject",""},{"exchangeFormats",QJsonArray{}},{"galleryImages",QJsonArray{}},{"additionalFiles",QJsonArray{}},{"coverImage",""}}}};
}

QJsonArray listingRules() {
    return {
        QStringLiteral("Title: at most %1 characters; state the asset count and the key features (Nanite, LODs, collision, texture size).").arg(kTitleMaxLength),
        QStringLiteral("Description: Markdown with the sections Pack Contents, Included Formats, Technical Details, Perfect For."),
        QStringLiteral("Numbers in the text come from listing.facts (asset count, static meshes, triangles, LOD count, texture size, maps)."),
        QStringLiteral("LOD wording: N LODs (LOD0–LOD{N-1}); listing.facts gives N from the MeshFlow LOD preset (lod_wording) and per-LOD triangles."),
        QStringLiteral("If listing.facts reports lod_mismatch, the Unreal/UEFN exports predate the pack's LOD preset: report it instead of writing the text."),
        QStringLiteral("Collision: the pipeline generates convex hulls automatically (Fab Collision type: Auto-generated)."),
        QStringLiteral("Tags: single words only (Fab rejects multi-word tags such as \"Red Rock\"), at most %1, no duplicates.").arg(kTagsMax),
        QStringLiteral("Category: Fab's path, e.g. \"Environments / Desert\"."),
        QStringLiteral("Prices in USD; professional is not lower than personal. The user sets the final prices."),
        QStringLiteral("Files are taken from <pack>/Output when saving; do not edit files.* by hand."),
        QStringLiteral("Related products: listing.related gives the \"More from MeshFlow\" block from the product catalog; add it only with catalog links."),
    };
}

QJsonObject packFacts(const QString& packRoot) {
    const QString root=clean(packRoot);
    QJsonObject facts{{"pack",QFileInfo(root).fileName()},{"pack_root",QDir::toNativeSeparators(root)}};
    const auto ue=readJson(outputFile(root,QStringLiteral("ProjectInfoUE.json")));
    const auto uefn=readJson(outputFile(root,QStringLiteral("ProjectInfoUEFN.json")));
    QStringList missing;
    if(ue.isEmpty())missing<<QStringLiteral("ProjectInfoUE.json");
    if(uefn.isEmpty())missing<<QStringLiteral("ProjectInfoUEFN.json");
    if(!ue.isEmpty()) {
        const auto g=ue.value("geometry").toObject();
        facts.insert("assets",g.value("assets"));
        facts.insert("unreal_static_meshes",g.value("unique_meshes"));
        facts.insert("lod_count",g.value("lods"));
        if(g.value("lods").toInt()>0)facts.insert("lod_wording",QStringLiteral("%1 LODs (LOD0–LOD%2)").arg(g.value("lods").toInt()).arg(g.value("lods").toInt()-1));
        facts.insert("nanite",g.value("nanite_enabled"));
        facts.insert("collision",g.value("has_collision"));
        facts.insert("collision_type",g.value("collision_type"));
        facts.insert("total_triangles",g.value("total_triangles"));
        facts.insert("size_largest_side_m",range(g.value("bounding_box_size"),0.01,1));
        QJsonObject representations;
        const auto reps=ue.value("representations").toObject();
        for(auto it=reps.begin();it!=reps.end();++it) {
            const auto r=it.value().toObject();
            representations.insert(it.key(),QJsonObject{{"meshes",r.value("mesh_count")},{"triangles",range(r.value("triangles"))}});
        }
        facts.insert("representations",representations);
        const auto m=ue.value("materials_and_textures").toObject();
        facts.insert("materials",QJsonObject{{"master_materials",m.value("master_materials")},{"material_instances",m.value("material_instances")},
                                            {"textures",m.value("textures")},{"texture_resolution",m.value("texture_resolution").toObject().value("max")},
                                            {"vertex_colors",m.value("vertex_colors")}});
        const auto scenes=ue.value("scenes_levels_and_prefabs").toObject();
        facts.insert("unreal_maps",QJsonObject{{"count",scenes.value("levels_scenes")},{"maps",scenes.value("maps")},{"world_partition",scenes.value("world_partition_enabled")}});
        const auto compat=ue.value("compatibility_and_file_information").toObject();
        facts.insert("engine_versions",compat.value("supported_engine_versions"));
        // The plugin records the MeshFlow LOD preset per mesh (meshes[].lod_settings.preset).
        QStringList presets;
        for(const auto& mesh:ue.value("meshes").toArray()) {
            const QString preset=mesh.toObject().value("lod_settings").toObject().value("preset").toString();
            if(!preset.isEmpty() && !presets.contains(preset))presets<<preset;
        }
        if(!presets.isEmpty())facts.insert("unreal_lod_preset",presets.join(QStringLiteral(" + ")));
    }
    // The pack's LOD standard comes from the Blender exports (Smart LOD presets, MeshInfo schema 2):
    // it wins over the Unreal report, which may predate a preset change.
    // Output (what Package Builder delivered) first, then the export folders (newer than Output until a rebuild).
    QStringList candidates;
    for(const auto* format:{"FBX","GLB","GLTF"})candidates<<outputFile(root,QStringLiteral("MeshInfo_%1.json").arg(QLatin1String(format)));
    for(const auto* format:{"FBX","GLB","GLTF"})candidates<<QStringLiteral("%1/!Unreal/%2/MeshInfo_%2.json").arg(root,QLatin1String(format));
    for(const auto& path:std::as_const(candidates)) {
        const auto mesh=readJson(path);
        if(!mesh.contains("lod_count"))continue;
        const QString name=QDir::toNativeSeparators(QDir(root).relativeFilePath(path));
        if(!path.startsWith(outputFolder(root),Qt::CaseInsensitive))facts.insert("lod_note",QStringLiteral("Output has no MeshInfo with the LOD preset yet; values from %1 (rebuild Output with Package Builder).").arg(name));
        const int lods=mesh.value("lod_count").toInt();
        const int unreal=facts.value("lod_count").toInt();
        facts.insert("lod_preset",mesh.value("meshflow_lod_preset"));
        facts.insert("lod_count",lods);
        facts.insert("lod_wording",QStringLiteral("%1 LODs (LOD0–LOD%2)").arg(lods).arg(lods-1));
        const auto roles=mesh.value("fab_technical_details").toObject().value("geometry").toObject().value("statistics_by_role").toObject();
        QJsonArray budgets;
        for(int i=0;i<lods;++i)budgets.append(qRound(roles.value(QStringLiteral("LOD%1").arg(i)).toObject().value("triangles").toObject().value("average").toDouble()));
        facts.insert("lod_triangles_per_asset",budgets);
        facts.insert("lod_source",name);
        if(unreal>0 && unreal!=lods)
            facts.insert("lod_mismatch",QStringLiteral("ProjectInfoUE states %1 LODs, %2 states %3: re-export Unreal/UEFN with the pack's LOD preset, "
                                                       "then rebuild Output with Package Builder.").arg(unreal).arg(name).arg(lods));
        else if(facts.contains("unreal_lod_preset") && facts.value("unreal_lod_preset").toString()!=mesh.value("meshflow_lod_preset").toString())
            facts.insert("lod_mismatch",QStringLiteral("ProjectInfoUE uses LOD preset %1, %2 uses %3.").arg(facts.value("unreal_lod_preset").toString(),name,
                                                                                                       mesh.value("meshflow_lod_preset").toString()));
        break;
    }
    if(!uefn.isEmpty()) {
        const auto scenes=uefn.value("scenes_levels_and_prefabs").toObject();
        facts.insert("uefn_maps",QJsonObject{{"count",scenes.value("levels_scenes")},{"world_partition",scenes.value("world_partition_enabled")}});
    }
    QJsonObject formats;
    for(const auto& slot:formatSlots()) {
        const auto archives=formatArchives(root,slot.fabName);
        if(!archives.isEmpty())formats.insert(slot.fabName,QFileInfo(archives.first()).fileName());
    }
    facts.insert("formats",formats);
    const auto media=mediaPlan(root);
    facts.insert("media",QJsonObject{{"thumbnails",media.value("thumbnails").toArray().size()},{"gallery",media.value("gallery").toArray().size()},
                                     {"source",media.value("source")},{"folder",media.value("folder")}});
    if(!missing.isEmpty())facts.insert("missing_reports",QJsonArray::fromStringList(missing));
    return facts;
}

QJsonObject normalizedListing(QJsonObject manifest) {
    if(!manifest.contains("schemaVersion"))manifest.insert("schemaVersion","1.0");
    auto product=manifest.value("product").toObject();
    if(!product.contains("descriptionFormat"))product.insert("descriptionFormat","markdown");
    QStringList tags;
    for(const auto& t:product.value("tags").toArray()) {
        const QString tag=t.toString().trimmed();
        if(!tag.isEmpty() && !tags.contains(tag,Qt::CaseInsensitive))tags<<tag;
    }
    product.insert("tags",QJsonArray::fromStringList(tags));
    manifest.insert("product",product);
    auto fab=manifest.value("fab").toObject();
    if(!fab.contains("productType"))fab.insert("productType","3D");
    QStringList path;
    for(const auto& part:product.value("category").toString().split('/',Qt::SkipEmptyParts))path<<part.trimmed();
    if(!path.isEmpty())fab.insert("categoryPath",QJsonArray::fromStringList(path));
    for(const auto* key:{"applyPricing","applyAiDisclosure"})if(!fab.contains(QLatin1String(key)))fab.insert(QLatin1String(key),true);
    for(const auto* key:{"disallowAiTraining","matureContent","forumPost","promotionalContent"})if(!fab.contains(QLatin1String(key)))fab.insert(QLatin1String(key),false);
    if(!fab.contains("replaceTags"))fab.insert("replaceTags",true);
    manifest.insert("fab",fab);
    auto pricing=manifest.value("pricing").toObject();
    if(!pricing.contains("license"))pricing.insert("license","standard");
    manifest.insert("pricing",pricing);
    return manifest;
}

QStringList validateListing(const QJsonObject& manifest,QStringList* warnings) {
    QStringList errors,notes;
    const auto product=manifest.value("product").toObject();
    const QString title=product.value("title").toString().trimmed();
    if(title.isEmpty())errors<<QStringLiteral("Title is empty.");
    else if(title.size()>kTitleMaxLength)errors<<QStringLiteral("Title has %1 characters; Fab allows %2.").arg(title.size()).arg(kTitleMaxLength);
    static const QRegularExpression placeholder(QStringLiteral("\\{[A-Za-z][^{}]{0,40}\\}"));
    const QString description=product.value("description").toString();
    if(description.trimmed().isEmpty())errors<<QStringLiteral("Description is empty.");
    for(const auto& text:{title,description})
        if(const auto m=placeholder.match(text);m.hasMatch())errors<<QStringLiteral("Template placeholder left: %1").arg(m.captured(0));
    if(product.value("category").toString().trimmed().isEmpty())errors<<QStringLiteral("Category is empty.");
    const auto tags=product.value("tags").toArray();
    if(tags.isEmpty())errors<<QStringLiteral("No tags.");
    if(tags.size()>kTagsMax)errors<<QStringLiteral("%1 tags; at most %2.").arg(tags.size()).arg(kTagsMax);
    QStringList seen;
    for(const auto& t:tags) {
        const QString tag=t.toString().trimmed();
        if(tag.contains(QRegularExpression(QStringLiteral("\\s"))))errors<<QStringLiteral("Tag \"%1\" has more than one word; Fab rejects it.").arg(tag);
        if(seen.contains(tag,Qt::CaseInsensitive))notes<<QStringLiteral("Duplicate tag \"%1\".").arg(tag);
        seen<<tag;
    }
    const auto pricing=manifest.value("pricing").toObject();
    const double personal=pricing.value("personal").toDouble(),professional=pricing.value("professional").toDouble();
    if(personal<=0 || professional<=0)notes<<QStringLiteral("Prices are not set (personal %1, professional %2).").arg(personal).arg(professional);
    else if(professional<personal)errors<<QStringLiteral("Professional price is lower than the personal price.");
    if(!product.contains("aiGenerated"))notes<<QStringLiteral("AI disclosure is not set.");
    if(manifest.value("files").toObject().value("unrealProject").toString().isEmpty())notes<<QStringLiteral("No Unreal project archive in files (Output has none yet?).");
    if(warnings)*warnings=notes;
    return errors;
}

QJsonObject withPackFiles(QJsonObject manifest,const QString& packRoot) {
    auto files=manifest.value("files").toObject();
    const auto ue=formatArchives(packRoot,QStringLiteral("Unreal Engine"));
    files.insert("unrealProject",ue.isEmpty()?QString():QDir::toNativeSeparators(ue.first()));
    QStringList exchange;
    for(const auto& f:QDir(outputFolder(packRoot)).entryInfoList({"*.zip"},QDir::Files,QDir::Name)) {
        const QString path=QDir::toNativeSeparators(f.absoluteFilePath());
        if(!ue.isEmpty() && f.absoluteFilePath()==QFileInfo(ue.first()).absoluteFilePath())continue;
        exchange<<path;
    }
    files.insert("exchangeFormats",QJsonArray::fromStringList(exchange));
    for(const auto* key:{"galleryImages","additionalFiles"})if(!files.contains(QLatin1String(key)))files.insert(QLatin1String(key),QJsonArray{});
    if(!files.contains("coverImage"))files.insert("coverImage","");
    manifest.insert("files",files);
    return manifest;
}

QJsonArray listPresets() {
    QJsonArray rows;
    for(const auto& f:QDir(presetsRoot()).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)) {
        const auto meta=readJson(f.absoluteFilePath()+QStringLiteral("/meta.json"));
        const QString latest=f.absoluteFilePath()+QStringLiteral("/latest.json");
        const auto manifest=readJson(latest);
        if(manifest.isEmpty() && meta.isEmpty())continue;
        const QString root=meta.value("pack_root").toString();
        rows.append(QJsonObject{{"pack",f.fileName()},{"pack_root",root},
                                {"title",manifest.value("product").toObject().value("title").toString()},
                                {"saved_at",QFileInfo(latest).lastModified().toString(Qt::ISODate)},
                                {"listing_id",meta.value("listing_id").toString()},
                                {"versions",int(QDir(f.absoluteFilePath()+QStringLiteral("/history")).entryList({"*.json"},QDir::Files).size())}});
    }
    return rows;
}

namespace {
QString packArg(const QJsonObject& args,QString* error) {
    const QString root=clean(args.value("pack_root").toString());
    if(root.isEmpty() || !QFileInfo(root).isDir()) {*error=QStringLiteral("Pack folder not found: %1").arg(args.value("pack_root").toString());return {};}
    return root;
}
QJsonObject validation(const QJsonObject& manifest) {
    QStringList warnings;
    const auto errors=validateListing(manifest,&warnings);
    return {{"ok",errors.isEmpty()},{"errors",QJsonArray::fromStringList(errors)},{"warnings",QJsonArray::fromStringList(warnings)}};
}

ToolResult listTool(const QJsonObject&,ToolContext&) {return ToolResult::success({{"presets_root",QDir::toNativeSeparators(presetsRoot())},{"presets",listPresets()}});}

ToolResult getTool(const QJsonObject& args,ToolContext&) {
    QString error;
    const QString root=packArg(args,&error);
    if(root.isEmpty())return ToolResult::failure(error);
    QString source;QDateTime at;
    QJsonObject manifest;
    if(args.contains("version_file")) {
        const QString file=clean(args.value("version_file").toString());
        if(!file.startsWith(presetFolder(root)+QLatin1Char('/'),Qt::CaseInsensitive))return ToolResult::failure(QStringLiteral("version_file is not a version of this pack."));
        manifest=loadPresetFile(file);source=QStringLiteral("version");
    } else manifest=loadLatestPreset(root,&source,&at);
    QJsonArray history;
    for(const auto& v:presetHistory(root))history.append(QJsonObject{{"file",QDir::toNativeSeparators(v.file)},{"at",v.at.toString(Qt::ISODate)},{"kind",v.kind}});
    QJsonObject data{{"pack_root",QDir::toNativeSeparators(root)},{"preset_folder",QDir::toNativeSeparators(presetFolder(root))},
                     {"pack_copy",QDir::toNativeSeparators(listingDataPath(root))},{"exists",!manifest.isEmpty()},
                     {"source",source},{"history",history}};
    if(!manifest.isEmpty()) {data.insert("manifest",manifest);data.insert("validation",validation(manifest));}
    if(at.isValid())data.insert("saved_at",at.toString(Qt::ISODate));
    return ToolResult::success(data);
}

ToolResult factsTool(const QJsonObject& args,ToolContext&) {
    QString error;
    const QString root=packArg(args,&error);
    return root.isEmpty()?ToolResult::failure(error):ToolResult::success(packFacts(root));
}

ToolResult templateTool(const QJsonObject& args,ToolContext&) {
    QJsonObject data{{"template",listingTemplate()},{"rules",listingRules()}};
    if(args.contains("pack_root")) {
        QString error;
        const QString root=packArg(args,&error);
        if(root.isEmpty())return ToolResult::failure(error);
        data.insert("facts",packFacts(root));
    }
    return ToolResult::success(data);
}

ToolResult validateTool(const QJsonObject& args,ToolContext&) {
    const auto manifest=normalizedListing(args.value("manifest").toObject());
    return ToolResult::success(validation(manifest));
}

ToolResult saveTool(const QJsonObject& args,ToolContext& context) {
    QString error;
    const QString root=packArg(args,&error);
    if(root.isEmpty())return ToolResult::failure(error);
    QJsonObject manifest=args.value("manifest").toObject();
    if(manifest.isEmpty())return ToolResult::failure(QStringLiteral("manifest is required."));
    manifest=withPackFiles(normalizedListing(manifest),root);
    const auto check=validation(manifest);
    if(!check.value("ok").toBool())
        return ToolResult::failure(QStringLiteral("Listing not saved: %1").arg([&]{QStringList e;for(const auto& v:check.value("errors").toArray())e<<v.toString();return e.join(' ');}()),check);
    const QString kind=args.value("kind").toString(QStringLiteral("saved"));
    if(!QRegularExpression(QStringLiteral("^[a-z]{3,16}$")).match(kind).hasMatch())return ToolResult::failure(QStringLiteral("kind must be a short lowercase word."));
    if(!savePreset(root,manifest,kind,&error))return ToolResult::failure(error);
    context.info(QStringLiteral("Listing of %1 saved (%2): %3").arg(QFileInfo(root).fileName(),kind,manifest.value("product").toObject().value("title").toString()));
    return ToolResult::success({{"pack_root",QDir::toNativeSeparators(root)},{"pack_copy",QDir::toNativeSeparators(listingDataPath(root))},
                                {"preset_folder",QDir::toNativeSeparators(presetFolder(root))},{"validation",check},{"manifest",manifest}});
}

ToolResult createTool(const QJsonObject& args,ToolContext& context) {
    QString error;
    const QString root=packArg(args,&error);
    if(root.isEmpty())return ToolResult::failure(error);
    if(!loadLatestPreset(root).isEmpty() && !args.value("force").toBool())
        return ToolResult::failure(QStringLiteral("%1 already has a listing preset; read it with listing.get or pass force.").arg(QFileInfo(root).fileName()));
    QJsonObject manifest;
    QString basis=QStringLiteral("template");
    if(args.contains("from_pack")) {
        const QString source=clean(args.value("from_pack").toString());
        manifest=loadLatestPreset(source);
        if(manifest.isEmpty())return ToolResult::failure(QStringLiteral("No listing preset for %1.").arg(QDir::toNativeSeparators(source)));
        basis=QFileInfo(source).fileName();
    } else manifest=listingTemplate();
    manifest=withPackFiles(normalizedListing(manifest),root);
    // A draft may still hold placeholders: it is saved as the editable starting point.
    if(!savePreset(root,manifest,QStringLiteral("draft"),&error))return ToolResult::failure(error);
    context.info(QStringLiteral("Draft listing for %1 created from %2; rewrite title, description and tags with listing.facts, then listing.save.").arg(QFileInfo(root).fileName(),basis));
    return ToolResult::success({{"pack_root",QDir::toNativeSeparators(root)},{"basis",basis},{"manifest",manifest},
                                {"validation",validation(manifest)},{"facts",packFacts(root)}});
}
}

void registerListingTools(ToolRegistry& registry) {
    const QJsonObject pack{{"pack_root",stringProperty("The asset pack folder, e.g. D:/Art/03_Small_Rocks")}};
    const auto add=[&](const QString& id,const QString& title,const QString& description,QJsonObject properties,QJsonArray required,
                       const QStringList& paths,bool writes,ToolHandler handler) {
        ToolDescriptor d;
        d.id=id;d.module=QStringLiteral("listing_editor");d.title=title;d.description=description;
        d.inputSchema={{"type","object"},{"properties",properties}};
        if(!required.isEmpty())d.inputSchema.insert("required",required);
        d.pathArguments=paths;d.writesFiles=writes;d.requiresConfirmation=writes;
        registry.registerTool(d,std::move(handler));
    };
    add("listing.list","List Listing Presets","Every pack with a Fab listing preset: pack, folder, title, last save, listing id, saved versions. Read-only.",
        {},{},{},false,listTool);
    auto getProps=pack;
    getProps.insert("version_file",stringProperty("Optional history version of this pack (from history[].file)"));
    add("listing.get","Read Listing","The pack's listing preset (manifest), where it came from, its saved versions and the validation result. Read-only.",
        getProps,{"pack_root"},{"pack_root"},false,getTool);   // version_file is checked against the pack's preset folder
    add("listing.facts","Pack Facts for the Listing","Numbers the listing text must state, from the pack's Output reports: assets, static meshes, LOD count and wording, "
        "triangles per representation, size range, materials, texture size, maps, formats and media. Read-only.",pack,{"pack_root"},{"pack_root"},false,factsTool);
    add("listing.template","Listing Template and Rules","The listing manifest template with {placeholders}, the house description structure and the Fab rules; "
        "with pack_root also the pack's facts. Read-only.",pack,{},{"pack_root"},false,templateTool);
    add("listing.validate","Validate Listing","Checks a manifest against the Fab rules (title length, single-word tags, placeholders, prices). Read-only.",
        {{"manifest",QJsonObject{{"type","object"},{"description","Listing manifest (product, fab, pricing, ...)"}}}},{"manifest"},{},false,validateTool);
    auto saveProps=pack;
    saveProps.insert("manifest",QJsonObject{{"type","object"},{"description","Complete listing manifest; files.* are taken from <pack>/Output"}});
    saveProps.insert("kind",stringProperty("Version label, e.g. saved, agent, review (default saved)"));
    add("listing.save","Save Listing","Validates the manifest, adds the Output archives as files, saves it as the pack's preset version and as "
        "<pack>/Marketplace/FabListing.json (what market.fill_info fills on Fab). Refused while validation reports errors.",
        saveProps,{"pack_root","manifest"},{"pack_root"},true,saveTool);
    auto createProps=pack;
    createProps.insert("from_pack",stringProperty("Optional pack folder whose preset is copied (otherwise the template)"));
    createProps.insert("force",boolProperty("Replace an existing preset of this pack"));
    add("listing.create","Create Listing Draft","Starts a pack's listing preset from the template or from another pack's preset, with the Output files, "
        "and returns it with the pack's facts. Saved as a draft version; rewrite it and save with listing.save.",
        createProps,{"pack_root"},{"pack_root","from_pack"},true,createTool);
}
}
