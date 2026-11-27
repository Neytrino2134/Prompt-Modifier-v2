#include "PackagePresets.h"
#include "PackageTypes.h"

namespace MeshFlow::Package {
QStringList defaultExclusions() {
    return {".git/",".vscode/","__pycache__/","Saved/","Intermediate/","DerivedDataCache/","*.blend1","*.tmp"};
}
const QList<Preset>& presets() {
    static const QList<Preset> values={
        {"meshflow_standard","MeshFlow Standard","Every category as its own archive, normal compression, folder structure kept.",
         categoryKeys(),"{project_name}_{format}.zip",6,defaultExclusions(),true,false},
        {"fab","FAB Marketplace","Engine-ready formats for FAB: FBX, GLB, Unreal project and previews; maximum compression.",
         {"FBX","GLB","GLTF","Unreal","UE_Project","UEFN_Source","Previews"},"{project_name}_{format}.zip",9,
         defaultExclusions()+QStringList{".DS_Store","Thumbs.db"},true,false},
        {"gumroad","Gumroad","Source files for direct sale: Blender, ZBrush, FBX, GLB and previews.",
         {"Blender","Blend_Lowpoly","Blend_Highpoly","Blend_Resculpt","ZBrush","FBX","GLB","GLTF","UE_Project","UEFN_Source","Previews"},"{project_name}-{format}.zip",9,
         defaultExclusions()+QStringList{".DS_Store","Thumbs.db"},true,false},
        {"custom","Custom","Your own selection and settings.",{},{},6,{},true,true},
    };
    return values;
}
const Preset* preset(const QString& id) {
    for(const auto& p:presets())if(p.id==id)return &p;
    return nullptr;
}
}
