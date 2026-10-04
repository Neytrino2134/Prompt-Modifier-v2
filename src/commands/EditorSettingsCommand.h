#pragma once
#include "ICommand.h"
#include "../canvas/NodeEntity.h"
#include <map>

namespace Commands {
// Configuration only: undo must never roll back network jobs or generated results.
struct EditorSettingsState {
    std::string title,prompt,model,ratio,resolution,pathA,pathB;
    std::vector<std::string> inputsA,inputsB;
    bool batch{false},autoSave{false};
    std::map<std::string,std::string> properties;
    bool operator==(const EditorSettingsState&) const = default;
    static EditorSettingsState capture(const Canvas::NodeEntity& n) {
        EditorSettingsState s;s.title=n.getTitle();s.prompt=n.getContentText();s.model=n.getModel();s.ratio=n.getAspectRatio();s.resolution=n.getResolution();
        s.pathA=n.getImagePathA();s.pathB=n.getImagePathB();s.inputsA=n.getEditorInputImages();s.inputsB=n.getEditorInputImagesB();s.batch=n.isBatchApiMode();s.autoSave=n.isAutoDownload();
        const std::map<std::string,std::string> defaults={{"is_sequence_mode","0"},{"seq_combination_mode","0"},{"seq_prompt_mode","0"},{"seq_editing_prompts","0"},{"seq_frame_count","12"},{"editor_range_start","1"},{"editor_range_end","12"},{"editor_frame_prompts","{}"},{"enable_aspect_ratio","0"},{"enable_outpainting","0"},{"outpaint","false"},{"auto_crop_169","0"},{"outpainting_prompt","{main_prompt}. Fill white areas to expand the original scene."},{"editor_mask_path",""},{"editor_mask_source",""},{"editor_mask_frame","0"},{"editor_create_zip","0"}};
        for(const auto& [key,value]:defaults)s.properties[key]=n.getProperty(key,value);
        for(int i=0;i<64;++i)for(const auto* prefix:{"editor_in_chk_","editor_out_chk_"})s.properties[std::string(prefix)+std::to_string(i)]=n.getProperty(std::string(prefix)+std::to_string(i),"1");
        return s;
    }
    void apply(Canvas::NodeEntity& n) const {
        n.setTitle(title);n.setContentText(prompt);n.setModel(model);n.setAspectRatio(ratio);n.setResolution(resolution);n.setImagePathA(pathA);n.setImagePathB(pathB);
        n.setEditorInputImages(inputsA);n.setEditorInputImagesB(inputsB);n.setBatchApiMode(batch);n.setAutoDownload(autoSave);
        for(const auto& [key,value]:properties)n.setProperty(key,value);
    }
};
class EditorSettingsCommand final:public ICommand {
public:
    EditorSettingsCommand(std::shared_ptr<Canvas::NodeEntity> node,EditorSettingsState after):m_node(std::move(node)),m_before(EditorSettingsState::capture(*m_node)),m_after(std::move(after)) {}
    void execute() override {m_after.apply(*m_node);}
    void undo() override {m_before.apply(*m_node);}
    std::string getName() const override {return "Edit image editor settings";}
private:
    std::shared_ptr<Canvas::NodeEntity> m_node;
    EditorSettingsState m_before,m_after;
};
}
