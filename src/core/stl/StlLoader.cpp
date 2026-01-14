/**
 * @file StlLoader.cpp
 * @brief Async STL file loader with large file support
 */

#include "StlLoader.h"

#include <QtConcurrent>
#include <QFutureWatcher>
#include <QFileInfo>
#include <QElapsedTimer>

#include <vtkSTLReader.h>
#include <vtkPolyData.h>
#include <vtkPolyDataNormals.h>
#include <vtkCleanPolyData.h>
#include <vtkTriangleFilter.h>
#include <vtkQuadricDecimation.h>
#include <vtkDecimatePro.h>

StlLoader::StlLoader(QObject* parent)
    : QObject(parent)
    , m_isLoading(false)
{
}

StlLoader::~StlLoader() = default;

void StlLoader::loadAsync(const QString& filePath)
{
    loadAsync(filePath, m_defaultOptions);
}

void StlLoader::loadAsync(const QString& filePath, const LoadOptions& options)
{
    if (m_isLoading) {
        emit loadError("Already loading a file");
        return;
    }

    QFileInfo fileInfo(filePath);
    if (!fileInfo.exists()) {
        emit loadError(QString("File not found: %1").arg(filePath));
        return;
    }

    if (!fileInfo.isReadable()) {
        emit loadError(QString("File not readable: %1").arg(filePath));
        return;
    }

    m_isLoading = true;
    emit loadStarted(filePath);

    // Run on background thread
    QFuture<LoadResult> future =
        QtConcurrent::run([this, filePath, options]() {
            return doLoad(filePath, options);
        });

    // Watch for completion
    auto* watcher = new QFutureWatcher<LoadResult>(this);

    connect(watcher, &QFutureWatcher<LoadResult>::finished,
            this, [this, watcher, filePath]() {
                m_isLoading = false;

                m_lastResult = watcher->future().result();
                if (m_lastResult.data && m_lastResult.data->GetNumberOfPoints() > 0) {
                    emit loadComplete(m_lastResult.data.Get());
                    emit loadCompleteEx(m_lastResult);
                } else {
                    emit loadError(QString("Failed to parse STL file: %1").arg(filePath));
                }

                watcher->deleteLater();
            });

    watcher->setFuture(future);
}

vtkSmartPointer<vtkPolyData> StlLoader::loadSync(const QString& filePath)
{
    LoadResult result = loadSyncEx(filePath, m_defaultOptions);
    return result.data;
}

StlLoader::LoadResult StlLoader::loadSyncEx(const QString& filePath, const LoadOptions& options)
{
    return doLoad(filePath, options);
}

StlLoader::LoadResult StlLoader::doLoad(const QString& filePath, const LoadOptions& options)
{
    LoadResult result;
    QElapsedTimer timer;
    timer.start();

    try {
        QFileInfo fileInfo(filePath);
        result.fileSizeMB = fileInfo.size() / (1024.0 * 1024.0);

        // Stage 1: Read STL file (0-30%)
        auto reader = vtkSmartPointer<vtkSTLReader>::New();
        reader->SetFileName(filePath.toStdString().c_str());
        reader->SetMerging(true);
        reader->Update();

        vtkPolyData* rawData = reader->GetOutput();
        if (!rawData || rawData->GetNumberOfPoints() == 0) {
            return result;
        }

        result.originalTriangles = rawData->GetNumberOfPolys();

        // Determine processing strategy based on mesh size
        const bool isVeryLarge = result.originalTriangles > 5000000;  // > 5M
        const bool isLarge = result.originalTriangles > 1000000;      // > 1M

        // Stage 2: Triangle filter - only if needed (30-40%)
        vtkSmartPointer<vtkPolyData> processedData;

        // Skip triangle filter for large meshes - STL is already triangulated
        if (rawData->GetNumberOfStrips() > 0 || rawData->GetNumberOfLines() > 0) {
            auto triangleFilter = vtkSmartPointer<vtkTriangleFilter>::New();
            triangleFilter->SetInputData(rawData);
            triangleFilter->Update();
            processedData = triangleFilter->GetOutput();
        } else {
            // STL is already triangulated, use directly
            processedData = rawData;
        }

        // Stage 3: Clean mesh - skip for large files (40-50%)
        if (options.cleanMesh && !isLarge) {
            auto cleaner = vtkSmartPointer<vtkCleanPolyData>::New();
            cleaner->SetInputData(processedData);
            cleaner->SetTolerance(0.0);
            cleaner->ConvertLinesToPointsOn();
            cleaner->ConvertPolysToLinesOn();
            cleaner->ConvertStripsToPolysOn();
            cleaner->Update();
            processedData = cleaner->GetOutput();
        }

        // Stage 4: Decimation for large meshes (50-80%)
        if (options.enableDecimation && result.originalTriangles > options.decimationThreshold) {
            // Use faster algorithm for very large meshes
            if (isVeryLarge) {
                processedData = decimateMeshFast(processedData, options.targetReduction);
            } else {
                processedData = decimateMesh(processedData, options.targetReduction);
            }
            result.wasDecimated = true;
        }

        // Stage 5: Compute normals - skip for very large, do in viewer (80-100%)
        if (options.computeNormals && !isVeryLarge) {
            auto normals = vtkSmartPointer<vtkPolyDataNormals>::New();
            normals->SetInputData(processedData);
            normals->ComputePointNormalsOn();
            normals->ComputeCellNormalsOff();  // Skip cell normals for speed
            normals->SplittingOff();
            normals->ConsistencyOff();         // Skip consistency check for speed
            normals->AutoOrientNormalsOff();   // Skip auto-orient for speed
            normals->Update();
            processedData = normals->GetOutput();
        }

        // Final result - avoid DeepCopy for large meshes
        result.data = processedData;
        result.displayTriangles = result.data->GetNumberOfPolys();
        result.originalData = result.data;

        qint64 elapsed = timer.elapsed();
        qDebug() << "STL Load complete:"
                 << "File:" << result.fileSizeMB << "MB"
                 << "Original:" << result.originalTriangles
                 << "Display:" << result.displayTriangles
                 << "Time:" << elapsed << "ms"
                 << "Decimated:" << result.wasDecimated;

        return result;

    } catch (const std::exception& e) {
        qWarning() << "STL Load error:" << e.what();
        return result;
    }
}

vtkSmartPointer<vtkPolyData> StlLoader::decimateMesh(vtkPolyData* input, double reduction)
{
    if (!input) return nullptr;

    qint64 inputPolys = input->GetNumberOfPolys();

    // QuadricDecimation: Better quality, slower
    auto decimator = vtkSmartPointer<vtkQuadricDecimation>::New();
    decimator->SetInputData(input);
    decimator->SetTargetReduction(reduction);
    decimator->VolumePreservationOn();
    decimator->Update();

    vtkSmartPointer<vtkPolyData> result = decimator->GetOutput();

    qint64 outputPolys = result->GetNumberOfPolys();
    double actualReduction = 1.0 - (double)outputPolys / (double)inputPolys;

    qDebug() << "QuadricDecimation:" << inputPolys << "->" << outputPolys
             << "(" << QString::number(actualReduction * 100, 'f', 1) << "% reduced)";

    return result;
}

vtkSmartPointer<vtkPolyData> StlLoader::decimateMeshFast(vtkPolyData* input, double reduction)
{
    if (!input) return nullptr;

    qint64 inputPolys = input->GetNumberOfPolys();

    // DecimatePro: Faster for very large meshes
    auto decimator = vtkSmartPointer<vtkDecimatePro>::New();
    decimator->SetInputData(input);
    decimator->SetTargetReduction(reduction);
    decimator->PreserveTopologyOn();
    decimator->SplittingOff();
    decimator->BoundaryVertexDeletionOff();
    decimator->Update();

    vtkSmartPointer<vtkPolyData> result = decimator->GetOutput();

    qint64 outputPolys = result->GetNumberOfPolys();
    double actualReduction = 1.0 - (double)outputPolys / (double)inputPolys;

    qDebug() << "DecimatePro (fast):" << inputPolys << "->" << outputPolys
             << "(" << QString::number(actualReduction * 100, 'f', 1) << "% reduced)";

    return result;
}
