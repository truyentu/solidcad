// libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/FlatPlateDxfExporter.h
#pragma once

#include <QByteArray>
#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

class PartDocument;

/**
 * @brief Summary and diagnostics for 1:1 flat plate ASCII DXF R12 export (Spec 10 §3.3).
 */
struct FlatPlateMetrics {
    bool isFlatPlate = false;
    QString errorCode;
    QString errorMessage;
    double thicknessMm = 0.0;
    double blankWidthMm = 0.0;   // smaller side of minimum-area enclosing 2D rectangle
    double blankLengthMm = 0.0;  // larger side of minimum-area enclosing 2D rectangle
    double faceAreaMm2 = 0.0;
    int holeLoopCount = 0;
    int outerEntityCount = 0;
};

struct FlatPlateDxfReport {
    bool success = false;
    QString errorCode;
    QString errorMessage;
    double thicknessMm = 0.0;
    int outerEntityCount = 0;
    int holeLoopCount = 0;
    int totalEntityCount = 0;
    QByteArray dxfBytes;
};

/**
 * @brief Layer-2 headless 1:1 laser-cut DXF R12 exporter for uniform-thickness flat plates.
 *
 * Detects the largest parallel opposite-normal planar face pair, verifies all side walls
 * are perpendicular to the plate normal (rejecting curved/stepped solids with
 * ERR_NOT_A_FLAT_PLATE), projects outer + inner hole wires into a 2D millimeter frame,
 * deduplicates coincident entities, and writes ASCII DXF R12 (AC1009) atomically or in-memory.
 */
class FlatPlateDxfExporter {
public:
    static bool analyzeFlatPlateShape(const TopoDS_Shape& shape,
                                      FlatPlateMetrics& outMetrics);

    static FlatPlateDxfReport exportShapeToDxf(const TopoDS_Shape& shape,
                                               const QString& filePath);

    static FlatPlateDxfReport exportPartToDxf(const PartDocument& doc,
                                              const QString& filePath,
                                              int featureIdFilter = -1);

    static FlatPlateDxfReport exportShapeToDxfBytes(const TopoDS_Shape& shape,
                                                    QByteArray* outDxfBytes = nullptr);

    static FlatPlateDxfReport exportPartToDxfBytes(const PartDocument& doc,
                                                   int featureIdFilter = -1,
                                                   QByteArray* outDxfBytes = nullptr);
};

} // namespace TubeCAD::Model
