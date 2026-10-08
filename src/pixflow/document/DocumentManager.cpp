#include "DocumentManager.h"
#include <QFileInfo>
#include <algorithm>

namespace QuickCanvas {

DocumentManager::DocumentManager(QObject* parent) : QObject(parent) {}

std::shared_ptr<Document> DocumentManager::getDocument(int index) const {
    if (index >= 0 && index < static_cast<int>(m_documents.size())) {
        return m_documents[index];
    }
    return nullptr;
}

std::shared_ptr<Document> DocumentManager::getDocumentById(const QUuid& id) const {
    for (const auto& doc : m_documents) {
        if (doc->getId() == id) return doc;
    }
    return nullptr;
}

int DocumentManager::indexOf(const QUuid& id) const {
    for (size_t i = 0; i < m_documents.size(); ++i) {
        if (m_documents[i]->getId() == id) return static_cast<int>(i);
    }
    return -1;
}

int DocumentManager::indexOf(const std::shared_ptr<Document>& doc) const {
    if (!doc) return -1;
    return indexOf(doc->getId());
}

std::shared_ptr<Document> DocumentManager::getActiveDocument() const {
    return getDocument(m_activeIndex);
}

void DocumentManager::setActiveIndex(int index) {
    if (index < 0 || index >= static_cast<int>(m_documents.size())) {
        if (m_documents.empty()) {
            m_activeIndex = -1;
            emit activeDocumentChanged(nullptr);
        }
        return;
    }
    if (m_activeIndex != index) {
        m_activeIndex = index;
        emit activeDocumentChanged(m_documents[m_activeIndex]);
    }
}

void DocumentManager::setActiveDocument(const std::shared_ptr<Document>& doc) {
    int idx = indexOf(doc);
    if (idx >= 0) {
        setActiveIndex(idx);
    }
}

std::shared_ptr<Document> DocumentManager::createDocument(int width, int height, const QString& title) {
    auto doc = Document::createEmpty(width, height, title);
    if (doc) doc->setModified(true);
    addDocument(doc);
    return doc;
}

std::shared_ptr<Document> DocumentManager::openImage(const QString& filePath) {
    QImage img(filePath);
    if (img.isNull()) return nullptr;

    QFileInfo fi(filePath);
    auto doc = Document::fromImage(img, fi.fileName());
    doc->setFilePath(filePath);
    if (doc) doc->setModified(true);
    addDocument(doc);
    return doc;
}

std::shared_ptr<Document> DocumentManager::addDocumentFromImage(const QImage& image, const QString& title) {
    QString actualTitle = title;
    if (actualTitle == "Скриншот") {
        actualTitle = QString("Скриншот %1").arg(m_screenshotCounter++);
    }

    auto doc = Document::fromImage(image, actualTitle);
    if (doc) doc->setModified(true);
    addDocument(doc);
    return doc;
}

void DocumentManager::addDocument(std::shared_ptr<Document> doc) {
    if (!doc) return;
    int insertIdx = static_cast<int>(m_documents.size());
    m_documents.push_back(doc);
    m_activeIndex = insertIdx;

    emit documentAdded(insertIdx, doc);
    emit activeDocumentChanged(doc);
    emit documentsListChanged();
}

bool DocumentManager::closeDocument(int index) {
    if (index < 0 || index >= static_cast<int>(m_documents.size())) {
        return false;
    }

    auto doc = m_documents[index];
    m_documents.erase(m_documents.begin() + index);

    if (m_documents.empty()) {
        m_activeIndex = -1;
    } else if (m_activeIndex >= static_cast<int>(m_documents.size())) {
        m_activeIndex = static_cast<int>(m_documents.size()) - 1;
    }

    emit documentClosed(index, doc);
    emit activeDocumentChanged(getActiveDocument());
    emit documentsListChanged();
    return true;
}

bool DocumentManager::closeDocument(const std::shared_ptr<Document>& doc) {
    int idx = indexOf(doc);
    if (idx >= 0) {
        return closeDocument(idx);
    }
    return false;
}

void DocumentManager::closeAll() {
    while (!m_documents.empty()) {
        closeDocument(0);
    }
}

} // namespace QuickCanvas
