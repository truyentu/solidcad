/**
 * @file VtkStlLoader.h
 * @brief Layer-3 VTK async STL loader preserving ImmutableRawMesh alongside fast Display LOD
 */

#pragma once

#include "core/stl/StlLoader.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>

#include <QObject>
#include <QPointer>
#include <QString>
#include <vtkSmartPointer.h>

#include <cstdint>
#include <memory>
#include <vector>

class vtkPolyData;
class StlLoaderWorker;

/**
 * @class StlLoader
 * @brief Async/sync STL loader backed by Layer-1 TubeCAD.Scan (ImmutableRawMesh + GridLodBuilder)
 *
 * Strictly isolates full-resolution raw scan data (`rawMesh`) from decimated
 * VTK display polydata (`data`) so measurement/fitting never operates on LOD.
 */
class StlLoader : public QObject
{
    Q_OBJECT

public:
    using LoadOptions = StlLoadOptions;

    struct LoadResult {
        vtkSmartPointer<vtkPolyData> data;
        vtkSmartPointer<vtkPolyData> originalData; // Non-null only when not decimated (never aliases LOD)
        std::shared_ptr<const TubeCAD::Scan::ImmutableRawMesh> rawMesh;
        qint64 originalTriangles = 0;
        qint64 displayTriangles = 0;
        double fileSizeMB = 0.0;
        double loadTimeMs = 0.0;
        double lodBuildTimeMs = 0.0;
        bool wasDecimated = false;
        QString loadedFilePath;
        QString errorMessage;
    };

    explicit StlLoader(QObject* parent = nullptr);
    ~StlLoader() override;

    void loadAsync(const QString& filePath);
    void loadAsync(const QString& filePath, const LoadOptions& options);
    void cancelAsync();

    vtkSmartPointer<vtkPolyData> loadSync(const QString& filePath);
    LoadResult loadSyncEx(const QString& filePath, const LoadOptions& options);

    bool isLoading() const { return m_isLoading; }

    void setDefaultOptions(const LoadOptions& options) { m_defaultOptions = options; }
    LoadOptions defaultOptions() const { return m_defaultOptions; }

    const LoadResult& lastResult() const { return m_lastResult; }

signals:
    void loadStarted(const QString& filePath);
    void loadProgress(int percent, const QString& stage);
    void loadComplete(vtkPolyData* data);
    void loadCompleteEx(const LoadResult& result);
    void loadError(const QString& error);

private:
    LoadResult doLoad(const QString& filePath, const LoadOptions& options);
    void removeFinishedWorker(StlLoaderWorker* worker);

    bool m_isLoading = false;
    uint64_t m_loadGeneration = 0;
    StlLoaderWorker* m_activeWorker = nullptr;
    std::vector<QPointer<StlLoaderWorker>> m_workers;
    LoadOptions m_defaultOptions;
    LoadResult m_lastResult;
};
