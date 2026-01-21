// libs/TubeCAD.App/include/TubeCAD/App/DocumentManager.h
#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <memory>
#include <vector>

namespace TubeCAD::Model {
class IDocument;
class PartDocument;
}

namespace TubeCAD::App {

/**
 * @brief Manages document lifecycle
 */
class DocumentManager : public QObject {
    Q_OBJECT

public:
    explicit DocumentManager(QObject* parent = nullptr);
    ~DocumentManager() override;

    // === Document Operations ===
    Model::PartDocument* newPart();
    Model::IDocument* open(const QString& path);
    bool save(Model::IDocument* document);
    bool saveAs(Model::IDocument* document, const QString& path);
    bool close(Model::IDocument* document);
    bool closeAll();

    // === Document Access ===
    std::vector<Model::IDocument*> documents() const;
    Model::IDocument* currentDocument() const { return m_currentDocument; }
    void setCurrentDocument(Model::IDocument* document);

    // === Recent Files ===
    QStringList recentFiles() const { return m_recentFiles; }
    void addRecentFile(const QString& path);
    void clearRecentFiles();
    void setMaxRecentFiles(int count) { m_maxRecentFiles = count; }

    // === Auto-Save ===
    void setAutoSaveEnabled(bool enabled);
    bool isAutoSaveEnabled() const { return m_autoSaveEnabled; }
    void setAutoSaveInterval(int ms);

signals:
    void documentCreated(Model::IDocument* document);
    void documentOpened(Model::IDocument* document);
    void documentSaved(Model::IDocument* document);
    void documentClosed(Model::IDocument* document);
    void currentDocumentChanged(Model::IDocument* document);
    void recentFilesChanged();

private slots:
    void onAutoSaveTimer();

private:
    void loadRecentFiles();
    void saveRecentFiles();

    std::vector<std::unique_ptr<Model::IDocument>> m_documents;
    Model::IDocument* m_currentDocument = nullptr;

    QStringList m_recentFiles;
    int m_maxRecentFiles = 10;

    bool m_autoSaveEnabled = true;
    int m_autoSaveInterval = 60000;  // 1 minute
    QTimer* m_autoSaveTimer;
};

} // namespace TubeCAD::App
