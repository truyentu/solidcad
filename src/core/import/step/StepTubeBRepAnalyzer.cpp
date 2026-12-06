#include "StepTubeBRepAnalyzer.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <BRepTools.hxx>
#include <Geom2d_Curve.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>

#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Import {
namespace {

constexpr double kTwoPi = 6.28318530717958647692;
constexpr double kUvTolerance = 1.0e-6;
constexpr double kRadiusGroupToleranceMm = 0.05;

struct CylinderRadiusGroup {
    double radiusMm = 0.0;
    double score = 0.0;
    double vMin = std::numeric_limits<double>::max();
    double vMax = -std::numeric_limits<double>::max();
    std::vector<int> faceIndices;
};

QString surfaceTypeName(GeomAbs_SurfaceType type) {
    switch (type) {
        case GeomAbs_Plane: return QStringLiteral("plane");
        case GeomAbs_Cylinder: return QStringLiteral("cylinder");
        case GeomAbs_Cone: return QStringLiteral("cone");
        case GeomAbs_Sphere: return QStringLiteral("sphere");
        case GeomAbs_Torus: return QStringLiteral("torus");
        case GeomAbs_BezierSurface: return QStringLiteral("bezier");
        case GeomAbs_BSplineSurface: return QStringLiteral("bspline");
        case GeomAbs_SurfaceOfRevolution: return QStringLiteral("surfaceOfRevolution");
        case GeomAbs_SurfaceOfExtrusion: return QStringLiteral("surfaceOfExtrusion");
        case GeomAbs_OffsetSurface: return QStringLiteral("offset");
        case GeomAbs_OtherSurface: return QStringLiteral("other");
    }
    return QStringLiteral("other");
}

QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

QJsonArray candidateListToJson(const std::vector<StepTubeFaceCandidate>& candidates) {
    QJsonArray array;
    for (const StepTubeFaceCandidate& candidate : candidates) {
        array.append(candidate.toJson());
    }
    return array;
}

QJsonArray trimLoopListToJson(const std::vector<StepTrimLoopPath>& loops) {
    QJsonArray array;
    for (const StepTrimLoopPath& loop : loops) {
        array.append(loop.toJson());
    }
    return array;
}

std::vector<gp_Pnt2d> sampleWirePcurve(const TopoDS_Wire& wire,
                                       const TopoDS_Face& face,
                                       int samplesPerEdge,
                                       QStringList& warnings) {
    std::vector<gp_Pnt2d> points;
    for (TopExp_Explorer edgeEx(wire, TopAbs_EDGE); edgeEx.More(); edgeEx.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(edgeEx.Current());
        Standard_Real first = 0.0;
        Standard_Real last = 0.0;
        Handle(Geom2d_Curve) curve = BRep_Tool::CurveOnSurface(edge, face, first, last);
        if (curve.IsNull()) {
            warnings << QStringLiteral("Edge is missing pcurve on cylindrical face.");
            continue;
        }
        const int count = std::max(2, samplesPerEdge);
        for (int i = 0; i < count; ++i) {
            if (!points.empty() && i == 0) {
                continue;
            }
            const double t = first + (last - first) * static_cast<double>(i) / static_cast<double>(count - 1);
            points.push_back(curve->Value(t));
        }
    }
    if (points.size() >= 2 && points.front().Distance(points.back()) > kUvTolerance) {
        points.push_back(points.front());
    }
    return points;
}

bool sameUvPoint(const gp_Pnt2d& a, const gp_Pnt2d& b) {
    return a.Distance(b) <= kUvTolerance;
}

bool isOuterDomainWire(const std::vector<gp_Pnt2d>& uv,
                       double uMin,
                       double uMax,
                       double vMin,
                       double vMax) {
    if (uv.size() < 4) {
        return false;
    }
    int boundaryHits = 0;
    for (const gp_Pnt2d& p : uv) {
        if (std::abs(p.X() - uMin) <= 1.0e-5 ||
            std::abs(p.X() - uMax) <= 1.0e-5 ||
            std::abs(p.Y() - vMin) <= 1.0e-5 ||
            std::abs(p.Y() - vMax) <= 1.0e-5) {
            ++boundaryHits;
        }
    }
    return boundaryHits >= 4;
}

StepTrimLoopPath makeTrimLoopPath(const QString& id,
                                  int faceIndex,
                                  int wireIndex,
                                  const std::vector<gp_Pnt2d>& uv,
                                  double radiusMm,
                                  double developedLengthMm,
                                  double vOffsetMm) {
    StepTrimLoopPath path;
    path.id = id;
    path.sourceFaceIndex = faceIndex;
    path.sourceWireIndex = wireIndex;
    path.closed = uv.size() >= 4 && sameUvPoint(uv.front(), uv.back());
    for (const gp_Pnt2d& point : uv) {
        TubeCAD::Export::MaterialPoint material;
        material.thetaRad = point.X();
        material.sMm = std::clamp(point.Y() - vOffsetMm, 0.0, developedLengthMm);
        material.radiusMm = radiusMm;
        path.materialPoints.push_back(material);
    }
    return path;
}

void addCylinderGroup(std::vector<CylinderRadiusGroup>& groups,
                      const StepTubeFaceCandidate& candidate) {
    const double uSpan = std::max(0.0, candidate.uMax - candidate.uMin);
    const double vSpan = std::max(0.0, candidate.vMax - candidate.vMin);
    if (candidate.radiusMm <= 0.0 || uSpan <= 0.0 || vSpan <= 0.0) {
        return;
    }

    const double score = candidate.radiusMm * uSpan * vSpan;
    for (CylinderRadiusGroup& group : groups) {
        if (std::abs(group.radiusMm - candidate.radiusMm) <= kRadiusGroupToleranceMm) {
            const double previousScore = group.score;
            group.score += score;
            group.radiusMm = previousScore > 0.0
                ? ((group.radiusMm * previousScore) + (candidate.radiusMm * score)) / group.score
                : candidate.radiusMm;
            group.vMin = std::min(group.vMin, candidate.vMin);
            group.vMax = std::max(group.vMax, candidate.vMax);
            group.faceIndices.push_back(candidate.faceIndex);
            return;
        }
    }

    CylinderRadiusGroup group;
    group.radiusMm = candidate.radiusMm;
    group.score = score;
    group.vMin = candidate.vMin;
    group.vMax = candidate.vMax;
    group.faceIndices.push_back(candidate.faceIndex);
    groups.push_back(group);
}

bool containsFaceIndex(const std::vector<int>& indices, int faceIndex) {
    return std::find(indices.begin(), indices.end(), faceIndex) != indices.end();
}

} // namespace

QJsonObject StepTubeFaceCandidate::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("faceIndex"), faceIndex);
    object.insert(QStringLiteral("surfaceType"), surfaceType);
    object.insert(QStringLiteral("radiusMm"), radiusMm);
    object.insert(QStringLiteral("uMin"), uMin);
    object.insert(QStringLiteral("uMax"), uMax);
    object.insert(QStringLiteral("vMin"), vMin);
    object.insert(QStringLiteral("vMax"), vMax);
    object.insert(QStringLiteral("wireCount"), wireCount);
    object.insert(QStringLiteral("innerWireCount"), innerWireCount);
    object.insert(QStringLiteral("selectedOd"), selectedOd);
    object.insert(QStringLiteral("rejectionReason"), rejectionReason);
    return object;
}

QJsonObject StepTrimLoopPath::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("sourceFaceIndex"), sourceFaceIndex);
    object.insert(QStringLiteral("sourceWireIndex"), sourceWireIndex);
    object.insert(QStringLiteral("closed"), closed);
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));

    QJsonArray points;
    for (const TubeCAD::Export::MaterialPoint& point : materialPoints) {
        QJsonObject item;
        item.insert(QStringLiteral("sMm"), point.sMm);
        item.insert(QStringLiteral("thetaRad"), point.thetaRad);
        item.insert(QStringLiteral("radiusMm"), point.radiusMm);
        points.append(item);
    }
    object.insert(QStringLiteral("materialPoints"), points);
    return object;
}

QJsonObject StepTubeAnalysisReport::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("success"), success);
    object.insert(QStringLiteral("errorMessage"), errorMessage);
    object.insert(QStringLiteral("outerRadiusMm"), outerRadiusMm);
    object.insert(QStringLiteral("developedLengthMm"), developedLengthMm);
    object.insert(QStringLiteral("odFaceCount"), odFaceCount);
    object.insert(QStringLiteral("trimLoopCount"), trimLoopCount);
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    object.insert(QStringLiteral("faceCandidates"), candidateListToJson(faceCandidates));
    object.insert(QStringLiteral("trimLoops"), trimLoopListToJson(trimLoops));
    return object;
}

StepTubeAnalysisReport StepTubeBRepAnalyzer::analyze(const TopoDS_Shape& shape) const {
    StepTubeAnalysisReport report;
    if (shape.IsNull()) {
        report.errorMessage = QStringLiteral("Imported shape is null.");
        return report;
    }

    int faceIndex = 0;
    std::vector<CylinderRadiusGroup> cylinderGroups;

    for (TopExp_Explorer faceEx(shape, TopAbs_FACE); faceEx.More(); faceEx.Next(), ++faceIndex) {
        const TopoDS_Face face = TopoDS::Face(faceEx.Current());
        BRepAdaptor_Surface surface(face);

        StepTubeFaceCandidate candidate;
        candidate.faceIndex = faceIndex;
        candidate.surfaceType = surfaceTypeName(surface.GetType());
        BRepTools::UVBounds(face, candidate.uMin, candidate.uMax, candidate.vMin, candidate.vMax);
        candidate.wireCount = 0;
        for (TopExp_Explorer wireEx(face, TopAbs_WIRE); wireEx.More(); wireEx.Next()) {
            ++candidate.wireCount;
        }
        candidate.innerWireCount = std::max(0, candidate.wireCount - 1);

        if (surface.GetType() == GeomAbs_Cylinder) {
            candidate.radiusMm = surface.Cylinder().Radius();
            addCylinderGroup(cylinderGroups, candidate);
        } else {
            candidate.rejectionReason = QStringLiteral("nonCylindrical");
        }

        report.faceCandidates.push_back(candidate);
    }

    if (cylinderGroups.empty()) {
        report.errorMessage = QStringLiteral("No analytic cylindrical OD face found in STEP shape.");
        report.warnings << QStringLiteral("No cylinder face selected as OD candidate.");
        return report;
    }

    const CylinderRadiusGroup* selectedGroup = &cylinderGroups.front();
    for (const CylinderRadiusGroup& group : cylinderGroups) {
        if (group.score > selectedGroup->score) {
            selectedGroup = &group;
        }
    }

    report.outerRadiusMm = selectedGroup->radiusMm;
    report.developedLengthMm = std::abs(selectedGroup->vMax - selectedGroup->vMin);
    if (report.developedLengthMm <= 0.0) {
        report.errorMessage = QStringLiteral("Selected cylinder face has invalid developed length.");
        return report;
    }

    for (StepTubeFaceCandidate& candidate : report.faceCandidates) {
        candidate.selectedOd = containsFaceIndex(selectedGroup->faceIndices, candidate.faceIndex);
    }

    report.odFaceCount = static_cast<int>(selectedGroup->faceIndices.size());

    faceIndex = 0;
    for (TopExp_Explorer faceEx(shape, TopAbs_FACE); faceEx.More(); faceEx.Next(), ++faceIndex) {
        if (!containsFaceIndex(selectedGroup->faceIndices, faceIndex)) {
            continue;
        }
        const TopoDS_Face selectedFace = TopoDS::Face(faceEx.Current());
        double faceUMin = 0.0;
        double faceUMax = 0.0;
        double faceVMin = 0.0;
        double faceVMax = 0.0;
        BRepTools::UVBounds(selectedFace, faceUMin, faceUMax, faceVMin, faceVMax);

        const TopoDS_Wire outerWire = BRepTools::OuterWire(selectedFace);
        int wireIndex = 0;
        for (TopExp_Explorer wireEx(selectedFace, TopAbs_WIRE); wireEx.More(); wireEx.Next(), ++wireIndex) {
            const TopoDS_Wire wire = TopoDS::Wire(wireEx.Current());
            if (!outerWire.IsNull() && wire.IsSame(outerWire)) {
                continue;
            }
            QStringList wireWarnings;
            const std::vector<gp_Pnt2d> uv = sampleWirePcurve(wire, selectedFace, 16, wireWarnings);
            if (uv.size() < 4) {
                continue;
            }
            if (isOuterDomainWire(uv, faceUMin, faceUMax, faceVMin, faceVMax)) {
                continue;
            }
            StepTrimLoopPath trim = makeTrimLoopPath(
                QStringLiteral("step_face_%1_wire_%2").arg(faceIndex).arg(wireIndex),
                faceIndex,
                wireIndex,
                uv,
                report.outerRadiusMm,
                report.developedLengthMm,
                selectedGroup->vMin);
            trim.warnings = wireWarnings;
            report.trimLoops.push_back(trim);
        }
    }

    report.trimLoopCount = static_cast<int>(report.trimLoops.size());
    report.success = true;
    return report;
}

} // namespace TubeCAD::Import
