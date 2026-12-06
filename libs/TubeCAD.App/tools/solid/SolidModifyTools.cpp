// libs/TubeCAD.App/tools/solid/SolidModifyTools.cpp
#include "SolidModifyTools.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRep_Builder.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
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
    const gp_Dir targetDir = (std::isfinite(nLen) && nLen > 1e-9)
        ? gp_Dir(outwardNormal.x() / nLen, outwardNormal.y() / nLen, outwardNormal.z() / nLen)
        : gp_Dir(0.0, 0.0, 1.0);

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
                const double d = fn.Dot(targetDir);
                if (!hasPt && d < 0.85) continue;
                alignPenalty = (1.0 - d) * 10.0;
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

bool parseIntProperty(const PropertyValue& value, int& outVal)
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

void applyCommonTargetProps(const QString& key, const PropertyValue& value, int& targetFeatureId, QString& customName)
{
    if (key == QLatin1String("targetFeatureId") || key == QLatin1String("targetBodyFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) targetFeatureId = *id;
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) customName = s->trimmed();
    }
}

} // namespace

// === ShellTool (part.shell) ===

ShellTool::ShellTool(Model::PartDocument* document) : m_document(document) {}

void ShellTool::rebuildOpenFaceRefsFromIndices()
{
    m_openFaceRefs.clear();
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target || !target->hasShape()) return;
    for (int idx : m_openFaceIndices) {
        const TopoDS_Face f = faceAtExplorerIndex(target->shape(), idx);
        if (!f.IsNull()) {
            m_openFaceRefs.push_back(Model::TopoRefResolver::captureFaceRef(
                0, target->id(), Model::TopoRole::GenericFace, -1,
                f, target->shape(), target->shapeHistory()));
        }
    }
}

CommandDescriptor ShellTool::descriptor() const
{
    return {QStringLiteral("part.shell"), QStringLiteral("Shell"),
            WorkflowTab::Solid3D, QStringLiteral("Modify"), QStringLiteral("shell"),
            QString(), QStringLiteral("Hollow an active 3D solid body with uniform wall thickness"), false};
}

PropertySchema ShellTool::propertySchema() const
{
    // Decision D4: Removed obsolete openFaceIndex ("-1 Auto") and redundant hollowCavity checkbox.
    // 0 faces picked = Closed Hollow Cavity; click faces in 3D to remove them (pink highlight + chips).
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("openFaces"), QStringLiteral("Faces to Remove (0 = Closed Hollow)"), 0U, 0, 32, false});
    schema.addField(NumericExprField{QStringLiteral("wallThicknessMm"), QStringLiteral("Wall Thickness"),
        QStringLiteral("mm"), 0.1, 1000.0, 0.5, m_wallThicknessMm});
    schema.addField(CheckboxField{QStringLiteral("outward"), QStringLiteral("Shell Outward"), m_outward});
    schema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Shell"),
        liveMetricSeverity(), liveMetricText()});
    return schema;
}

void ShellTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Shell: click 3D faces to remove (highlighted pink) or leave 0 faces for Closed Hollow, set wall thickness, then click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void ShellTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document && m_document->feature(hit.entityId) != nullptr) m_targetFeatureId = hit.entityId;
    if (hit.subEntityIndex >= 0) {
        m_openFaceIndex = hit.subEntityIndex;
        m_openFaceIndices = {hit.subEntityIndex};
        m_openFaceValid = true;
        m_hollowCavity = false;
        rebuildOpenFaceRefsFromIndices();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void ShellTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("wallThicknessMm") || key == QLatin1String("wallThickness")) {
        m_wallThicknessMm = parseNumericProperty(value, QStringLiteral("mm"), m_wallValid);
    } else if (key == QLatin1String("openFaceIndex")) {
        // Legacy programmatic compatibility (SolidModifyToolsTest passes openFaceIndex = -1 for auto top face).
        int parsed = -1;
        m_openFaceValid = parseIntProperty(value, parsed);
        if (m_openFaceValid) {
            m_openFaceIndex = parsed;
            m_openFaceIndices.clear();
            if (parsed >= 0) m_openFaceIndices.push_back(parsed);
            m_hollowCavity = false;
            rebuildOpenFaceRefsFromIndices();
        }
    } else if (key == QLatin1String("hollowCavity")) {
        if (const auto* b = std::get_if<bool>(&value)) m_hollowCavity = *b;
    } else if (key == QLatin1String("outward")) {
        if (const auto* b = std::get_if<bool>(&value)) m_outward = *b;
    } else {
        const int prevTarget = m_targetFeatureId;
        applyCommonTargetProps(key, value, m_targetFeatureId, m_customName);
        if (m_targetFeatureId != prevTarget) rebuildOpenFaceRefsFromIndices();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary ShellTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Shell requires an active 3D solid body."));
    if (!m_wallValid || !std::isfinite(m_wallThicknessMm) || m_wallThicknessMm <= 1e-4) {
        return ValidationSummary::error(QStringLiteral("INVALID_WALL"), QStringLiteral("Wall thickness must be > 0 mm."));
    }
    const int faceCount = countShapeFaces(target->shape());
    if (!m_openFaceValid || m_openFaceIndex < -1 || m_openFaceIndex >= faceCount) {
        return ValidationSummary::error(QStringLiteral("INVALID_OPEN_FACE"),
            QStringLiteral("Open face index must be in [0, %1].").arg(std::max(0, faceCount - 1)));
    }
    return ValidationSummary::ok();
}

bool ShellTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

std::unique_ptr<QUndoCommand> ShellTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return nullptr;

    auto feat = std::make_unique<Model::ShellFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) feat->setName(m_customName);
    feat->setTargetBody(target);
    feat->setWallThicknessMm(m_wallThicknessMm);
    feat->setOutward(m_outward);
    feat->setHollowCavity(m_hollowCavity);
    if (!m_hollowCavity) {
        if (m_openFaceIndices.empty() && m_openFaceIndex >= 0) {
            m_openFaceIndices = {m_openFaceIndex};
            rebuildOpenFaceRefsFromIndices();
        }
        if (!m_openFaceIndices.empty()) {
            feat->setOpenFaceIndices(m_openFaceIndices);
            if (m_openFaceRefs.empty()) rebuildOpenFaceRefsFromIndices();
            if (!m_openFaceRefs.empty()) feat->setOpenFaceRefs(m_openFaceRefs);
        }
    }
    if (!feat->recompute()) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("SHELL_FAILED"), feat->errorMessage()));
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(feat), QStringLiteral("Shell"));
}

void ShellTool::onCancel()
{
    m_targetFeatureId = -1;
    m_openFaceIndices.clear();
    m_openFaceRefs.clear();
    m_hollowCavity = true;
}

QString ShellTool::liveMetricText() const
{
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return QStringLiteral("Waiting for an active 3D solid body");
    QString faceDesc = QStringLiteral("Closed Hollow (0 open)");
    if (!m_hollowCavity) {
        faceDesc = m_openFaceIndices.empty()
            ? QStringLiteral("Auto (top)")
            : QStringLiteral("%1 face(s) removed").arg(m_openFaceIndices.size());
    }
    return QStringLiteral("%1 %2 mm wall on %3 | %4")
        .arg(m_outward ? QStringLiteral("Outward") : QStringLiteral("Inward"))
        .arg(m_wallThicknessMm, 0, 'f', 1).arg(target->name(), faceDesc);
}

DiagnosticSeverity ShellTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> ShellTool::syncedCardProperties() const
{
    return {};
}

bool ShellTool::toggleFaceByNormal(int featureId, const Eigen::Vector3d& outwardNormal)
{
    if (!m_document) return false;
    if (featureId >= 0 && m_document->feature(featureId)) m_targetFeatureId = featureId;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return false;
    const int idx = Model::OffsetFaceFeature::findFaceIndexByNormal(
        target->shape(), outwardNormal.x(), outwardNormal.y(), outwardNormal.z(), 0.85);
    if (idx < 0) return false;
    auto it = std::find(m_openFaceIndices.begin(), m_openFaceIndices.end(), idx);
    if (it != m_openFaceIndices.end()) m_openFaceIndices.erase(it);
    else m_openFaceIndices.push_back(idx);
    m_openFaceIndex = m_openFaceIndices.empty() ? -1 : m_openFaceIndices.back();
    m_openFaceValid = true;
    m_hollowCavity = m_openFaceIndices.empty();
    rebuildOpenFaceRefsFromIndices();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

bool ShellTool::toggleFaceAtPoint(int featureId, const Eigen::Vector3d& worldPt, const Eigen::Vector3d& outwardNormal)
{
    if (!m_document) return false;
    if (featureId >= 0 && m_document->feature(featureId)) m_targetFeatureId = featureId;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return false;
    TopoDS_Face hitFace;
    const int idx = findFaceIndexByPointAndNormal(target->shape(), worldPt, outwardNormal, hitFace);
    if (idx < 0 || hitFace.IsNull()) return toggleFaceByNormal(featureId, outwardNormal);
    auto it = std::find(m_openFaceIndices.begin(), m_openFaceIndices.end(), idx);
    if (it != m_openFaceIndices.end()) m_openFaceIndices.erase(it);
    else m_openFaceIndices.push_back(idx);
    m_openFaceIndex = m_openFaceIndices.empty() ? -1 : m_openFaceIndices.back();
    m_openFaceValid = true;
    m_hollowCavity = m_openFaceIndices.empty();
    rebuildOpenFaceRefsFromIndices();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

bool ShellTool::removeChipAt(int slotIndex, int chipIndex)
{
    if (slotIndex != 0 || chipIndex < 0 || chipIndex >= static_cast<int>(m_openFaceIndices.size())) return false;
    m_openFaceIndices.erase(m_openFaceIndices.begin() + chipIndex);
    m_openFaceIndex = m_openFaceIndices.empty() ? -1 : m_openFaceIndices.back();
    m_hollowCavity = m_openFaceIndices.empty();
    rebuildOpenFaceRefsFromIndices();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

QStringList ShellTool::chipLabels() const
{
    QStringList out;
    for (int idx : m_openFaceIndices) {
        out.append(QStringLiteral("Face #%1").arg(idx + 1));
    }
    return out;
}

TopoDS_Shape ShellTool::buildRemovedFacesCompound() const
{
    if (m_openFaceIndices.empty() || !m_document) return TopoDS_Shape();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target || !target->hasShape()) return TopoDS_Shape();
    BRep_Builder b;
    TopoDS_Compound comp;
    b.MakeCompound(comp);
    int added = 0;
    for (int idx : m_openFaceIndices) {
        const TopoDS_Face f = faceAtExplorerIndex(target->shape(), idx);
        if (!f.IsNull()) {
            b.Add(comp, f);
            ++added;
        }
    }
    return (added > 0) ? TopoDS_Shape(comp) : TopoDS_Shape();
}

TopoDS_Shape ShellTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return TopoDS_Shape();
    Model::ShellFeature prev(-996);
    prev.setTargetBody(target);
    prev.setWallThicknessMm(m_wallThicknessMm);
    prev.setOutward(m_outward);
    prev.setHollowCavity(m_hollowCavity);
    if (!m_hollowCavity) {
        if (!m_openFaceIndices.empty()) {
            prev.setOpenFaceIndices(m_openFaceIndices);
            if (!m_openFaceRefs.empty()) prev.setOpenFaceRefs(m_openFaceRefs);
        } else if (m_openFaceIndex >= 0) {
            prev.setOpenFaceIndices({m_openFaceIndex});
        }
    }
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

bool ShellTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (outTargetFeatureId) *outTargetFeatureId = target ? target->id() : -1;
    return target != nullptr;
}

} // namespace TubeCAD::App
