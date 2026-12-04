#include "PipelineCatalog.h"

namespace MeshFlow::Pipeline {
const QList<ModuleInfo>& modules() {
    static const QList<ModuleInfo> values={
        {"dashboard","Dashboard","Workspace","home",ModuleStatus::Ready,
         "Overview of the MeshFlow pipeline and the state of each stage.",{},{}},
        {"projects","Project Status","Workspace","folder",ModuleStatus::Ready,
         "Every asset pack of the library: finished pipeline stages, publication state, dates and measured time.",{},"projects"},
        {"statistics","Statistics","Workspace","document",ModuleStatus::Ready,
         "Production statistics: packs, unique assets, time per stage and per asset, publication states.",{},"projects"},
        {"task_queue","Task Queue","Workspace","play",ModuleStatus::Ready,
         "Runs the production stages of several packs one after another, from Blender to the Fab draft.",{},{}},
        {"service","Service","Workspace","scan",ModuleStatus::Ready,
         "Removes temporary Blender files in any folder; deletes whole asset packs with backups and restores them.",{},"service"},
        {"asset_library","Asset Library","Workspace","archive",ModuleStatus::NotConnected,
         "Browsable library of finished meshes, textures and packages.",
         {"Index meshes, textures and archives of all projects","Previews and metadata per asset","Send assets back to the canvas of Prompt Modifier 2"},{}},
        {"prompt_modifier","Prompt Modifier","","sparkle",ModuleStatus::NotConnected,
         "Prompt Modifier 2 — concept art and reference canvas. Source of concepts for the 3D pipeline.",
         {"Receive concept image paths and prompt metadata over the local MeshFlow channel","Open the matching PM2 project from MeshFlow","Report pipeline progress back to the PM2 canvas"},{}},
        {"ai_3d_generation","AI 3D Generation","Pipeline","cube",ModuleStatus::Ready,
         "Image-to-3D in Tripo Studio through the FAB Publisher Assistant extension: the pack's preset and views, single and queued "
         "generation, models saved into their asset folders. Agents use the tripo.* tools.",
         {},"ai_3d_generation"},
        {"blender","Blender Processing","Pipeline","stack",ModuleStatus::Ready,
         "AI Retopo Toolkit in Blender: import, Quad remesh, UV, LODs, rename, export and render of a whole pack (Phase 1 + Phase 2).",
         {},"blender"},
        {"meshcheck","Mesh Check","Pipeline","scan",ModuleStatus::Ready,
         "Finds dense, crossing and folded regions of the final meshes in Blender and rebuilds them (Smart Seams, Final Mesh Retopo, "
         "unwrap, ReBake with LODs), with backups and an automatic revert. Agents use the meshcheck.* tools.",
         {},"meshcheck"},
        {"unreal","Unreal Integration","Pipeline","gamepad",ModuleStatus::Ready,
         "MESHFLOW Asset Pack Pipeline in Unreal Editor over MCP: import, LOD / Nanite, scenes, renders, the verified UE project ZIP "
         "and the UEFN Source of a pack.",
         {},"unreal"},
        {"package_builder","Package Builder","Pipeline","box",ModuleStatus::Ready,
         "Builds one ZIP per category (Blender, ZBrush, FBX, GLB, Unreal, Previews) from a finished project folder and validates every archive.",
         {},"package_builder"},
        {"media_gallery","Media Gallery","Pipeline","eye",ModuleStatus::Ready,
         "Makes the Fab media gallery. MeshFlow Motion renders it into <pack>/Output/MediaGallery/FAB (Render with Motion, motion.* tools). "
         "The Photoshop flow is the Manual tab: it copies the pack's renders into the PSD templates' folders, opens them, "
         "and copies the exported gallery into <pack>/MediaGallery/FAB.",
         {},"media_gallery"},
        {"listing_editor","Listing Editor","Pipeline","archive",ModuleStatus::Ready,
         "Prepares each pack's Fab listing before upload: facts from the pack's reports, template, editing, validation, "
         "saved versions and <pack>/Marketplace/FabListing.json. Agents use the listing.* tools.",
         {},"listing_editor"},
        {"marketplace","Marketplace Publishing","Pipeline","link",ModuleStatus::Ready,
         "Fills the Fab listing through the FAB Publisher Assistant Chrome extension: pack reports into Included formats, "
         "listing fields and validation. Nothing is submitted for review.",
         {},"marketplace"},
        {"telegram","Telegram Bot","Remote","link",ModuleStatus::Ready,
         "MeshFlow Remote inside MeshFlow: the Telegram bot's connection, access and notifications.",{},{}},
        {"bot_activity","Bot Activity","Remote","console",ModuleStatus::Ready,
         "Commands, replies and notifications of the Telegram bot.",{},{}},
        {"ai_assistant","AI Assistant","System","sparkle",ModuleStatus::NotConnected,
         "An assistant that operates MeshFlow only through the registered tools, the same ones the UI uses.",
         {"Connect an LLM provider","MCP adapter over the tool registry","Ask before any tool that writes files"},{}},
        {"connections","Connections","System","chain",ModuleStatus::NotConnected,
         "Links to the applications of the pipeline.",
         {"Prompt Modifier 2 local channel (JSON over QLocalSocket)","Blender executable and add-on","Unreal Engine editor / Remote Control"},{}},
        {"settings","Settings","System","gear",ModuleStatus::Ready,
         "MeshFlow application settings.",{},{}},
    };
    return values;
}
const ModuleInfo* find(const QString& id) {
    for(const auto& module:modules())if(module.id==id)return &module;
    return nullptr;
}
QStringList chain() {return {"prompt_modifier","ai_3d_generation","blender","meshcheck","unreal","package_builder","media_gallery","marketplace"};}
QStringList sections() {return {"Workspace","Pipeline","Remote","System"};}
QList<ModuleInfo> inSection(const QString& section) {
    QList<ModuleInfo> result;
    for(const auto& module:modules())if(module.section==section)result<<module;
    return result;
}
QString statusText(ModuleStatus status) {return status==ModuleStatus::Ready?QStringLiteral("Ready"):QStringLiteral("Not Connected");}
}
