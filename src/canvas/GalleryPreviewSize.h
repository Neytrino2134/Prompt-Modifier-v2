#pragma once
#include "NodeEntity.h"
#include <algorithm>
#include <cstdlib>
namespace Canvas::GalleryPreviewSize {
inline const char* key(bool output){return output?"preview_output_size":"preview_input_size";}
inline int get(const NodeEntity& node,bool output,int fallback) {
    return std::clamp(std::atoi(node.getProperty(key(output),std::to_string(fallback)).c_str()),48,320);
}
inline void change(NodeEntity& node,bool output,int fallback,int direction) {
    node.setProperty(key(output),std::to_string(std::clamp(get(node,output,fallback)+24*direction,48,320)));
    node.markDirty();
}
}
