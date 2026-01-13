/**
 * @file StlLoader.h
 * @brief Async STL file loader with large file support
 */

#pragma once

#include <QObject>
#include <QString>
#include <vtkSmartPointer.h>

class vtkPolyData;

/**
 * @class StlLoader
 * @brief Loader STL với async support và xử lý file scan lớn
 *
 * Features:
 * - Async loading với QtConcurrent
 * - Auto decimation cho file lớn (>1M triangles)
 * - Progress reporting
 * - Memory-efficient processing
 */
class StlLoader : public QObject
{
    Q_OBJECT

public:
    struct LoadOptions {
        bool enableDecimation = true;       // Auto decimate large meshes
        double targetReduction = 0.9;       // Reduce to 10% (0.9 = remove 90%)
        int decimationThreshold = 1000000;  // Decimate if > 1M triangles
        bool computeNormals = true;
        bool cleanMesh = true;
    };

    struct LoadResult {
        vtkSmartPointer<vtkPolyData> data;
        vtkSmartPointer<vtkPolyData> originalData;  // Full resolution for picking
        qint64 originalTriangles = 0;
        qint64 displayTriangles = 0;
        double fileSizeMB = 0;
        bool wasDecimated = false;
    };

    explicit StlLoader(QObject* parent = nullptr);
    ~StlLoader() override;

    void loadAsync(const QString& filePath);
    void loadAsync(const QString& filePath, const LoadOptions& options);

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
    vtkSmartPointer<vtkPolyData> decimateMesh(vtkPolyData* input, double reduction);
    vtkSmartPointer<vtkPolyData> decimateMeshFast(vtkPolyData* input, double reduction);

    bool m_isLoading;
    LoadOptions m_defaultOptions;
    LoadResult m_lastResult;
};
