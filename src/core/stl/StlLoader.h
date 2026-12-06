/**
 * @file StlLoader.h
 * @brief VTK-free STL loading options, summary metadata, and file validation helpers
 */

#pragma once

#include <QString>

#include <cstdint>

/**
 * @struct StlLoadOptions
 * @brief Configuration options for STL mesh loading and Display LOD generation
 */
struct StlLoadOptions {
    bool enableDecimation = true;             // Build spatial-grid LOD for large meshes
    double targetReduction = 0.9;             // Legacy knob retained for compatibility
    int decimationThreshold = 500000;         // Decimate if > 500k triangles
    uint32_t targetDisplayTriangles = 400000; // Target display LOD triangle budget
    bool computeNormals = true;
    bool cleanMesh = false;
};

/**
 * @struct StlLoadSummary
 * @brief VTK-free statistics and diagnostic summary for a completed STL load
 */
struct StlLoadSummary {
    qint64 originalTriangles = 0;
    qint64 displayTriangles = 0;
    double fileSizeMB = 0.0;
    double loadTimeMs = 0.0;
    double lodBuildTimeMs = 0.0;
    bool wasDecimated = false;
    QString errorMessage;
};

namespace StlLoadUtil {

/**
 * @brief Validate that an STL file exists and is readable
 */
bool validateReadableFile(const QString& filePath, QString* errorOut = nullptr);

/**
 * @brief Compute file size in megabytes (MiB)
 */
double fileSizeMegabytes(const QString& filePath);

/**
 * @brief Determine whether a mesh exceeds the decimation threshold
 */
bool shouldDecimateMesh(qint64 originalTriangles, const StlLoadOptions& options);

/**
 * @brief Compute the target display triangle budget for GridLodBuilder
 */
uint32_t computeTargetDisplayTriangles(uint64_t originalTriangles,
                                       const StlLoadOptions& options);

} // namespace StlLoadUtil
