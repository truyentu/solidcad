// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/CutListGenerator.h
// Layer-2 pure headless Weldment Cut-List, Flat Plate BOM & YBC CSV generator (ZERO VTK/QtWidgets/QtGui).
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::TubeCore {

struct TubeCutListRow {
    int itemNo = 0;
    int qty = 0;
    TubeMemberKind kind = TubeMemberKind::CutWeldMember;
    QString typeLabel;        // "Bent Tube" or "Cut-Weld"
    QString profileLabel;     // e.g. "CHS Ø48.3×3.0" or "SHS 40×40×3.0"
    QString memberNames;      // comma-separated member names
    std::vector<int> memberIds;
    double cutOrDevLengthMm = 0.0;
    int bendCount = 0;
    double clrMm = 0.0;       // 0 for CutWeld (DEC-SC-004)
    QString notchSummary;     // "Notched" or "Plain"
    double unitMassKg = 0.0;
    double totalMassKg = 0.0;
};

struct PlateCutListRow {
    int itemNo = 0;
    int qty = 0;
    QString name;             // representative body name
    QString bodyNames;        // comma-separated body names
    std::vector<int> bodyIds;
    double thicknessMm = 0.0;
    double blankWidthMm = 0.0;
    double blankLengthMm = 0.0;
    int holeCount = 0;
    double faceAreaMm2 = 0.0;
    double unitMassKg = 0.0;
    double totalMassKg = 0.0;
    TopoDS_Shape representativeShape;
};

struct NonFlatSolidRow {
    int bodyId = -1;
    QString name;
    double volumeMm3 = 0.0;
    double massKg = 0.0;
    QString nonFlatReason;
};

struct CutListReport {
    double densityGCm3 = 7.85;
    std::vector<TubeCutListRow> tubeRows;
    std::vector<PlateCutListRow> plateRows;
    std::vector<NonFlatSolidRow> nonFlatRows;
    int totalTubeCount = 0;
    double totalTubeLengthMm = 0.0;
    double totalTubeMassKg = 0.0;
    int totalPlateCount = 0;
    double totalPlateMassKg = 0.0;
    double totalOtherSolidMassKg = 0.0;
    double grandTotalMassKg = 0.0;
};

class CutListGenerator {
public:
    static CutListReport generate(
        const Model::PartDocument* doc,
        const TubeFrameAssembly* assembly,
        double densityGCm3 = 7.85);

    static QString formatTubeProfileLabel(const TubeFrameMember& member);

    static QString formatCutListCsv(const CutListReport& report);

    // Strict DEC-SC-004 invariant: exports BentTube members ONLY (0 CutWeld rows).
    static QString formatYbcTablesCsv(const TubeFrameAssembly& assembly);
};

} // namespace TubeCAD::TubeCore
