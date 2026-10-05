#pragma once
#include "ICommand.h"
#include "canvas/NodeEntity.h"
#include "core/batch/BatchPrepareNodeState.h"
namespace Commands {
class BatchPrepareSettingsCommand final:public ICommand {
    std::shared_ptr<Canvas::NodeEntity> m_node;
    Core::Batch::BatchPrepareNodeState m_before,m_after;
    void apply(Core::Batch::BatchPrepareNodeState state){
        const auto current=Core::Batch::BatchPrepareNodeState::fromNode(*m_node);
        if(current.isBatchRunning)return; // Undo never changes a running network request.
        for(auto& p:state.packs)for(const auto& live:current.packs)if(p.id==live.id && (!live.taskId.isEmpty() || live.status=="success")){
            p.taskId=live.taskId;p.status=live.status;p.progress=live.progress;p.modelUrl=live.modelUrl;p.renderedImageUrl=live.renderedImageUrl;p.error=live.error;
        }
        if(state.activePackId==current.activePackId && (state.activeViews.toJson()!=current.activeViews.toJson() || state.mutedViews.toJson()!=current.mutedViews.toJson())){
            for(auto& p:state.packs)if(p.id==state.activePackId){p.views=state.activeViews;p.mutedViews=state.mutedViews;p.taskId.clear();p.status="queued";p.progress=0;p.modelUrl.clear();p.renderedImageUrl.clear();p.error.clear();}
        }
        state.isBatchRunning=false;state.saveToNode(*m_node);m_node->markDirty();
    }
public:
    BatchPrepareSettingsCommand(std::shared_ptr<Canvas::NodeEntity> node,Core::Batch::BatchPrepareNodeState after):m_node(std::move(node)),m_before(Core::Batch::BatchPrepareNodeState::fromNode(*m_node)),m_after(std::move(after)){}
    void execute() override {apply(m_after);}void undo() override {apply(m_before);}
    std::string getName() const override {return "Edit batch preparation";}
};
}
