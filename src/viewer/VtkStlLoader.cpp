/**
 * @file VtkStlLoader.cpp
 * @brief Layer-3 VTK STL loader implementation backed by Layer-1 ImmutableRawMesh + GridLodBuilder
 */

#include "VtkStlLoader.h"

#include <TubeCAD/Scan/GridLodBuilder.h>

#include <QDebug>
#include <QElapsedTimer>
#include <QPointer>
#include <QThread>

#include <vtkCellArray.h>
#include <vtkFloatArray.h>
#include <vtkIdTypeArray.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataNormals.h>

#include <algorithm>
#include <cstring>
#include <string>

namespace {

vtkSmartPointer<vtkPolyData> buildPolyDataFromLod(const TubeCAD::Scan::DisplayLodMesh& lod)
{
    const size_t numPts = static_cast<size_t>(lod.vertexCount());
    const size_t numTris = static_cast<size_t>(lod.lodTriangleCount);
    if (numPts == 0 || numTris == 0) {
        return nullptr;
    }

    vtkNew<vtkFloatArray> coords;
    coords->SetNumberOfComponents(3);
    coords->SetNumberOfTuples(static_cast<vtkIdType>(numPts));
    std::memcpy(coords->GetPointer(0), lod.vertices.data(), lod.vertices.size() * sizeof(float));

    vtkNew<vtkPoints> points;
    points->SetData(coords);

    vtkNew<vtkIdTypeArray> offsets;
    offsets->SetNumberOfValues(static_cast<vtkIdType>(numTris + 1));
    vtkIdType* offPtr = offsets->GetPointer(0);
    for (size_t i = 0; i <= numTris; ++i) {
        offPtr[i] = static_cast<vtkIdType>(i * 3ULL);
    }

    vtkNew<vtkIdTypeArray> connectivity;
    connectivity->SetNumberOfValues(static_cast<vtkIdType>(numTris * 3ULL));
    vtkIdType* connPtr = connectivity->GetPointer(0);
    const uint32_t* srcIdx = lod.indices.data();
    for (size_t i = 0; i < numTris * 3ULL; ++i) {
        connPtr[i] = static_cast<vtkIdType>(srcIdx[i]);
    }

    vtkNew<vtkCellArray> polys;
    polys->SetData(offsets, connectivity);

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetPolys(polys);
    return polyData;
}

} // namespace

// Worker thread for non-blocking STL loading
class StlLoaderWorker : public QThread
{
public:
    StlLoaderWorker(StlLoader* loader, const QString& filePath, const StlLoader::LoadOptions& options)
        : m_loader(loader), m_filePath(filePath), m_options(options) {}

    const StlLoader::LoadResult& result() const { return m_result; }

protected:
    void run() override {
        m_result = m_loader->loadSyncEx(m_filePath, m_options);
    }

private:
    StlLoader* m_loader;
    QString m_filePath;
    StlLoader::LoadOptions m_options;
    StlLoader::LoadResult m_result;
};

StlLoader::StlLoader(QObject* parent)
    : QObject(parent)
{
}

StlLoader::~StlLoader()
{
    ++m_loadGeneration;
    m_isLoading = false;
    m_activeWorker = nullptr;
    for (auto& wPtr : m_workers) {
        if (StlLoaderWorker* w = wPtr.data()) {
            w->disconnect(this);
            w->wait();
            delete w;
        }
    }
    m_workers.clear();
}

void StlLoader::removeFinishedWorker(StlLoaderWorker* worker)
{
    m_workers.erase(
        std::remove_if(m_workers.begin(), m_workers.end(),
                       [worker](const QPointer<StlLoaderWorker>& p) {
                           return p.isNull() || p.data() == worker;
                       }),
        m_workers.end());
}

void StlLoader::loadAsync(const QString& filePath)
{
    loadAsync(filePath, m_defaultOptions);
}

void StlLoader::cancelAsync()
{
    ++m_loadGeneration;
    m_isLoading = false;
    m_activeWorker = nullptr;
}

void StlLoader::loadAsync(const QString& filePath, const LoadOptions& options)
{
    if (m_isLoading) {
        emit loadError("Already loading a file");
        return;
    }

    QString validationError;
    if (!StlLoadUtil::validateReadableFile(filePath, &validationError)) {
        emit loadError(validationError);
        return;
    }

    const uint64_t gen = ++m_loadGeneration;
    m_isLoading = true;
    emit loadStarted(filePath);

    auto* worker = new StlLoaderWorker(this, filePath, options);
    m_activeWorker = worker;
    m_workers.emplace_back(worker);

    QPointer<StlLoader> self(this);
    connect(worker, &QThread::finished, this, [self, worker, filePath, gen]() {
        if (self) {
            self->removeFinishedWorker(worker);
        }
        worker->deleteLater();
        if (!self || gen != self->m_loadGeneration) return;

        if (self->m_activeWorker == worker) {
            self->m_activeWorker = nullptr;
        }
        self->m_isLoading = false;

        self->m_lastResult = worker->result();
        if (self->m_lastResult.data && self->m_lastResult.data->GetNumberOfPoints() > 0) {
            const StlLoader::LoadResult resultCopy = self->m_lastResult;
            emit self->loadComplete(resultCopy.data.Get());
            if (!self || gen != self->m_loadGeneration) return;
            emit self->loadCompleteEx(resultCopy);
        } else {
            const QString reason = self->m_lastResult.errorMessage.isEmpty()
                ? QString("Failed to parse STL file: %1").arg(filePath)
                : self->m_lastResult.errorMessage;
            emit self->loadError(reason);
        }
    });

    worker->start();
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
    result.loadedFilePath = filePath;
    QElapsedTimer totalTimer;
    totalTimer.start();

    try {
        result.fileSizeMB = StlLoadUtil::fileSizeMegabytes(filePath);

        // Stage 1: Load immutable full-resolution raw scan via Layer-1 TubeCAD.Scan
        QElapsedTimer rawTimer;
        rawTimer.start();
        std::string loadErr;
        auto rawMesh = TubeCAD::Scan::ImmutableRawMesh::loadFromFile(
            filePath.toUtf8().toStdString(), &loadErr);
        result.loadTimeMs = static_cast<double>(rawTimer.nsecsElapsed()) * 1e-6;

        if (!rawMesh || rawMesh->empty()) {
            result.errorMessage = QString::fromStdString(loadErr);
            return result;
        }

        result.rawMesh = rawMesh;
        result.originalTriangles = static_cast<qint64>(rawMesh->triangleCount());

        // Stage 2: Build independent display LOD (spatial-grid vertex clustering when above threshold)
        const uint32_t targetMax =
            StlLoadUtil::computeTargetDisplayTriangles(rawMesh->triangleCount(), options);

        const auto lod = TubeCAD::Scan::GridLodBuilder::build(*rawMesh, targetMax);
        result.lodBuildTimeMs = lod.buildTimeMs;

        // Stage 3: Build VTK polydata directly from DisplayLodMesh in O(N)
        vtkSmartPointer<vtkPolyData> displayData = buildPolyDataFromLod(lod);
        if (!displayData) {
            result.errorMessage = QStringLiteral("Failed to construct VTK display mesh from LOD");
            return result;
        }

        // Stage 4: Fast point normals for smooth shading on display mesh
        if (options.computeNormals && lod.lodTriangleCount <= 500000ULL) {
            vtkNew<vtkPolyDataNormals> normals;
            normals->SetInputData(displayData);
            normals->ComputePointNormalsOn();
            normals->ComputeCellNormalsOff();
            normals->SplittingOff();
            normals->ConsistencyOff();
            normals->AutoOrientNormalsOff();
            normals->Update();
            displayData = normals->GetOutput();
        }

        result.data = displayData;
        result.displayTriangles = displayData->GetNumberOfPolys();
        result.wasDecimated = lod.wasDecimated;
        // Never alias decimated display LOD onto originalData (SC-G0-03)!
        result.originalData = result.wasDecimated ? nullptr : result.data;

        qDebug() << "STL Load complete (TubeCAD.Scan):"
                 << "File:" << result.fileSizeMB << "MB"
                 << "Raw:" << result.originalTriangles
                 << "LOD:" << result.displayTriangles
                 << "RawMs:" << result.loadTimeMs
                 << "LodMs:" << result.lodBuildTimeMs
                 << "TotalMs:" << totalTimer.elapsed()
                 << "Decimated:" << result.wasDecimated;

        return result;

    } catch (const std::exception& e) {
        result.errorMessage = QString::fromUtf8(e.what());
        qWarning() << "STL Load error:" << result.errorMessage;
        return result;
    }
}
