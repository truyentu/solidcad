// libs/TubeCAD.App/tools/solid/OffsetFaceTool.cpp
#include "OffsetFaceTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/OffsetFaceCylinderOps.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <variant>

namespace TubeCAD::App {

namespace {

int countShapeFaces(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0;
    int count = 0;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) ++count;
    return count;
}

TopoDS_Face faceAtExplorerIndex(const TopoDS_Shape& shape, int targetIdx)
{
    if (shape.IsNull() || targetIdx < 0) return TopoDS_Face();
    int idx = 0;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
        if (idx == targetIdx) return TopoDS::Face(exp.Current());
    }
    return TopoDS_Face();
}

int findFaceIndexByPointAndNormal(const TopoDS_Shape& shape,
                                  const Eigen::Vector3d& worldPt,
                                  const Eigen::Vector3d& outwardNormal,
                                  TopoDS_Face& outFace)
{
    outFace = TopoDS_Face();
    if (shape.IsNull()) return -1;
    const double nLen = outwardNormal.norm();
    const bool hasNorm = std::isfinite(nLen) && nLen > 1e-9;
    const Eigen::Vector3d targetN = hasNorm
        ? Eigen::Vector3d(outwardNormal / nLen)
        : Eigen::Vector3d(0.0, 0.0, 1.0);
    const bool hasPt = worldPt.allFinite();
    const TopoDS_Shape vtx = hasPt
        ? BRepBuilderAPI_MakeVertex(gp_Pnt(worldPt.x(), worldPt.y(), worldPt.z())).Shape()
        : TopoDS_Shape();

    int bestIdx = -1;
    double bestScore = std::numeric_limits<double>::infinity();
    int idx = 0;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
        const TopoDS_Face f = TopoDS::Face(exp.Current());
        double distMm = 0.0;
        if (hasPt) {
            try {
                BRepExtrema_DistShapeShape ext(vtx, f);
                if (!ext.IsDone() || ext.NbSolution() == 0) continue;
                distMm = ext.Value();
            } catch (const Standard_Failure&) {
                continue;
            }
        }
        double alignPenalty = 0.0;
        try {
            BRepAdaptor_Surface surf(f);
            if (surf.GetType() == GeomAbs_Plane) {
                gp_Dir fn = surf.Plane().Axis().Direction();
                if (f.Orientation() == TopAbs_REVERSED) fn.Reverse();
                const double d = Eigen::Vector3d(fn.X(), fn.Y(), fn.Z()).dot(targetN);
                if (!hasPt && d < 0.85) continue;
                alignPenalty = (1.0 - d) * 10.0;
            } else if (surf.GetType() == GeomAbs_Cylinder && hasPt) {
                Model::CylinderFaceInfo ci;
                if (Model::OffsetFaceCylinderOps::inspectCylindricalFace(f, ci)) {
                    const Eigen::Vector3d proj = ci.axisOrigin + ci.axisDir * ((worldPt - ci.axisOrigin).dot(ci.axisDir));
                    Eigen::Vector3d rad = worldPt - proj;
                    if (rad.norm() > 1e-9) {
                        rad.normalize();
                        if (ci.isInternalHole) rad = -rad;
                        const double d = rad.dot(targetN);
                        alignPenalty = (1.0 - d) * 6.0;
                    }
                }
            } else if (!hasPt) {
                continue;
            }
        } catch (const Standard_Failure&) {
            if (!hasPt) continue;
        }
        const double score = distMm + alignPenalty;
        if (score < bestScore) {
            bestScore = score;
            bestIdx = idx;
            outFace = f;
        }
    }
    return bestIdx;
}

bool parseIntProp(const PropertyValue& value, int& outVal)
{
    if (const auto* i = std::get_if<int>(&value)) { outVal = *i; return true; }
    bool ok = false;
    const double raw = parseNumericProperty(value, QString(), ok);
    if (!ok || !std::isfinite(raw)) return false;
    const double rounded = std::round(raw);
    if (std::abs(raw - rounded) > 1e-6) return false;
    outVal = static_cast<int>(rounded);
    return true;
}

} // namespace

OffsetFaceTool::OffsetFaceTool(Model::PartDocument* document)
    : m_document(document)
{
    populateDefaultFace();
}

void OffsetFaceTool::syncFaceRefsFromIndices()
{
    m_selectedFaceRefs.clear();
    m_faceRef = Model::TopoRef{};
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target || !target->hasShape()) return;
    if (m_selectedFaceIndices.empty() && m_faceIndex >= 0) {
        m_selectedFaceIndices.push_back(m_faceIndex);
    }
    for (int idx : m_selectedFaceIndices) {
        const TopoDS_Face f = faceAtExplorerIndex(target->shape(), idx);
        if (!f.IsNull()) {
            m_selectedFaceRefs.push_back(Model::TopoRefResolver::captureFaceRef(
                0, target->id(), Model::TopoRole::GenericFace, -1, f, target->shape(), target->shapeHistory()));
        }
    }
    if (!m_selectedFaceIndices.empty()) m_faceIndex = m_selectedFaceIndices.front();
    if (!m_selectedFaceRefs.empty()) m_faceRef = m_selectedFaceRefs.front();
}

void OffsetFaceTool::populateDefaultFace()
{
    if (m_faceIndexSetByUser) return;
    if (auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        const int topIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(target->shape(), 0.0, 0.0, 1.0);
        m_faceIndex = (topIdx >= 0) ? topIdx : 0;
        m_selectedFaceIndices = {m_faceIndex};
        m_faceIndexValid = true;
        syncFaceRefsFromIndices();
    }
}

CommandDescriptor OffsetFaceTool::descriptor() const
{
    return {QStringLiteral("part.offset_face"), QStringLiteral("Offset Face"), WorkflowTab::Solid3D,
            QStringLiteral("Modify"), QStringLiteral("offset_face"), QString(),
            QStringLiteral("Push or pull planar and cylindrical faces on an active 3D solid body"), false};
}

PropertySchema OffsetFaceTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pickFace"), QStringLiteral("Click Planar or Cylindrical Faces"), 0U, 1, 32, true});
    schema.addField(NumericExprField{QStringLiteral("offsetMm"), QStringLiteral("Offset Distance"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_offsetMm});
    schema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Offset Face"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void OffsetFaceTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    populateDefaultFace();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Offset Face: click 1..N planar or cylindrical faces and set offset (+out / -in), then click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void OffsetFaceTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document && m_document->feature(hit.entityId) != nullptr) {
        if (m_targetFeatureId != hit.entityId) m_selectedFaceIndices.clear();
        m_targetFeatureId = hit.entityId;
    }
    if (hit.subEntityIndex >= 0) {
        m_faceIndex = hit.subEntityIndex;
        m_selectedFaceIndices = {hit.subEntityIndex};
        m_faceIndexSetByUser = true;
        m_faceIndexValid = true;
        syncFaceRefsFromIndices();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void OffsetFaceTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("faceIndex")) {
        int parsed = 0;
        m_faceIndexValid = parseIntProp(value, parsed);
        if (m_faceIndexValid) {
            m_faceIndex = parsed;
            m_selectedFaceIndices = {parsed};
            m_faceIndexSetByUser = true;
            syncFaceRefsFromIndices();
        }
    } else if (key == QLatin1String("offsetMm") || key == QLatin1String("offset")) {
        m_offsetMm = parseNumericProperty(value, QStringLiteral("mm"), m_offsetValid);
    } else if (key == QLatin1String("targetFeatureId") || key == QLatin1String("targetBodyFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) {
            if (*id != m_targetFeatureId) {
                m_targetFeatureId = *id;
                m_selectedFaceIndices.clear();
                m_faceIndexSetByUser = false;
                populateDefaultFace();
            }
        }
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) m_customName = s->trimmed();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary OffsetFaceTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Offset Face requires an active 3D solid body."));
    const int faceCount = countShapeFaces(target->shape());
    if (!m_faceIndexValid || m_faceIndex < 0 || m_faceIndex >= faceCount) {
        return ValidationSummary::error(QStringLiteral("INVALID_FACE"),
            QStringLiteral("Select at least one valid planar or cylindrical face (0..%1).").arg(std::max(0, faceCount - 1)));
    }
    if (!m_offsetValid || !std::isfinite(m_offsetMm) || std::abs(m_offsetMm) <= 1e-6) {
        return ValidationSummary::error(QStringLiteral("INVALID_OFFSET"), QStringLiteral("Offset distance must be finite and non-zero (mm)."));
    }
    for (int idx : m_selectedFaceIndices) {
        const TopoDS_Face f = faceAtExplorerIndex(target->shape(), idx);
        Model::CylinderFaceInfo ci;
        if (Model::OffsetFaceCylinderOps::inspectCylindricalFace(f, ci)) {
            const double rNew = ci.isInternalHole ? (ci.radiusMm - m_offsetMm) : (ci.radiusMm + m_offsetMm);
            if (!std::isfinite(rNew) || rNew < 0.1) {
                return ValidationSummary::error(QStringLiteral("INVALID_CYL_RADIUS"),
                    QStringLiteral("Target cylinder radius %1 mm is below minimum 0.1 mm.").arg(rNew, 0, 'f', 2));
            }
        }
    }
    return ValidationSummary::ok();
}

bool OffsetFaceTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

std::unique_ptr<QUndoCommand> OffsetFaceTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return nullptr;
    if (!m_faceRef.isValidRef()) syncFaceRefsFromIndices();

    auto feat = std::make_unique<Model::OffsetFaceFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) feat->setName(m_customName);
    feat->setTargetBody(target);
    feat->setFaceIndex(m_faceIndex);
    if (m_faceRef.isValidRef()) feat->setFaceRef(m_faceRef);
    if (m_selectedFaceRefs.size() > 1) {
        feat->setExtraFaceRefs({m_selectedFaceRefs.begin() + 1, m_selectedFaceRefs.end()});
    }
    feat->setOffsetMm(m_offsetMm);
    if (!feat->recompute()) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("OFFSET_FACE_FAILED"), feat->errorMessage()));
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(feat), QStringLiteral("Offset Face"));
}

void OffsetFaceTool::onCancel()
{
    m_targetFeatureId = -1;
    m_faceRef = Model::TopoRef{};
    m_selectedFaceIndices.clear();
    m_selectedFaceRefs.clear();
}

QString OffsetFaceTool::liveMetricText() const
{
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return QStringLiteral("Waiting for an active 3D solid body");
    const TopoDS_Face f = faceAtExplorerIndex(target->shape(), m_faceIndex);
    Model::CylinderFaceInfo ci;
    if (Model::OffsetFaceCylinderOps::inspectCylindricalFace(f, ci)) {
        const double dOld = 2.0 * ci.radiusMm;
        const double rNew = ci.isInternalHole ? (ci.radiusMm - m_offsetMm) : (ci.radiusMm + m_offsetMm);
        const QString kind = ci.isInternalHole ? QStringLiteral("Hole") : QStringLiteral("Boss");
        const QString extra = (m_selectedFaceIndices.size() > 1)
            ? QStringLiteral(" (+%1 face)").arg(m_selectedFaceIndices.size() - 1)
            : QString();
        return QStringLiteral("%1 Ø%2 → Ø%3 mm%4 | %5")
            .arg(kind).arg(dOld, 0, 'f', 1).arg(2.0 * rNew, 0, 'f', 1).arg(extra, target->name());
    }
    const QString action = (m_offsetMm >= 0.0) ? QStringLiteral("Push +") : QStringLiteral("Pull ");
    if (m_selectedFaceIndices.size() > 1) {
        return QStringLiteral("%1%2 mm | %3 faces on %4")
            .arg(action).arg(m_offsetMm, 0, 'f', 1).arg(m_selectedFaceIndices.size()).arg(target->name());
    }
    return QStringLiteral("%1%2 mm | Face #%3 on %4")
        .arg(action).arg(m_offsetMm, 0, 'f', 1).arg(m_faceIndex + 1).arg(target->name());
}

DiagnosticSeverity OffsetFaceTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> OffsetFaceTool::syncedCardProperties() const
{
    return {};
}

bool OffsetFaceTool::pickFaceByNormal(int featureId, const Eigen::Vector3d& outwardNormal)
{
    if (!m_document) return false;
    if (featureId >= 0 && m_document->feature(featureId)) {
        if (m_targetFeatureId != featureId) m_selectedFaceIndices.clear();
        m_targetFeatureId = featureId;
    }
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return false;
    const int idx = Model::OffsetFaceFeature::findFaceIndexByNormal(
        target->shape(), outwardNormal.x(), outwardNormal.y(), outwardNormal.z(), 0.85);
    if (idx < 0) return false;
    m_faceIndex = idx;
    m_selectedFaceIndices = {idx};
    m_faceIndexSetByUser = true;
    m_faceIndexValid = true;
    syncFaceRefsFromIndices();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

bool OffsetFaceTool::pickFaceAtPoint(int featureId, const Eigen::Vector3d& worldPt, const Eigen::Vector3d& outwardNormal)
{
    if (!m_document) return false;
    if (featureId >= 0 && m_document->feature(featureId)) {
        if (m_targetFeatureId != featureId) {
            m_targetFeatureId = featureId;
            m_selectedFaceIndices.clear();
            m_faceIndexSetByUser = false;
        }
    }
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return false;
    TopoDS_Face hitFace;
    const int idx = findFaceIndexByPointAndNormal(target->shape(), worldPt, outwardNormal, hitFace);
    if (idx < 0 || hitFace.IsNull()) return pickFaceByNormal(featureId, outwardNormal);

    if (!m_faceIndexSetByUser) {
        m_selectedFaceIndices = {idx};
        m_faceIndexSetByUser = true;
    } else {
        auto it = std::find(m_selectedFaceIndices.begin(), m_selectedFaceIndices.end(), idx);
        if (it != m_selectedFaceIndices.end()) {
            if (m_selectedFaceIndices.size() > 1) m_selectedFaceIndices.erase(it);
        } else {
            m_selectedFaceIndices.push_back(idx);
        }
    }
    m_faceIndex = m_selectedFaceIndices.front();
    m_faceIndexValid = true;
    syncFaceRefsFromIndices();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

bool OffsetFaceTool::removeChipAt(int slotIndex, int chipIndex)
{
    if (slotIndex != 0 || chipIndex < 0 || chipIndex >= static_cast<int>(m_selectedFaceIndices.size())) return false;
    m_selectedFaceIndices.erase(m_selectedFaceIndices.begin() + chipIndex);
    if (m_selectedFaceIndices.empty()) {
        m_faceIndex = -1;
        m_faceRef = Model::TopoRef{};
        m_selectedFaceRefs.clear();
    } else {
        m_faceIndex = m_selectedFaceIndices.front();
        syncFaceRefsFromIndices();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

QStringList OffsetFaceTool::chipLabels() const
{
    QStringList out;
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target || !target->hasShape()) return out;
    for (int idx : m_selectedFaceIndices) {
        const TopoDS_Face f = faceAtExplorerIndex(target->shape(), idx);
        Model::CylinderFaceInfo ci;
        if (Model::OffsetFaceCylinderOps::inspectCylindricalFace(f, ci)) {
            out.append(QStringLiteral("%1 Ø%2")
                .arg(ci.isInternalHole ? QStringLiteral("Hole") : QStringLiteral("Cyl"))
                .arg(2.0 * ci.radiusMm, 0, 'f', 1));
        } else {
            out.append(QStringLiteral("Face #%1").arg(idx + 1));
        }
    }
    return out;
}

bool OffsetFaceTool::primaryFaceAnchorAndNormal(Eigen::Vector3d& outAnchor, Eigen::Vector3d& outOutwardNormal) const
{
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target || !target->hasShape()) return false;
    TopoDS_Face f;
    if (m_faceRef.isValidRef()) {
        const auto res = Model::TopoRefResolver::resolveFace(m_faceRef, target->shape(), target->id(), target->shapeHistory());
        if (res.isValid()) f = TopoDS::Face(res.shape);
    }
    if (f.IsNull()) f = faceAtExplorerIndex(target->shape(), m_faceIndex);
    return Model::OffsetFaceCylinderOps::computeFaceAnchorAndNormal(f, outAnchor, outOutwardNormal);
}

TopoDS_Shape OffsetFaceTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = (m_offsetMm < 0.0);
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return TopoDS_Shape();
    Model::OffsetFaceFeature prev(-997);
    prev.setTargetBody(target);
    prev.setFaceIndex(m_faceIndex);
    if (m_faceRef.isValidRef()) prev.setFaceRef(m_faceRef);
    if (m_selectedFaceRefs.size() > 1) {
        prev.setExtraFaceRefs({m_selectedFaceRefs.begin() + 1, m_selectedFaceRefs.end()});
    }
    prev.setOffsetMm(m_offsetMm);
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

bool OffsetFaceTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (outTargetFeatureId) *outTargetFeatureId = target ? target->id() : -1;
    return target != nullptr;
}

} // namespace TubeCAD::App
