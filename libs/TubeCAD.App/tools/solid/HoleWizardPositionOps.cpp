// libs/TubeCAD.App/tools/solid/HoleWizardPositionOps.cpp
#include "HoleWizardPositionOps.h"
#include "HoleWizardTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

bool hasValidScan(const std::shared_ptr<ScanSessionState>& state)
{
    return state && state->hasRawMesh() && state->bvh && !state->bvh->empty() &&
           state->bvh->mesh().get() == state->rawMesh.get() && state->transform.isValid();
}

Model::StlExtrudeTarget makeStlTarget(const ScanSessionState& s)
{
    Model::StlExtrudeTarget target;
    target.rawMesh = s.rawMesh;
    target.bvh = s.bvh;
    target.transform = s.transform;
    if (s.cropActive && s.cropBox.valid) target.cropBox = s.cropBox;
    if (!s.hiddenTriangleFlags.empty()) {
        target.hiddenFlags = std::make_shared<const std::vector<uint8_t>>(s.hiddenTriangleFlags);
    }
    return target;
}

QString formatSocketDia(double diameterMm)
{
    return (std::abs(diameterMm - std::round(diameterMm)) < 0.05)
        ? QString::number(diameterMm, 'f', 0)
        : QString::number(diameterMm, 'f', 1);
}

} // namespace

PropertySchema buildHoleWizardTwoTabSchema(const HoleWizardUiState& s)
{
    const QString kTabType = QStringLiteral("Type");
    const QString kTabPos = QStringLiteral("Positions & Wrench");

    PropertySchema schema;
    QStringList boltOpts;
    for (const auto& spec : Model::metricBoltCatalog()) {
        boltOpts.append(QString::fromLatin1(spec.name));
    }

    // === Tab 1: Type ===
    schema.addField(SegmentedToggleField{
        QStringLiteral("boltSize"), QStringLiteral("Bolt Size (ISO / DIN 3124)"),
        boltOpts, std::clamp<int>(s.boltSizeIdx, 0, static_cast<int>(boltOpts.size()) - 1), kTabType});
    schema.addField(SegmentedToggleField{
        QStringLiteral("holeType"), QStringLiteral("Hole Type"),
        {QStringLiteral("Simple"), QStringLiteral("Counterbore"),
         QStringLiteral("Countersink"), QStringLiteral("Tapped")},
        static_cast<int>(s.holeType), kTabType});
    schema.addField(SegmentedToggleField{
        QStringLiteral("clearanceFit"), QStringLiteral("Clearance Fit (ISO 273)"),
        {QStringLiteral("Close"), QStringLiteral("Normal"), QStringLiteral("Loose")},
        static_cast<int>(s.clearanceFit), kTabType});
    schema.addField(CheckboxField{
        QStringLiteral("throughAll"), QStringLiteral("Through All"), s.throughAll, kTabType});
    schema.addField(NumericExprField{
        QStringLiteral("depthMm"), QStringLiteral("Depth"),
        QStringLiteral("mm"), 0.1, 10000.0, 1.0, s.depthMm, kTabType});

    // === Tab 2: Positions & Wrench ===
    schema.addField(SegmentedToggleField{
        QStringLiteral("positionMode"), QStringLiteral("Positioning"),
        {QStringLiteral("Face (UV)"), QStringLiteral("2-Edge Offset"), QStringLiteral("2D Sketch")},
        std::clamp(s.uiPositionModeIdx, 0, 2), kTabPos});
    schema.addField(PickSlotField{
        QStringLiteral("hostFace"), QStringLiteral("Host Planar Face (TopoRef v2)"),
        0x04U, 0, 1, false, kTabPos});
    schema.addField(PickSlotField{
        QStringLiteral("edge1"), QStringLiteral("Reference Edge 1"),
        0x08U, 0, 1, true, kTabPos});
    schema.addField(NumericExprField{
        QStringLiteral("edgeDist1Mm"), QStringLiteral("Dist 1"),
        QStringLiteral("mm"), 0.1, 10000.0, 1.0, s.edgeDist1Mm, kTabPos});
    schema.addField(CheckboxField{
        QStringLiteral("flipEdge1"), QStringLiteral("Flip Side Edge 1"), s.flipEdge1, kTabPos});
    schema.addField(PickSlotField{
        QStringLiteral("edge2"), QStringLiteral("Reference Edge 2"),
        0x08U, 0, 1, false, kTabPos});
    schema.addField(NumericExprField{
        QStringLiteral("edgeDist2Mm"), QStringLiteral("Dist 2"),
        QStringLiteral("mm"), 0.1, 10000.0, 1.0, s.edgeDist2Mm, kTabPos});
    schema.addField(CheckboxField{
        QStringLiteral("flipEdge2"), QStringLiteral("Flip Side Edge 2"), s.flipEdge2, kTabPos});
    schema.addField(CheckboxField{
        QStringLiteral("editPositionsSketch"), QStringLiteral("Edit Positions in 2D Sketch"), false, kTabPos});
    schema.addField(CheckboxField{
        QStringLiteral("multiPointMode"), QStringLiteral("Multi-Point Click on Face"), s.multiPointMode, kTabPos});
    schema.addField(NumericExprField{
        QStringLiteral("socketLengthMm"), QStringLiteral("DIN 3124 Socket Length"),
        QStringLiteral("mm"), 15.0, 200.0, 5.0, s.socketLengthMm, kTabPos});

    schema.addField(LiveMetricBanner{
        QStringLiteral("status"), QStringLiteral("Wrench & Fit"), s.liveSeverity, s.liveText});
    return schema;
}

bool parseHoleNormalLabel(const QString& label, Eigen::Vector3d& outNormal)
{
    if (!label.startsWith(QLatin1String("normal:"))) return false;
    const QStringList parts = label.mid(7).split(QLatin1Char(','));
    if (parts.size() != 3) return false;
    bool okX = false, okY = false, okZ = false;
    const double x = parts[0].trimmed().toDouble(&okX);
    const double y = parts[1].trimmed().toDouble(&okY);
    const double z = parts[2].trimmed().toDouble(&okZ);
    if (!okX || !okY || !okZ) return false;
    const Eigen::Vector3d n(x, y, z);
    if (!n.allFinite() || n.norm() <= 1e-6) return false;
    outNormal = n.normalized();
    return true;
}

Eigen::Vector3d holeCardinalAxisForIndex(int idx)
{
    switch (idx) {
    case 1: return {0.0, 0.0, -1.0};
    case 2: return {1.0, 0.0, 0.0};
    case 3: return {-1.0, 0.0, 0.0};
    case 4: return {0.0, 1.0, 0.0};
    case 5: return {0.0, -1.0, 0.0};
    default: return {0.0, 0.0, 1.0};
    }
}

void seedDefaultHoleCenter(
    Model::PartDocument* document,
    const std::shared_ptr<ScanSessionState>& scanState,
    int selectedTargetFeatureId,
    Eigen::Vector3d& outCenter,
    Eigen::Vector3d& outNormal)
{
    if (auto* target = findTargetActiveFeature(document, selectedTargetFeatureId)) {
        Bnd_Box box; BRepBndLib::Add(target->shape(), box);
        if (!box.IsVoid()) {
            double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
            box.Get(x0, y0, z0, x1, y1, z1);
            outCenter = {roundScanCoord2(0.5 * (x0 + x1)), roundScanCoord2(0.5 * (y0 + y1)), roundScanCoord2(z1)};
            outNormal = Eigen::Vector3d::UnitZ();
            return;
        }
    }
    if (scanState && scanState->hasRawMesh()) {
        const auto wb = transformBoundsToWorld(scanState->rawMesh->bounds(), scanState->transform);
        if (wb.valid) {
            outCenter = {roundScanCoord2(0.5 * (double(wb.min[0]) + double(wb.max[0]))),
                         roundScanCoord2(0.5 * (double(wb.min[1]) + double(wb.max[1]))),
                         roundScanCoord2(double(wb.max[2]))};
            outNormal = Eigen::Vector3d::UnitZ();
        }
    }
}

void computeHoleWizardWrenchPreview(
    Model::PartDocument* document,
    const std::shared_ptr<ScanSessionState>& scanState,
    int selectedTargetFeatureId,
    const QString& boltSize,
    Model::HoleType holeType,
    Model::HoleClearanceFit clearanceFit,
    const Eigen::Vector3d& center,
    const Eigen::Vector3d& outwardNormal,
    double socketLengthMm,
    bool inputsValid,
    WrenchPreviewState& outPreview)
{
    outPreview = WrenchPreviewState{};
    const auto* spec = Model::lookupMetricBoltSpec(boltSize);
    if (!spec || !inputsValid) {
        outPreview.valid = false;
        outPreview.summaryText = QStringLiteral("Click a planar face to host hole & check DIN 3124 wrench clearance");
        return;
    }

    const Eigen::Vector3d unitOut = outwardNormal.normalized();
    const double socketRadius = 0.5 * spec->din3124SocketOdMm + 2.0;
    const double holeDia = (holeType == Model::HoleType::Tapped)
        ? spec->tapDrillDiaMm
        : Model::HoleWizardHostOps::iso273ClearanceDiameterMm(boltSize, clearanceFit);
    const QString fitTag = Model::HoleWizardHostOps::clearanceFitToString(clearanceFit);

    const bool stlOk = hasValidScan(scanState);
    Model::StlExtrudeTarget stlTarget;
    if (stlOk) stlTarget = makeStlTarget(*scanState);

    Model::IFeature* targetBody = findTargetActiveFeature(document, selectedTargetFeatureId);
    std::vector<TopoDS_Shape> otherBodies;
    if (document) {
        for (const auto& body : document->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull() || (targetBody && body.sourceFeatureId == targetBody->id())) continue;
            otherBodies.push_back(body.shape);
        }
    }

    Model::WrenchClearanceReport rep = Model::VirtualWrenchClearanceChecker::check(
        center, unitOut, socketRadius, socketLengthMm, stlOk ? &stlTarget : nullptr, otherBodies);
    if (targetBody && targetBody->hasShape() && !rep.bodyCollision) {
        const auto selfRep = Model::VirtualWrenchClearanceChecker::check(
            center, unitOut, socketRadius, socketLengthMm, nullptr, {targetBody->shape()});
        if (selfRep.bodyCollision) {
            rep.bodyCollision = true;
            rep.clear = false;
            rep.minBodyClearanceMm = std::min(rep.minBodyClearanceMm, selfRep.minBodyClearanceMm);
        }
    }

    outPreview.valid = true;
    outPreview.origin = center;
    outPreview.axis = unitOut;
    outPreview.socketRadiusMm = socketRadius;
    outPreview.socketLengthMm = socketLengthMm;
    outPreview.collision = !rep.clear;
    outPreview.stlCollision = rep.stlCollision;
    outPreview.bodyCollision = rep.bodyCollision;
    outPreview.hasStlOrBody = stlOk || !otherBodies.empty() || (targetBody != nullptr);
    outPreview.minClearanceMm = std::min(rep.minStlClearanceMm, rep.minBodyClearanceMm);

    const QString diaStr = formatSocketDia(2.0 * socketRadius);
    if (!outPreview.collision) {
        outPreview.summaryText = QStringLiteral("%1 %2 (\u00D8%3mm) · DIN \u00D8%4: CLEAR")
            .arg(boltSize, fitTag).arg(holeDia, 0, 'f', 1).arg(diaStr);
    } else {
        const QString blocker = (rep.stlCollision && rep.bodyCollision)
            ? QStringLiteral("STL & Solid") : (rep.stlCollision ? QStringLiteral("STL") : QStringLiteral("Solid"));
        outPreview.summaryText = QStringLiteral("COLLISION! %1 (\u00D8%2) DIN \u00D8%3 blocked vs %4")
            .arg(boltSize).arg(holeDia, 0, 'f', 1).arg(diaStr, blocker);
    }
}

void configureHoleWizardFeature(
    Model::HoleWizardFeature& hole,
    Model::IFeature* targetBody,
    Model::PartDocument* doc,
    const QString& boltSize,
    Model::HoleType holeType,
    Model::HoleClearanceFit clearanceFit,
    Model::HolePositionMode posMode,
    const Model::HoleHostSupport& hostSupport,
    const std::vector<Eigen::Vector2d>& localUVs,
    const std::optional<Model::HoleEdgeOffsetConstraint>& edgeOffset,
    int positionSketchId,
    const Eigen::Vector3d& centerWorld,
    const std::vector<Eigen::Vector3d>& extraCentersWorld,
    const Eigen::Vector3d& outwardNormal,
    double depthMm,
    bool throughAll,
    double socketLengthMm)
{
    hole.setTargetBody(targetBody);
    hole.setHoleType(holeType);
    hole.setBoltSize(boltSize);
    hole.setClearanceFit(clearanceFit);
    hole.setDepth(depthMm);
    hole.setThroughAll(throughAll);
    hole.setSocketLength(socketLengthMm);

    std::vector<Eigen::Vector3d> pts{centerWorld};
    pts.insert(pts.end(), extraCentersWorld.begin(), extraCentersWorld.end());
    hole.setEntryPoints(pts);
    hole.setHoleAxis(-outwardNormal.normalized());

    if (posMode == Model::HolePositionMode::PositionSketch2D && doc && positionSketchId > 0) {
        if (auto* sk = doc->sketch(positionSketchId)) {
            hole.setPositionMode(Model::HolePositionMode::PositionSketch2D);
            hole.setPositionSketch(sk);
            return;
        }
    }
    if (posMode == Model::HolePositionMode::FaceTwoEdgeOffset &&
        hostSupport.valid && edgeOffset.has_value() &&
        edgeOffset->edge1Ref.isValidRef() && edgeOffset->edge2Ref.isValidRef()) {
        hole.setPositionMode(Model::HolePositionMode::FaceTwoEdgeOffset);
        hole.setHostSupport(hostSupport);
        hole.setTwoEdgeOffset(edgeOffset);
        return;
    }
    if (posMode == Model::HolePositionMode::FaceUV && hostSupport.valid && !localUVs.empty()) {
        hole.setPositionMode(Model::HolePositionMode::FaceUV);
        hole.setHostSupport(hostSupport);
        hole.setLocalUVPositions(localUVs);
        return;
    }
    hole.setPositionMode(Model::HolePositionMode::LegacyWorldPoints);
}

} // namespace TubeCAD::App
