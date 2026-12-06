#include "TubeExportPathGuard.h"

#include <QFileInfo>

namespace TubeCAD::App {

bool isSafeExportTarget(const QString& inputPath, const QString& outputPath)
{
    if (outputPath.trimmed().isEmpty()) return false;
    return QFileInfo(inputPath).absoluteFilePath() != QFileInfo(outputPath).absoluteFilePath();
}

} // namespace TubeCAD::App
