// libs/TubeCAD.App/src/DocumentManager.cpp
#include <TubeCAD/App/DocumentManager.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/IDocument.h>

#include <QSettings>
#include <QFileInfo>

namespace TubeCAD::App {

DocumentManager::DocumentManager(QObject* parent)
    : QObject(parent)
{
    m_autoSaveTimer = new QTimer(this);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &DocumentManager::onAutoSaveTimer);

    loadRecentFiles();

    if (m_autoSaveEnabled) {
        m_autoSaveTimer->start(m_autoSaveInterval);
    }
}

DocumentManager::~DocumentManager() {
    saveRecentFiles();
}

Model::PartDocument* DocumentManager::newPart() {
    auto document = std::make_unique<Model::PartDocument>(this);
    Model::PartDocument* ptr = document.get();

    m_documents.push_back(std::move(document));
    setCurrentDocument(ptr);

    emit documentCreated(ptr);
    return ptr;
}

Model::IDocument* DocumentManager::open(const QString& path) {
    // Check if already open
    for (const auto& doc : m_documents) {
        if (doc->filePath() == path) {
            setCurrentDocument(doc.get());
            return doc.get();
        }
    }

    // Create new document based on extension
    QFileInfo fileInfo(path);
    QString ext = fileInfo.suffix().toLower();

    std::unique_ptr<Model::IDocument> document;

    if (ext == "tcpart" || ext == "json") {
        auto partDoc = std::make_unique<Model::PartDocument>(this);
        if (!partDoc->load(path)) {
            return nullptr;
        }
        document = std::move(partDoc);
    } else {
        // Unknown format
        return nullptr;
    }

    Model::IDocument* ptr = document.get();
    m_documents.push_back(std::move(document));
    setCurrentDocument(ptr);

    addRecentFile(path);
    emit documentOpened(ptr);
    return ptr;
}

bool DocumentManager::save(Model::IDocument* document) {
    if (!document) return false;

    if (document->filePath().isEmpty()) {
        // Need save as
        return false;
    }

    bool success = document->save();
    if (success) {
        addRecentFile(document->filePath());
        emit documentSaved(document);
    }
    return success;
}

bool DocumentManager::saveAs(Model::IDocument* document, const QString& path) {
    if (!document) return false;

    bool success = document->saveAs(path);
    if (success) {
        addRecentFile(path);
        emit documentSaved(document);
    }
    return success;
}

bool DocumentManager::close(Model::IDocument* document) {
    if (!document) return false;

    for (auto it = m_documents.begin(); it != m_documents.end(); ++it) {
        if (it->get() == document) {
            if (m_currentDocument == document) {
                setCurrentDocument(nullptr);
            }
            emit documentClosed(document);
            m_documents.erase(it);
            return true;
        }
    }
    return false;
}

bool DocumentManager::closeAll() {
    while (!m_documents.empty()) {
        if (!close(m_documents.back().get())) {
            return false;
        }
    }
    return true;
}

std::vector<Model::IDocument*> DocumentManager::documents() const {
    std::vector<Model::IDocument*> result;
    result.reserve(m_documents.size());
    for (const auto& doc : m_documents) {
        result.push_back(doc.get());
    }
    return result;
}

void DocumentManager::setCurrentDocument(Model::IDocument* document) {
    if (m_currentDocument != document) {
        m_currentDocument = document;
        emit currentDocumentChanged(document);
    }
}

void DocumentManager::addRecentFile(const QString& path) {
    m_recentFiles.removeAll(path);
    m_recentFiles.prepend(path);

    while (m_recentFiles.size() > m_maxRecentFiles) {
        m_recentFiles.removeLast();
    }

    saveRecentFiles();
    emit recentFilesChanged();
}

void DocumentManager::clearRecentFiles() {
    m_recentFiles.clear();
    saveRecentFiles();
    emit recentFilesChanged();
}

void DocumentManager::setAutoSaveEnabled(bool enabled) {
    m_autoSaveEnabled = enabled;
    if (enabled) {
        m_autoSaveTimer->start(m_autoSaveInterval);
    } else {
        m_autoSaveTimer->stop();
    }
}

void DocumentManager::setAutoSaveInterval(int ms) {
    m_autoSaveInterval = ms;
    if (m_autoSaveEnabled) {
        m_autoSaveTimer->start(m_autoSaveInterval);
    }
}

void DocumentManager::onAutoSaveTimer() {
    for (const auto& doc : m_documents) {
        if (doc->isModified() && !doc->filePath().isEmpty()) {
            // Create auto-save file
            QString autoSavePath = doc->filePath() + ".autosave";
            doc->saveAs(autoSavePath);
        }
    }
}

void DocumentManager::loadRecentFiles() {
    QSettings settings("TubeCAD", "TubeCAD");
    m_recentFiles = settings.value("recentFiles").toStringList();
}

void DocumentManager::saveRecentFiles() {
    QSettings settings("TubeCAD", "TubeCAD");
    settings.setValue("recentFiles", m_recentFiles);
}

} // namespace TubeCAD::App
