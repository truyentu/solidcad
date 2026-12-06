// libs/TubeCAD.Model/src/Persistence/FlatPlateDxfExporter.cpp
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include "FlatPlateDxfBounds.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Circ.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <QByteArray>
#include <QFileInfo>
#include <QSaveFile>
#include <QString>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;
constexpr double kDedupTolMm = 1e-4;
constexpr double kChordSagTolMm = 0.02;

struct Pt2 { double x = 0.0; double y = 0.0; };
double dist2(const Pt2& a, const Pt2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

double normDeg(double deg)
{
    double r = std::fmod(deg, 360.0);
    if (r < 0.0) r += 360.0;
    return (std::abs(r - 360.0) <= 1e-9) ? 0.0 : r;
}

double ccwSpanDeg(double fromDeg, double toDeg)
{
    const double d = normDeg(toDeg - fromDeg);
    return (d <= 1e-9) ? 360.0 : d;
}

double angleDiffDeg(double a, double b)
{
    const double d = std::abs(normDeg(a) - normDeg(b));
    return std::min(d, 360.0 - d);
}

enum class DxfEntityKind { Line, Circle, Arc };

struct DxfEntity {
    DxfEntityKind kind = DxfEntityKind::Line;
    bool isOuter = true;
    Pt2 p1; Pt2 p2;
    double radius = 0.0; double startDeg = 0.0; double endDeg = 0.0;
};

struct PlanarFaceInfo {
    int mapIndex = 0; TopoDS_Face face; double area = 0.0;
    gp_Pnt origin; gp_Dir normal; gp_Dir uHint;
};

struct Frame2D {
    gp_Pnt origin; gp_Vec uAxis; gp_Vec vAxis;
    Pt2 project(const gp_Pnt& p) const { const gp_Vec rel(origin, p); return {rel.Dot(uAxis), rel.Dot(vAxis)}; }
};

bool isSameEntity(const DxfEntity& a, const DxfEntity& b)
{
    if (a.kind != b.kind) return false;
    if (a.kind == DxfEntityKind::Line) {
        return (dist2(a.p1, b.p1) <= kDedupTolMm && dist2(a.p2, b.p2) <= kDedupTolMm) ||
               (dist2(a.p1, b.p2) <= kDedupTolMm && dist2(a.p2, b.p1) <= kDedupTolMm);
    }
    if (a.kind == DxfEntityKind::Circle) {
        return dist2(a.p1, b.p1) <= kDedupTolMm && std::abs(a.radius - b.radius) <= kDedupTolMm;
    }
    return dist2(a.p1, b.p1) <= kDedupTolMm &&
           std::abs(a.radius - b.radius) <= kDedupTolMm &&
           angleDiffDeg(a.startDeg, b.startDeg) <= 1e-3 &&
           angleDiffDeg(a.endDeg, b.endDeg) <= 1e-3;
}

void appendUniqueEntity(std::vector<DxfEntity>& entities, const DxfEntity& ent)
{
    for (const auto& existing : entities) {
        if (isSameEntity(existing, ent)) return;
    }
    entities.push_back(ent);
}

void tessellateSegment(const BRepAdaptor_Curve& curve, const Frame2D& frame,
                       double ta, const Pt2& pa, double tb, const Pt2& pb,
                       int depth, bool isOuter, std::vector<DxfEntity>& out)
{
    const double tm = 0.5 * (ta + tb);
    const Pt2 pm = frame.project(curve.Value(tm));
    const double segLen = dist2(pa, pb);
    const double sag = (segLen > 1e-9)
        ? std::abs((pm.x - pa.x) * ((pb.y - pa.y) / segLen) - (pm.y - pa.y) * ((pb.x - pa.x) / segLen))
        : dist2(pa, pm);

    if (sag > kChordSagTolMm && depth < 12) {
        tessellateSegment(curve, frame, ta, pa, tm, pm, depth + 1, isOuter, out);
        tessellateSegment(curve, frame, tm, pm, tb, pb, depth + 1, isOuter, out);
        return;
    }
    if (segLen > 1e-6) {
        appendUniqueEntity(out, {DxfEntityKind::Line, isOuter, pa, pb, 0.0, 0.0, 0.0});
    }
}

void extractWireEntities(const TopoDS_Wire& wire, const Frame2D& frame,
                         bool isOuter, std::vector<DxfEntity>& out)
{
    for (TopExp_Explorer eExp(wire, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
        if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;

        BRepAdaptor_Curve curve(edge);
        const double u0 = curve.FirstParameter();
        const double u1 = curve.LastParameter();
        if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) continue;

        const GeomAbs_CurveType cType = curve.GetType();
        if (cType == GeomAbs_Line) {
            const Pt2 p0 = frame.project(curve.Value(u0));
            const Pt2 p1 = frame.project(curve.Value(u1));
            if (dist2(p0, p1) > 1e-6) {
                appendUniqueEntity(out, {DxfEntityKind::Line, isOuter, p0, p1, 0.0, 0.0, 0.0});
            }
        } else if (cType == GeomAbs_Circle) {
            const gp_Circ circ = curve.Circle();
            const double radius = circ.Radius();
            if (!std::isfinite(radius) || radius <= 1e-6) continue;
            const Pt2 center = frame.project(circ.Location());
            if (std::abs(std::abs(u1 - u0) - 2.0 * kPi) <= 1e-4) {
                appendUniqueEntity(out, {DxfEntityKind::Circle, isOuter, center, {}, radius, 0.0, 0.0});
            } else {
                const Pt2 pStart = frame.project(curve.Value(u0));
                const Pt2 pMid = frame.project(curve.Value(0.5 * (u0 + u1)));
                const Pt2 pEnd = frame.project(curve.Value(u1));
                const double aStart = normDeg(std::atan2(pStart.y - center.y, pStart.x - center.x) * kRadToDeg);
                const double aMid = normDeg(std::atan2(pMid.y - center.y, pMid.x - center.x) * kRadToDeg);
                const double aEnd = normDeg(std::atan2(pEnd.y - center.y, pEnd.x - center.x) * kRadToDeg);
                const bool ccw = ccwSpanDeg(aStart, aMid) < ccwSpanDeg(aStart, aEnd);
                appendUniqueEntity(out, {DxfEntityKind::Arc, isOuter, center, {}, radius,
                                         ccw ? aStart : aEnd, ccw ? aEnd : aStart});
            }
        } else {
            constexpr int kInitSegs = 8;
            for (int s = 0; s < kInitSegs; ++s) {
                const double ta = u0 + (u1 - u0) * (static_cast<double>(s) / kInitSegs);
                const double tb = u0 + (u1 - u0) * (static_cast<double>(s + 1) / kInitSegs);
                tessellateSegment(curve, frame, ta, frame.project(curve.Value(ta)),
                                  tb, frame.project(curve.Value(tb)), 0, isOuter, out);
            }
        }
    }
}

bool verifySideWallPerpendicular(const TopoDS_Face& face, const gp_Dir& plateNormal)
{
    BRepAdaptor_Surface surf(face);
    const GeomAbs_SurfaceType sType = surf.GetType();
    if (sType == GeomAbs_Plane) {
        return std::abs(surf.Plane().Axis().Direction().Dot(plateNormal)) <= 1e-3;
    }
    if (sType == GeomAbs_Cylinder) {
        return gp_Vec(surf.Cylinder().Axis().Direction()).Crossed(gp_Vec(plateNormal)).Magnitude() <= 1e-3;
    }
    if (sType == GeomAbs_SurfaceOfExtrusion) {
        return gp_Vec(surf.Direction()).Crossed(gp_Vec(plateNormal)).Magnitude() <= 1e-3;
    }
    if (sType == GeomAbs_BSplineSurface) {
        double u1 = 0.0, u2 = 0.0, v1 = 0.0, v2 = 0.0;
        BRepTools::UVBounds(face, u1, u2, v1, v2);
        if (!std::isfinite(u1) || !std::isfinite(u2) || !std::isfinite(v1) || !std::isfinite(v2)) return false;
        for (int iu = 1; iu <= 3; ++iu) {
            const double u = u1 + (u2 - u1) * (static_cast<double>(iu) / 4.0);
            for (int iv = 1; iv <= 3; ++iv) {
                const double v = v1 + (v2 - v1) * (static_cast<double>(iv) / 4.0);
                BRepLProp_SLProps sl(surf, u, v, 1, 1e-6);
                if (!sl.IsNormalDefined() || std::abs(sl.Normal().Dot(plateNormal)) > 1e-3) return false;
            }
        }
        return true;
    }
    return false;
}

QString fmtNum(double v)
{
    return QString::number((std::abs(v) < 1e-9) ? 0.0 : v, 'f', 6);
}

QByteArray buildAsciiDxfR12(const std::vector<DxfEntity>& entities)
{
    double minX = std::numeric_limits<double>::infinity(), minY = minX;
    double maxX = -minX, maxY = -minX;
    auto expand = [&](double x, double y) {
        minX = std::min(minX, x); minY = std::min(minY, y);
        maxX = std::max(maxX, x); maxY = std::max(maxY, y);
    };
    for (const auto& e : entities) {
        if (e.kind == DxfEntityKind::Line) { expand(e.p1.x, e.p1.y); expand(e.p2.x, e.p2.y); }
        else { expand(e.p1.x - e.radius, e.p1.y - e.radius); expand(e.p1.x + e.radius, e.p1.y + e.radius); }
    }
    if (!std::isfinite(minX)) { minX = minY = maxX = maxY = 0.0; }

    QString out;
    out.reserve(static_cast<int>(entities.size() * 140 + 512));
    auto pair = [&](int code, const QString& val) {
        out += QString::number(code); out += QLatin1Char('\n'); out += val; out += QLatin1Char('\n');
    };

    pair(0, QStringLiteral("SECTION")); pair(2, QStringLiteral("HEADER"));
    pair(9, QStringLiteral("$ACADVER"));     pair(1, QStringLiteral("AC1009"));
    pair(9, QStringLiteral("$INSUNITS"));    pair(70, QStringLiteral("4"));
    pair(9, QStringLiteral("$MEASUREMENT")); pair(70, QStringLiteral("1"));
    pair(9, QStringLiteral("$EXTMIN"));
    pair(10, fmtNum(minX)); pair(20, fmtNum(minY)); pair(30, QStringLiteral("0.000000"));
    pair(9, QStringLiteral("$EXTMAX"));
    pair(10, fmtNum(maxX)); pair(20, fmtNum(maxY)); pair(30, QStringLiteral("0.000000"));
    pair(0, QStringLiteral("ENDSEC"));

    pair(0, QStringLiteral("SECTION")); pair(2, QStringLiteral("TABLES"));
    pair(0, QStringLiteral("TABLE")); pair(2, QStringLiteral("LAYER")); pair(70, QStringLiteral("2"));
    pair(0, QStringLiteral("LAYER")); pair(2, QStringLiteral("OUTER")); pair(70, QStringLiteral("0"));
    pair(62, QStringLiteral("7")); pair(6, QStringLiteral("CONTINUOUS"));
    pair(0, QStringLiteral("LAYER")); pair(2, QStringLiteral("HOLES")); pair(70, QStringLiteral("0"));
    pair(62, QStringLiteral("3")); pair(6, QStringLiteral("CONTINUOUS"));
    pair(0, QStringLiteral("ENDTAB")); pair(0, QStringLiteral("ENDSEC"));

    pair(0, QStringLiteral("SECTION")); pair(2, QStringLiteral("ENTITIES"));
    for (const auto& e : entities) {
        const QString layer = e.isOuter ? QStringLiteral("OUTER") : QStringLiteral("HOLES");
        if (e.kind == DxfEntityKind::Line) {
            pair(0, QStringLiteral("LINE")); pair(8, layer);
            pair(10, fmtNum(e.p1.x)); pair(20, fmtNum(e.p1.y)); pair(30, QStringLiteral("0.000000"));
            pair(11, fmtNum(e.p2.x)); pair(21, fmtNum(e.p2.y)); pair(31, QStringLiteral("0.000000"));
        } else if (e.kind == DxfEntityKind::Circle) {
            pair(0, QStringLiteral("CIRCLE")); pair(8, layer);
            pair(10, fmtNum(e.p1.x)); pair(20, fmtNum(e.p1.y)); pair(30, QStringLiteral("0.000000"));
            pair(40, fmtNum(e.radius));
        } else {
            pair(0, QStringLiteral("ARC")); pair(8, layer);
            pair(10, fmtNum(e.p1.x)); pair(20, fmtNum(e.p1.y)); pair(30, QStringLiteral("0.000000"));
            pair(40, fmtNum(e.radius)); pair(50, fmtNum(e.startDeg)); pair(51, fmtNum(e.endDeg));
        }
    }
    pair(0, QStringLiteral("ENDSEC")); pair(0, QStringLiteral("EOF"));
    return out.toUtf8();
}

struct ExtractedPlateProfile {
    bool ok = false;
    QString errorCode;
    QString errorMessage;
    double thicknessMm = 0.0;
    double faceAreaMm2 = 0.0;
    int outerEntityCount = 0;
    int holeLoopCount = 0;
    std::vector<DxfEntity> entities;
};

void computeMinAreaBlankRect(const std::vector<DxfEntity>& entities, double& outWidth, double& outLength)
{
    std::vector<std::pair<double, double>> pts;
    for (const auto& e : entities) {
        if (!e.isOuter) continue;
        if (e.kind == DxfEntityKind::Line) {
            pts.emplace_back(e.p1.x, e.p1.y);
            pts.emplace_back(e.p2.x, e.p2.y);
        } else if (e.kind == DxfEntityKind::Circle) {
            constexpr int kN = 36;
            for (int i = 0; i < kN; ++i) {
                const double a = (2.0 * kPi * i) / kN;
                pts.emplace_back(e.p1.x + e.radius * std::cos(a), e.p1.y + e.radius * std::sin(a));
            }
        } else {
            const double span = ccwSpanDeg(e.startDeg, e.endDeg);
            const int steps = std::max(4, static_cast<int>(std::ceil(span / 10.0)));
            for (int i = 0; i <= steps; ++i) {
                const double a = (e.startDeg + span * (static_cast<double>(i) / steps)) * (kPi / 180.0);
                pts.emplace_back(e.p1.x + e.radius * std::cos(a), e.p1.y + e.radius * std::sin(a));
            }
        }
    }
    Detail::computeMinAreaBlankRect2D(pts, outWidth, outLength);
}

ExtractedPlateProfile extractFlatPlateProfile(const TopoDS_Shape& shape)
{
    ExtractedPlateProfile out;
    auto fail = [&](const QString& code, const QString& msg) {
        out.ok = false; out.errorCode = code; out.errorMessage = msg;
        return out;
    };
    if (shape.IsNull()) return fail(QStringLiteral("ERR_NULL_SHAPE"), QStringLiteral("Cannot export null shape to DXF."));

    try {
        TopTools_IndexedMapOfShape solidMap;
        TopExp::MapShapes(shape, TopAbs_SOLID, solidMap);
        if (solidMap.Extent() == 0) return fail(QStringLiteral("ERR_NO_SOLID"), QStringLiteral("Shape contains no B-Rep solid."));
        if (solidMap.Extent() > 1) return fail(QStringLiteral("ERR_MULTIPLE_SOLIDS"), QStringLiteral("Select a single flat plate solid for DXF export."));

        const TopoDS_Solid solid = TopoDS::Solid(solidMap(1));
        if (BRepCheck_Analyzer(solid).IsValid() != Standard_True) {
            return fail(QStringLiteral("ERR_INVALID_BREP"), QStringLiteral("Solid failed B-Rep validity check."));
        }

        TopTools_IndexedMapOfShape faceMap;
        TopExp::MapShapes(solid, TopAbs_FACE, faceMap);
        std::vector<PlanarFaceInfo> planarFaces;
        for (int i = 1; i <= faceMap.Extent(); ++i) {
            const TopoDS_Face face = TopoDS::Face(faceMap(i));
            BRepAdaptor_Surface surf(face);
            if (surf.GetType() != GeomAbs_Plane) continue;
            GProp_GProps fProps;
            BRepGProp::SurfaceProperties(face, fProps);
            const double area = std::abs(fProps.Mass());
            if (!std::isfinite(area) || area <= 1e-6) continue;
            const gp_Pln pln = surf.Plane();
            gp_Dir n = pln.Axis().Direction();
            if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
            planarFaces.push_back({i, face, area, pln.Location(), n, pln.XAxis().Direction()});
        }
        if (planarFaces.size() < 2) {
            return fail(QStringLiteral("ERR_NOT_A_FLAT_PLATE"), QStringLiteral("Solid does not have two parallel planar faces."));
        }

        int bestA = -1, bestB = -1;
        double bestAreaSum = -1.0, bestThickness = 0.0;
        for (size_t a = 0; a < planarFaces.size(); ++a) {
            for (size_t b = a + 1; b < planarFaces.size(); ++b) {
                const auto& fa = planarFaces[a];
                const auto& fb = planarFaces[b];
                if (fa.normal.Dot(fb.normal) > -0.9999) continue;
                const double t = gp_Vec(fb.origin, fa.origin).Dot(gp_Vec(fa.normal));
                if (!std::isfinite(t) || t <= 1e-3) continue;
                if (std::abs(fa.area - fb.area) / std::max(fa.area, fb.area) > 0.05) continue;
                if (fa.area + fb.area > bestAreaSum) {
                    bestAreaSum = fa.area + fb.area;
                    bestA = static_cast<int>(a); bestB = static_cast<int>(b);
                    bestThickness = t;
                }
            }
        }
        if (bestA < 0 || bestB < 0) {
            return fail(QStringLiteral("ERR_NOT_A_FLAT_PLATE"), QStringLiteral("No matching parallel opposite planar face pair found."));
        }

        const PlanarFaceInfo& f1 = planarFaces[static_cast<size_t>(bestA)];
        const PlanarFaceInfo& f2 = planarFaces[static_cast<size_t>(bestB)];
        for (int i = 1; i <= faceMap.Extent(); ++i) {
            if (i == f1.mapIndex || i == f2.mapIndex) continue;
            if (!verifySideWallPerpendicular(TopoDS::Face(faceMap(i)), f1.normal)) {
                return fail(QStringLiteral("ERR_NOT_A_FLAT_PLATE"), QStringLiteral("Solid has non-perpendicular or non-2D side geometry."));
            }
        }

        const gp_Vec nVec(f1.normal);
        gp_Vec uVec(f1.uHint);
        uVec = uVec - nVec * uVec.Dot(nVec);
        if (uVec.Magnitude() <= 1e-9) {
            const gp_Vec ref = (std::abs(nVec.X()) < 0.9) ? gp_Vec(1, 0, 0) : gp_Vec(0, 1, 0);
            uVec = ref - nVec * ref.Dot(nVec);
        }
        uVec.Normalize();
        const Frame2D frame{f1.origin, uVec, nVec.Crossed(uVec).Normalized()};

        const TopoDS_Wire outerWire = BRepTools::OuterWire(f1.face);
        if (outerWire.IsNull()) return fail(QStringLiteral("ERR_NO_OUTER_WIRE"), QStringLiteral("Plate face has no valid outer wire."));
        extractWireEntities(outerWire, frame, true, out.entities);
        out.outerEntityCount = static_cast<int>(out.entities.size());
        for (TopExp_Explorer wExp(f1.face, TopAbs_WIRE); wExp.More(); wExp.Next()) {
            const TopoDS_Wire w = TopoDS::Wire(wExp.Current());
            if (w.IsNull() || w.IsSame(outerWire)) continue;
            extractWireEntities(w, frame, false, out.entities);
            ++out.holeLoopCount;
        }
        if (out.entities.empty()) return fail(QStringLiteral("ERR_EMPTY_PROFILE"), QStringLiteral("No exportable 2D entities extracted."));
        out.thicknessMm = bestThickness;
        out.faceAreaMm2 = f1.area;
        out.ok = true;
        return out;
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("ERR_OCCT_EXCEPTION"),
                    QStringLiteral("OCCT DXF export error: %1").arg(QString::fromLatin1(ex.GetMessageString())));
    }
}

} // namespace

bool FlatPlateDxfExporter::analyzeFlatPlateShape(const TopoDS_Shape& shape, FlatPlateMetrics& outMetrics)
{
    outMetrics = {};
    const ExtractedPlateProfile prof = extractFlatPlateProfile(shape);
    if (!prof.ok) {
        outMetrics.isFlatPlate = false;
        outMetrics.errorCode = prof.errorCode;
        outMetrics.errorMessage = prof.errorMessage;
        return false;
    }
    outMetrics.isFlatPlate = true;
    outMetrics.thicknessMm = prof.thicknessMm;
    outMetrics.faceAreaMm2 = prof.faceAreaMm2;
    outMetrics.holeLoopCount = prof.holeLoopCount;
    outMetrics.outerEntityCount = prof.outerEntityCount;
    computeMinAreaBlankRect(prof.entities, outMetrics.blankWidthMm, outMetrics.blankLengthMm);
    return true;
}

FlatPlateDxfReport FlatPlateDxfExporter::exportShapeToDxfBytes(const TopoDS_Shape& shape,
                                                               QByteArray* outDxfBytes)
{
    FlatPlateDxfReport report;
    if (outDxfBytes) outDxfBytes->clear();
    const ExtractedPlateProfile prof = extractFlatPlateProfile(shape);
    if (!prof.ok) {
        report.success = false;
        report.errorCode = prof.errorCode;
        report.errorMessage = prof.errorMessage;
        return report;
    }
    report.dxfBytes = buildAsciiDxfR12(prof.entities);
    if (outDxfBytes) *outDxfBytes = report.dxfBytes;
    report.success = true;
    report.thicknessMm = prof.thicknessMm;
    report.outerEntityCount = prof.outerEntityCount;
    report.holeLoopCount = prof.holeLoopCount;
    report.totalEntityCount = static_cast<int>(prof.entities.size());
    return report;
}

FlatPlateDxfReport FlatPlateDxfExporter::exportShapeToDxf(const TopoDS_Shape& shape,
                                                          const QString& filePath)
{
    const QString trimmed = filePath.trimmed();
    if (trimmed.isEmpty() || QFileInfo(trimmed).isDir()) {
        return {false, QStringLiteral("ERR_INVALID_PATH"), QStringLiteral("Invalid DXF output path."), 0.0, 0, 0, 0, {}};
    }
    FlatPlateDxfReport report = exportShapeToDxfBytes(shape);
    if (!report.success) return report;

    QSaveFile file(trimmed);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return {false, QStringLiteral("ERR_FILE_OPEN"),
                QStringLiteral("Cannot open DXF file: %1").arg(file.errorString()), 0.0, 0, 0, 0, {}};
    }
    if (file.write(report.dxfBytes) != report.dxfBytes.size()) {
        file.cancelWriting();
        return {false, QStringLiteral("ERR_FILE_WRITE"), QStringLiteral("Failed to write complete DXF payload."), 0.0, 0, 0, 0, {}};
    }
    if (!file.commit()) {
        return {false, QStringLiteral("ERR_FILE_COMMIT"),
                QStringLiteral("Atomic commit failed: %1").arg(file.errorString()), 0.0, 0, 0, 0, {}};
    }
    return report;
}

FlatPlateDxfReport FlatPlateDxfExporter::exportPartToDxfBytes(const PartDocument& doc,
                                                              int featureIdFilter,
                                                              QByteArray* outDxfBytes)
{
    if (outDxfBytes) outDxfBytes->clear();
    const auto active = doc.bodyRegistry().activeBodies();
    if (active.empty()) {
        return {false, QStringLiteral("ERR_NO_ACTIVE_BODY"), QStringLiteral("No active solid bodies available."), 0.0, 0, 0, 0, {}};
    }
    if (featureIdFilter >= 0) {
        for (const auto& body : active) {
            if (body.sourceFeatureId == featureIdFilter || body.lastFeatureId == featureIdFilter) {
                return exportShapeToDxfBytes(body.shape, outDxfBytes);
            }
        }
        return {false, QStringLiteral("ERR_FEATURE_BODY_NOT_FOUND"),
                QStringLiteral("No active solid body found for feature ID %1.").arg(featureIdFilter), 0.0, 0, 0, 0, {}};
    }
    if (active.size() == 1) return exportShapeToDxfBytes(active.front().shape, outDxfBytes);
    FlatPlateDxfReport lastErr;
    for (auto it = active.rbegin(); it != active.rend(); ++it) {
        if (FlatPlateDxfReport attempt = exportShapeToDxfBytes(it->shape, outDxfBytes); attempt.success) return attempt;
        else lastErr = attempt;
    }
    return lastErr;
}

FlatPlateDxfReport FlatPlateDxfExporter::exportPartToDxf(const PartDocument& doc,
                                                         const QString& filePath,
                                                         int featureIdFilter)
{
    const auto active = doc.bodyRegistry().activeBodies();
    if (active.empty()) {
        return {false, QStringLiteral("ERR_NO_ACTIVE_BODY"), QStringLiteral("No active solid bodies available."), 0.0, 0, 0, 0, {}};
    }
    if (featureIdFilter >= 0) {
        for (const auto& body : active) {
            if (body.sourceFeatureId == featureIdFilter || body.lastFeatureId == featureIdFilter) {
                return exportShapeToDxf(body.shape, filePath);
            }
        }
        return {false, QStringLiteral("ERR_FEATURE_BODY_NOT_FOUND"),
                QStringLiteral("No active solid body found for feature ID %1.").arg(featureIdFilter), 0.0, 0, 0, 0, {}};
    }
    if (active.size() == 1) return exportShapeToDxf(active.front().shape, filePath);
    FlatPlateDxfReport lastErr;
    for (auto it = active.rbegin(); it != active.rend(); ++it) {
        if (FlatPlateDxfReport attempt = exportShapeToDxf(it->shape, filePath); attempt.success) return attempt;
        else lastErr = attempt;
    }
    return lastErr;
}

} // namespace TubeCAD::Model
