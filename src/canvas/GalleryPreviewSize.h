#pragma once
#include "NodeEntity.h"
#include <algorithm>
#include <cstdlib>
namespace Canvas::GalleryPreviewSize {
inline const char* key(bool output){return output?"preview_output_size":"preview_input_size";}
inline const char* historyKey(){return "preview_history_size";}
inline int getKey(const NodeEntity& node,const char* name,int fallback) {
    return std::clamp(std::atoi(node.getProperty(name,std::to_string(fallback)).c_str()),48,320);
}
inline void changeKey(NodeEntity& node,const char* name,int fallback,int direction) {
    node.setProperty(name,std::to_string(std::clamp(getKey(node,name,fallback)+24*direction,48,320)));
    node.markDirty();
}
inline int get(const NodeEntity& node,bool output,int fallback){return getKey(node,key(output),fallback);}
inline void change(NodeEntity& node,bool output,int fallback,int direction){changeKey(node,key(output),fallback,direction);}
}
