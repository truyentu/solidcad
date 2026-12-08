// libs/TubeCAD.Workspace/src/WorkspaceSurfaceWave2State.cpp
// Layer 2 reversible Wave 2 undo/redo state codec, SubD3DCurve digest & constraint JSON parser (ZERO VTK/QtGui).
#include "WorkspaceSurfaceWave2Ops.h"

#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace TubeCAD::Workspace::detail {

namespace {

QJsonArray v3Arr(const Eigen::Vector3d& v) { return QJsonArray{v.x(), v.y(), v.z()}; }

Eigen::Vector3d arrV3(const QJsonArray& a, const Eigen::Vector3d& fb = Eigen::Vector3d::Zero())
{
    if (a.size() < 3) return fb;
    return {a[0].toDouble(fb.x()), a[1].toDouble(fb.y()), a[2].toDouble(fb.z())};
}

QJsonArray mapToSortedPairs(const std::unordered_map<int, double>& m)
{
    std::vector<std::pair<int, double>> pairs(m.begin(), m.end());
    std::sort(pairs.begin(), pairs.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    QJsonArray out;
    for (const auto& kv : pairs) out.append(QJsonArray{kv.first, kv.second});
    return out;
}

void pairsToMap(const QJsonArray& arr, std::unordered_map<int, double>& out)
{
    out.clear();
    for (const auto& v : arr) {
        const auto a = v.toArray();
        if (a.size() >= 2) out[a[0].toInt()] = a[1].toDouble();
    }
}

bool parseConstraintKind(const QJsonValue& v, SubDCore::SubDDimConstraintKind& out)
{
    if (v.isDouble()) {
        const int ki = v.toInt(-1);
        if (ki < 0 || ki > 3) return false;
        out = static_cast<SubDCore::SubDDimConstraintKind>(ki);
        return true;
    }
    const QString s = v.toString().trimmed();
    if (s.compare(QLatin1String("VertexDistanceMm"), Qt::CaseInsensitive) == 0 ||
        s.compare(QLatin1String("VertexDistance"), Qt::CaseInsensitive) == 0) {
        out = SubDCore::SubDDimConstraintKind::VertexDistanceMm;
        return true;
    }
    if (s.compare(QLatin1String("EdgeLengthMm"), Qt::CaseInsensitive) == 0 ||
        s.compare(QLatin1String("EdgeLength"), Qt::CaseInsensitive) == 0) {
        out = SubDCore::SubDDimConstraintKind::EdgeLengthMm;
        return true;
    }
    if (s.compare(QLatin1String("PlaneOffsetMm"), Qt::CaseInsensitive) == 0 ||
        s.compare(QLatin1String("PlaneOffset"), Qt::CaseInsensitive) == 0) {
        out = SubDCore::SubDDimConstraintKind::PlaneOffsetMm;
        return true;
    }
    if (s.compare(QLatin1String("EdgeAngleDeg"), Qt::CaseInsensitive) == 0 ||
        s.compare(QLatin1String("EdgeAngle"), Qt::CaseInsensitive) == 0) {
        out = SubDCore::SubDDimConstraintKind::EdgeAngleDeg;
        return true;
    }
    return false;
}

} // namespace

void captureSubDWave2State(const Model::SubDSurfaceFeature& f, QJsonObject& ioObj)
{
    const auto& ext = f.wave2Ext();
    if (!ext.hasAnyWave2Data()) return;

    QJsonObject w2{
        {QStringLiteral("dimOn"), ext.dimensionsEnabled},
        {QStringLiteral("psOn"), ext.powerShellEnabled}
    };
    if (ext.multiResLod.has_value()) {
        const auto& lod = *ext.multiResLod;
        QJsonArray lvls;
        for (const auto& lvl : lod.levels) {
            QJsonArray ds;
            for (const auto& d : lvl.sparseDeltas) {
                ds.append(QJsonArray{d.vertexIndex, d.localUvnMm.x(), d.localUvnMm.y(), d.localUvnMm.z()});
            }
            lvls.append(QJsonObject{{QStringLiteral("l"), lvl.level}, {QStringLiteral("d"), ds}});
        }
        w2[QStringLiteral("lod")] = QJsonObject{{QStringLiteral("lvl"), lod.activeEditLevel}, {QStringLiteral("lvls"), lvls}};
    }
    if (ext.powerShellOptions.has_value()) {
        const auto& ps = *ext.powerShellOptions;
        const auto& b = ps.baseOptions;
        QJsonArray openF;
        for (int fi : ps.openFaceIndices) openF.append(fi);
        w2[QStringLiteral("ps")] = QJsonObject{
            {QStringLiteral("t"), b.thicknessMm}, {QStringLiteral("in"), b.inward},
            {QStringLiteral("rim"), static_cast<int>(b.rimProfile)}, {QStringLiteral("mo"), b.moldClearanceOffsetMm},
            {QStringLiteral("cr"), b.clampWarnRatio}, {QStringLiteral("ef"), b.maxEvenFactor},
            {QStringLiteral("tk"), b.enableTukeyFilter}, {QStringLiteral("si"), b.enableSelfIntersectionGuard},
            {QStringLiteral("fr"), b.flatRim}, {QStringLiteral("rc"), b.rimCreaseSharpness},
            {QStringLiteral("rt"), mapToSortedPairs(ps.regionThicknessMm)},
            {QStringLiteral("ft"), mapToSortedPairs(ps.faceThicknessMm)},
            {QStringLiteral("of"), openF}, {QStringLiteral("ms"), ps.maxTransitionSlopeMmPerEdge},
            {QStringLiteral("pr"), ps.enableLocalPinchRelief}, {QStringLiteral("pp"), ps.maxPinchReliefPasses}
        };
    }
    if (!ext.dimensionConstraints.empty()) {
        QJsonArray dcArr;
        for (const auto& c : ext.dimensionConstraints) {
            QJsonArray vis;
            for (int vi : c.vertexIndices) vis.append(vi);
            dcArr.append(QJsonObject{
                {QStringLiteral("id"), c.id}, {QStringLiteral("k"), static_cast<int>(c.kind)},
                {QStringLiteral("a"), c.vA}, {QStringLiteral("b"), c.vB},
                {QStringLiteral("c"), c.vC}, {QStringLiteral("d"), c.vD},
                {QStringLiteral("vi"), vis}, {QStringLiteral("po"), v3Arr(c.planeOrigin)},
                {QStringLiteral("pn"), v3Arr(c.planeNormal)}, {QStringLiteral("tv"), c.targetValue},
                {QStringLiteral("w"), c.weight}
            });
        }
        w2[QStringLiteral("dc")] = dcArr;
    }
    const auto& dso = ext.dimensionSolveOptions;
    QJsonObject dsoObj{
        {QStringLiteral("mi"), dso.maxIterations}, {QStringLiteral("dt"), dso.distTolMm},
        {QStringLiteral("at"), dso.angleTolDeg}, {QStringLiteral("wl"), dso.wLaplacian},
        {QStringLiteral("wa"), dso.wAnchor}, {QStringLiteral("ld"), dso.lmDamping},
        {QStringLiteral("rp"), dso.respectPinned}, {QStringLiteral("us"), dso.useSymmetryPlane}
    };
    if (dso.useSymmetryPlane) {
        const auto& sp = dso.symmetryPlane;
        dsoObj[QStringLiteral("sp")] = QJsonObject{
            {QStringLiteral("o"), v3Arr(sp.origin)}, {QStringLiteral("n"), v3Arr(sp.normal)},
            {QStringLiteral("m"), static_cast<int>(sp.mode)}, {QStringLiteral("tol"), sp.weldToleranceMm},
            {QStringLiteral("g1"), sp.lockG1Tangent}, {QStringLiteral("sc"), sp.softClampCenterline}
        };
    }
    w2[QStringLiteral("dso")] = dsoObj;
    ioObj[QStringLiteral("w2")] = w2;
}

void restoreSubDWave2State(Model::SubDSurfaceFeature& f, const QJsonObject& obj)
{
    if (!obj.contains(QStringLiteral("w2")) || !obj.value(QStringLiteral("w2")).isObject()) {
        f.setWave2Ext(Model::SubDWave2ExtState{});
        return;
    }
    const QJsonObject w2 = obj.value(QStringLiteral("w2")).toObject();
    Model::SubDWave2ExtState ext;
    ext.dimensionsEnabled = w2.value(QStringLiteral("dimOn")).toBool(false);
    ext.powerShellEnabled = w2.value(QStringLiteral("psOn")).toBool(false);

    if (w2.value(QStringLiteral("lod")).isObject()) {
        const auto lo = w2.value(QStringLiteral("lod")).toObject();
        SubDCore::MultiResLodHierarchy lod;
        lod.baseCage = f.cage();
        lod.activeEditLevel = lo.value(QStringLiteral("lvl")).toInt(0);
        for (const auto& lv : lo.value(QStringLiteral("lvls")).toArray()) {
            const auto lObj = lv.toObject();
            SubDCore::MultiResLodLevel lvl;
            lvl.level = lObj.value(QStringLiteral("l")).toInt(1);
            for (const auto& dv : lObj.value(QStringLiteral("d")).toArray()) {
                const auto da = dv.toArray();
                if (da.size() >= 4) {
                    lvl.sparseDeltas.push_back({da[0].toInt(), Eigen::Vector3d(da[1].toDouble(), da[2].toDouble(), da[3].toDouble())});
                }
            }
            lod.levels.push_back(std::move(lvl));
        }
        ext.multiResLod = std::move(lod);
    }
    if (w2.value(QStringLiteral("ps")).isObject()) {
        const auto po = w2.value(QStringLiteral("ps")).toObject();
        SubDCore::PowerShellOptions ps;
        auto& b = ps.baseOptions;
        b.thicknessMm = po.value(QStringLiteral("t")).toDouble(2.5);
        b.inward = po.value(QStringLiteral("in")).toBool(true);
        b.rimProfile = static_cast<SubDCore::RimProfile>(po.value(QStringLiteral("rim")).toInt(0));
        b.moldClearanceOffsetMm = po.value(QStringLiteral("mo")).toDouble(0.0);
        b.clampWarnRatio = po.value(QStringLiteral("cr")).toDouble(0.70);
        b.maxEvenFactor = po.value(QStringLiteral("ef")).toDouble(b.maxEvenFactor);
        b.enableTukeyFilter = po.value(QStringLiteral("tk")).toBool(b.enableTukeyFilter);
        b.enableSelfIntersectionGuard = po.value(QStringLiteral("si")).toBool(b.enableSelfIntersectionGuard);
        b.flatRim = po.value(QStringLiteral("fr")).toBool(b.flatRim);
        b.rimCreaseSharpness = po.value(QStringLiteral("rc")).toDouble(b.rimCreaseSharpness);
        pairsToMap(po.value(QStringLiteral("rt")).toArray(), ps.regionThicknessMm);
        pairsToMap(po.value(QStringLiteral("ft")).toArray(), ps.faceThicknessMm);
        for (const auto& fv : po.value(QStringLiteral("of")).toArray()) ps.openFaceIndices.push_back(fv.toInt());
        ps.maxTransitionSlopeMmPerEdge = po.value(QStringLiteral("ms")).toDouble(0.50);
        ps.enableLocalPinchRelief = po.value(QStringLiteral("pr")).toBool(true);
        ps.maxPinchReliefPasses = po.value(QStringLiteral("pp")).toInt(6);
        ext.powerShellOptions = std::move(ps);
    }
    for (const auto& cv : w2.value(QStringLiteral("dc")).toArray()) {
        const auto co = cv.toObject();
        SubDCore::SubDDimensionConstraint c;
        c.id = co.value(QStringLiteral("id")).toInt(0);
        c.kind = static_cast<SubDCore::SubDDimConstraintKind>(co.value(QStringLiteral("k")).toInt(1));
        c.vA = co.value(QStringLiteral("a")).toInt(-1);
        c.vB = co.value(QStringLiteral("b")).toInt(-1);
        c.vC = co.value(QStringLiteral("c")).toInt(-1);
        c.vD = co.value(QStringLiteral("d")).toInt(-1);
        for (const auto& vi : co.value(QStringLiteral("vi")).toArray()) c.vertexIndices.push_back(vi.toInt());
        c.planeOrigin = arrV3(co.value(QStringLiteral("po")).toArray());
        c.planeNormal = arrV3(co.value(QStringLiteral("pn")).toArray(), Eigen::Vector3d::UnitZ());
        c.targetValue = co.value(QStringLiteral("tv")).toDouble(0.0);
        c.weight = co.value(QStringLiteral("w")).toDouble(1.0);
        ext.dimensionConstraints.push_back(std::move(c));
    }
    if (w2.value(QStringLiteral("dso")).isObject()) {
        const auto d = w2.value(QStringLiteral("dso")).toObject();
        auto& o = ext.dimensionSolveOptions;
        o.maxIterations = d.value(QStringLiteral("mi")).toInt(30);
        o.distTolMm = d.value(QStringLiteral("dt")).toDouble(0.01);
        o.angleTolDeg = d.value(QStringLiteral("at")).toDouble(0.05);
        o.wLaplacian = d.value(QStringLiteral("wl")).toDouble(1e-2);
        o.wAnchor = d.value(QStringLiteral("wa")).toDouble(1e-4);
        o.lmDamping = d.value(QStringLiteral("ld")).toDouble(1e-5);
        o.respectPinned = d.value(QStringLiteral("rp")).toBool(true);
        o.useSymmetryPlane = d.value(QStringLiteral("us")).toBool(false);
        if (d.value(QStringLiteral("sp")).isObject()) {
            const auto spObj = d.value(QStringLiteral("sp")).toObject();
            o.symmetryPlane.origin = arrV3(spObj.value(QStringLiteral("o")).toArray());
            o.symmetryPlane.normal = arrV3(spObj.value(QStringLiteral("n")).toArray(), Eigen::Vector3d::UnitX());
            o.symmetryPlane.mode = static_cast<SubDCore::SymmetryMode>(spObj.value(QStringLiteral("m")).toInt(0));
            o.symmetryPlane.weldToleranceMm = spObj.value(QStringLiteral("tol")).toDouble(0.5);
            o.symmetryPlane.lockG1Tangent = spObj.value(QStringLiteral("g1")).toBool(true);
            o.symmetryPlane.softClampCenterline = spObj.value(QStringLiteral("sc")).toBool(true);
        } else if (o.useSymmetryPlane && f.symmetryPlane().has_value()) {
            o.symmetryPlane = *f.symmetryPlane();
        }
    }
    f.setWave2Ext(ext);
}

void appendSubD3DCurveDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws)
{
    bool any = false;
    for (const auto* f : ws.partDocument().features()) {
        const auto* crv = dynamic_cast<const Model::SubD3DCurveFeature*>(f);
        if (!crv) continue;
        if (!any) { sha.addData("|crv3d:"); any = true; }
        sha.addData(QByteArray::number(crv->id()));
        sha.addData(":");
        sha.addData(QByteArray::number(crv->sourceFeature() ? crv->sourceFeature()->id() : -1));
        sha.addData(":E");
        sha.addData(QByteArray::number(static_cast<int>(crv->selectedEdges().size())));
        sha.addData(":V");
        sha.addData(crv->isValid() ? "1" : "0");
        sha.addData(crv->isClosed() ? "C" : "O");
        const auto& edgeSeq = crv->orderedEdges().empty() ? crv->selectedEdges() : crv->orderedEdges();
        for (const auto& ep : edgeSeq) {
            sha.addData(",");
            sha.addData(QByteArray::number(ep.first));
            sha.addData("-");
            sha.addData(QByteArray::number(ep.second));
        }
        sha.addData(":L");
        sha.addData(QByteArray::number(std::isfinite(crv->totalLengthMm()) ? crv->totalLengthMm() : 0.0, 'f', 3));
        sha.addData("|");
    }
}

bool parseWave2DimConstraintsJson(const QString& jsonStr,
                                  std::vector<SubDCore::SubDDimensionConstraint>& outConstraints,
                                  QString* errorOut)
{
    outConstraints.clear();
    if (jsonStr.trimmed().isEmpty()) return true;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (!doc.isArray()) {
        if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_DIM_INVALID: constraintsJson must be a JSON array.");
        return false;
    }
    int nextId = 1;
    for (const auto& cv : doc.array()) {
        if (!cv.isObject()) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_DIM_INVALID: Non-object entry in constraintsJson.");
            return false;
        }
        const QJsonObject co = cv.toObject();
        SubDCore::SubDDimensionConstraint c;
        c.id = co.contains(QStringLiteral("id")) ? co.value(QStringLiteral("id")).toInt(nextId) : nextId;
        nextId = std::max(nextId + 1, c.id + 1);
        if (!parseConstraintKind(co.value(QStringLiteral("kind")), c.kind)) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_DIM_INVALID: Unknown dimension constraint kind.");
            return false;
        }
        c.vA = co.value(QStringLiteral("vA")).toInt(-1);
        c.vB = co.value(QStringLiteral("vB")).toInt(-1);
        c.vC = co.value(QStringLiteral("vC")).toInt(-1);
        c.vD = co.value(QStringLiteral("vD")).toInt(-1);
        for (const auto& vi : co.value(QStringLiteral("vertexIndices")).toArray()) c.vertexIndices.push_back(vi.toInt(-1));
        if (co.contains(QStringLiteral("planeOrigin"))) c.planeOrigin = arrV3(co.value(QStringLiteral("planeOrigin")).toArray());
        if (co.contains(QStringLiteral("planeNormal"))) c.planeNormal = arrV3(co.value(QStringLiteral("planeNormal")).toArray(), Eigen::Vector3d::UnitZ());
        c.targetValue = co.value(QStringLiteral("targetValue")).toDouble(std::numeric_limits<double>::quiet_NaN());
        c.weight = co.value(QStringLiteral("weight")).toDouble(1.0);
        if (!std::isfinite(c.targetValue) || !std::isfinite(c.weight) || c.weight <= 0.0) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_DIM_INVALID: Non-finite targetValue or weight.");
            return false;
        }
        outConstraints.push_back(std::move(c));
    }
    return true;
}

} // namespace TubeCAD::Workspace::detail
