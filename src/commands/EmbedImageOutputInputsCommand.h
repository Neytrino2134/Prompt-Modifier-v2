#pragma once
#include "ConnectionCommands.h"
#include "services/ImageOutputInputs.h"
namespace Commands {
class EmbedImageOutputInputsCommand final:public ICommand {
public:
    EmbedImageOutputInputsCommand(Canvas::CanvasScene* scene,std::shared_ptr<Canvas::NodeEntity> node,bool clear=false)
        :m_scene(scene),m_node(std::move(node)),m_clear(clear),m_text(m_node->getContentText()) {
        for(const auto* key:{"output_live_prompt","output_local_prompt","output_reference_images"})m_before[key]=m_node->getProperty(key,"");
        const auto state=Services::ImageOutputInputs::gather(*m_scene,*m_node);m_afterText=clear?"":state.text;
        QStringList paths;for(const auto& path:state.images)paths<<QString::fromStdString(path);
        m_afterImages=QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact).toStdString();
        for(const auto& c:Services::DataReaderPayload::inputs(*m_scene,m_node->getId()))
            if(c->getToPortId()=="in_prompt" || (!clear && c->getToPortId()=="in_image"))m_links.push_back(c);
    }
    void execute() override {
        for(const auto& c:m_links)m_scene->removeConnection(c->getId());
        m_node->setProperty("output_live_prompt","0");m_node->setProperty("output_local_prompt",m_afterText);m_node->setContentText(m_afterText);
        if(!m_clear)m_node->setProperty("output_reference_images",m_afterImages);
    }
    void undo() override {
        for(const auto& [key,value]:m_before)m_node->setProperty(key,value);
        m_node->setContentText(m_text);for(const auto& c:m_links)m_scene->addConnection(c);
    }
    std::string getName() const override {return m_clear?"Clear prompt":"Detach and embed inputs";}
private:
    Canvas::CanvasScene* m_scene;std::shared_ptr<Canvas::NodeEntity> m_node;bool m_clear;
    std::string m_text,m_afterText,m_afterImages;std::unordered_map<std::string,std::string> m_before;
    ChangeConnectionsCommand::Connections m_links;
};
}