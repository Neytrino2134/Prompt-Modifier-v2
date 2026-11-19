#include "PipelineCatalog.h"

namespace MeshFlow::Pipeline {
const QList<ModuleInfo>& modules() {
    static const QList<ModuleInfo> values={
        {"dashboard","Dashboard","Workspace","home",ModuleStatus::Ready,
         "Overview of the MeshFlow pipeline and the state of each stage.",{},{}},
        {"projects","Projects","Workspace","folder",ModuleStatus::NotConnected,
         "Project list shared with Prompt Modifier 2: one record per asset set (concepts, meshes, packages).",
         {"Create and open MeshFlow projects","Receive project ID and path from Prompt Modifier 2","Track which pipeline stages a project has passed"},{}},
        {"asset_library","Asset Library","Workspace","archive",ModuleStatus::NotConnected,
         "Browsable library of finished meshes, textures and packages.",
         {"Index meshes, textures and archives of all projects","Previews and metadata per asset","Send assets back to the canvas of Prompt Modifier 2"},{}},
        {"prompt_modifier","Prompt Modifier","","sparkle",ModuleStatus::NotConnected,
         "Prompt Modifier 2 — concept art and reference canvas. Source of concepts for the 3D pipeline.",
         {"Receive concept image paths and prompt metadata over the local MeshFlow channel","Open the matching PM2 project from MeshFlow","Report pipeline progress back to the PM2 canvas"},{}},
        {"ai_3d_generation","AI 3D Generation","Pipeline","cube",ModuleStatus::NotConnected,
         "Image-to-3D generation from approved concepts.",
         {"Queue concepts for image-to-3D providers","Collect generated meshes into the project's FBX / GLB folders","Keep the source concept and settings with each result"},"generation"},
        {"blender","Blender Processing","Pipeline","stack",ModuleStatus::NotConnected,
         "Mesh clean-up in Blender: import, retopology, LODs and texture baking.",
         {"Import generated meshes into a prepared .blend","Run retopology (AI Retopo Toolkit)","Generate LOD chains","Bake textures"},"blender"},
        {"unreal","Unreal Integration","Pipeline","gamepad",ModuleStatus::NotConnected,
         "Bring finished assets into an Unreal Engine project.",
         {"Import FBX / GLB assets into the project Content","Create material instances from baked textures","Configure Nanite and collision"},"unreal"},
        {"package_builder","Package Builder","Pipeline","box",ModuleStatus::Ready,
         "Builds one ZIP per category (Blender, ZBrush, FBX, GLB, Unreal, Previews) from a finished project folder and validates every archive.",
         {},"package_builder"},
        {"marketplace","Marketplace Publishing","Pipeline","link",ModuleStatus::NotConnected,
         "Prepare listings for FAB, Gumroad and other stores.",
         {"Listing text and tags from project metadata","Store-specific preview sets","Upload checklists per marketplace (no automatic publishing)"},"marketplace"},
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
QStringList chain() {return {"prompt_modifier","ai_3d_generation","blender","unreal","package_builder","marketplace"};}
QStringList sections() {return {"Workspace","Pipeline","System"};}
QList<ModuleInfo> inSection(const QString& section) {
    QList<ModuleInfo> result;
    for(const auto& module:modules())if(module.section==section)result<<module;
    return result;
}
QString statusText(ModuleStatus status) {return status==ModuleStatus::Ready?QStringLiteral("Ready"):QStringLiteral("Not Connected");}
}
