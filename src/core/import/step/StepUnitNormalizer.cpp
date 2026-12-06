#include "StepUnitNormalizer.h"

#include <IFSelect_ReturnStatus.hxx>
#include <STEPControl_Reader.hxx>

#include <QFileInfo>

namespace TubeCAD::Import {
namespace {

QString normalizedUnitName(const QString& rawUnit) {
    const QString unit = rawUnit.trimmed().toUpper();
    if (unit.contains(QStringLiteral("INCH")) || unit == QStringLiteral("IN")) {
        return QStringLiteral("INCH");
    }
    if (unit.contains(QStringLiteral("MILLI")) || unit == QStringLiteral("MM")) {
        return QStringLiteral("MM");
    }
    if (unit.contains(QStringLiteral("CENTI")) || unit == QStringLiteral("CM")) {
        return QStringLiteral("CM");
    }
    if (unit.contains(QStringLiteral("METRE")) || unit.contains(QStringLiteral("METER")) ||
        unit == QStringLiteral("M")) {
        return QStringLiteral("M");
    }
    return QStringLiteral("UNKNOWN");
}

} // namespace

StepLoadResult StepUnitNormalizer::load(const QString& path) const {
    StepLoadResult result;
    result.detectedUnit = QStringLiteral("UNKNOWN");

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        result.errorMessage = QStringLiteral("STEP file does not exist: %1").arg(path);
        return result;
    }

    STEPControl_Reader reader;
    if (reader.ReadFile(QFile::encodeName(path).constData()) != IFSelect_RetDone) {
        result.errorMessage = QStringLiteral("Failed to read STEP file: %1").arg(path);
        return result;
    }

    TColStd_SequenceOfAsciiString lengthUnits;
    TColStd_SequenceOfAsciiString angleUnits;
    TColStd_SequenceOfAsciiString solidAngleUnits;
    reader.FileUnits(lengthUnits, angleUnits, solidAngleUnits);
    if (lengthUnits.Length() > 0) {
        result.detectedUnit = normalizedUnitName(
            QString::fromLatin1(lengthUnits.Value(1).ToCString()));
    }

    // OCCT transfers STEP geometry in the configured system unit. Setting the
    // reader target explicitly avoids relying on a process-wide default.
    reader.SetSystemLengthUnit(1.0);

    if (reader.TransferRoots() <= 0) {
        result.errorMessage = QStringLiteral("STEP file produced no transferable roots: %1")
                                  .arg(path);
        return result;
    }

    result.shape = reader.OneShape();
    if (result.shape.IsNull()) {
        result.errorMessage = QStringLiteral("STEP file produced no shape: %1").arg(path);
        return result;
    }

    if (result.detectedUnit == QStringLiteral("UNKNOWN")) {
        result.warnings << QStringLiteral(
            "STEP length unit could not be identified; geometry was transferred using the OCCT system unit.");
    }

    result.success = true;
    return result;
}

} // namespace TubeCAD::Import
