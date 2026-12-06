/**
 * @file StlLoader.cpp
 * @brief VTK-free STL loading validation and LOD budget helper implementations
 */

#include "StlLoader.h"

#include <QFileInfo>

#include <algorithm>
#include <limits>

namespace StlLoadUtil {

bool validateReadableFile(const QString& filePath, QString* errorOut)
{
    const QFileInfo fileInfo(filePath);
    if (!fileInfo.exists()) {
        if (errorOut) {
            *errorOut = QStringLiteral("File not found: %1").arg(filePath);
        }
        return false;
    }

    if (!fileInfo.isReadable()) {
        if (errorOut) {
            *errorOut = QStringLiteral("File not readable: %1").arg(filePath);
        }
        return false;
    }

    return true;
}

double fileSizeMegabytes(const QString& filePath)
{
    const QFileInfo fileInfo(filePath);
    return static_cast<double>(fileInfo.size()) / (1024.0 * 1024.0);
}

bool shouldDecimateMesh(qint64 originalTriangles, const StlLoadOptions& options)
{
    return options.enableDecimation &&
           originalTriangles > static_cast<qint64>(options.decimationThreshold);
}

uint32_t computeTargetDisplayTriangles(uint64_t originalTriangles,
                                       const StlLoadOptions& options)
{
    if (shouldDecimateMesh(static_cast<qint64>(originalTriangles), options)) {
        return std::max<uint32_t>(1000U, options.targetDisplayTriangles);
    }

    return static_cast<uint32_t>(std::min<uint64_t>(
        originalTriangles,
        static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())));
}

} // namespace StlLoadUtil
