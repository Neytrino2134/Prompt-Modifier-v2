#pragma once

#include <QObject>
#include <vector>
#include <memory>
#include "Document.h"

namespace QuickCanvas {

class DocumentManager : public QObject {
    Q_OBJECT

public:
    explicit DocumentManager(QObject* parent = nullptr);
    ~DocumentManager() override = default;

    int getDocumentCount() const { return static_cast<int>(m_documents.size()); }
    bool isEmpty() const { return m_documents.empty(); }

    std::shared_ptr<Document> getDocument(int index) const;
    std::shared_ptr<Document> getDocumentById(const QUuid& id) const;
    int indexOf(const QUuid& id) const;
    int indexOf(const std::shared_ptr<Document>& doc) const;

    std::shared_ptr<Document> getActiveDocument() const;
    int getActiveIndex() const { return m_activeIndex; }
    void setActiveIndex(int index);
    void setActiveDocument(const std::shared_ptr<Document>& doc);

    // Document lifecycle
    std::shared_ptr<Document> createDocument(int width, int height, const QString& title = "Новый документ");
    std::shared_ptr<Document> openImage(const QString& filePath);
    std::shared_ptr<Document> addDocumentFromImage(const QImage& image, const QString& title = "Скриншот");
    void addDocument(std::shared_ptr<Document> doc);

    bool closeDocument(int index);
    bool closeDocument(const std::shared_ptr<Document>& doc);
    void closeAll();

    const std::vector<std::shared_ptr<Document>>& getDocuments() const { return m_documents; }

signals:
    void documentAdded(int index, std::shared_ptr<Document> doc);
    void documentClosed(int index, std::shared_ptr<Document> doc);
    void activeDocumentChanged(std::shared_ptr<Document> doc);
    void documentsListChanged();

private:
    std::vector<std::shared_ptr<Document>> m_documents;
    int m_activeIndex{-1};
    int m_screenshotCounter{1};
};

} // namespace QuickCanvas
