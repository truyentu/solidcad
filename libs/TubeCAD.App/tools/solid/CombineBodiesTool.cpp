// libs/TubeCAD.App/tools/solid/CombineBodiesTool.cpp
#include "CombineBodiesTool.h"

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>

#include <algorithm>

namespace TubeCAD::App {

CombineBodiesTool::CombineBodiesTool(Model::PartDocument* document)
    : m_document(document)
{
    autoSeedDefaultBodies();
}

CommandDescriptor CombineBodiesTool::descriptor() const
{
    return {
        QStringLiteral("part.combine"),
        QStringLiteral("Combine Bodies"),
        WorkflowTab::Solid3D,
        QStringLiteral("Modify"),
        QStringLiteral("combine_bodies"),
        QString(),
        QStringLiteral("Boolean Add, Subtract (including Tube Saddle Cut), or Common across 3D solid bodies"),
        false
    };
}

PropertySchema CombineBodiesTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{
        QStringLiteral("operation"), QStringLiteral("Operation"),
        {QStringLiteral("Add"), QStringLiteral("Subtract"), QStringLiteral("Common")},
        static_cast<int>(m_operation)});
    schema.addField(PickSlotField{
        QStringLiteral("mainBody"), QStringLiteral("Main Body"),
        0U, 1, 1, true});
    schema.addField(PickSlotField{
        QStringLiteral("toolBodies"), QStringLiteral("Tool Bodies (Solids / Tubes)"),
        0U, 1, 32, false});
    schema.addField(CheckboxField{
        QStringLiteral("keepToolBodies"), QStringLiteral("Keep Tool Bodies"), m_keepToolBodies});
    schema.addField(LiveMetricBanner{
        QStringLiteral("status"), QStringLiteral("Combine"),
        liveMetricSeverity(), liveMetricText()});
    return schema;
}

void CombineBodiesTool::autoSeedDefaultBodies()
{
    if (!m_document) return;
    if (m_mainFeatureId > 0 && m_document->feature(m_mainFeatureId) != nullptr) return;
    const auto active = m_document->bodyRegistry().activeBodies();
    if (!active.empty()) {
        m_mainFeatureId = active.front().sourceFeatureId;
        m_activeSlot = 1;
        if (active.size() >= 2 && m_toolFeatureIds.empty() && m_externalTools.empty()) {
            const int secondId = active[1].sourceFeatureId;
            if (secondId != m_mainFeatureId) {
                m_toolFeatureIds.push_back(secondId);
            }
        }
    }
}

void CombineBodiesTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    autoSeedDefaultBodies();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral(
            "Combine Bodies: pick Main Body then 1..N Tool Bodies or Roll Cage Tubes, choose Add/Subtract/Common, then click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CombineBodiesTool::onEntityPicked(const PickHit& hit)
{
    if (!m_document || hit.entityId <= 0 || !m_document->feature(hit.entityId)) return;
    if (m_activeSlot == 0 || m_mainFeatureId <= 0) {
        setMainFeatureId(hit.entityId);
    } else {
        toggleToolFeatureId(hit.entityId);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CombineBodiesTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("operation")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            const int c = std::clamp(*idx, 0, 2);
            m_operation = static_cast<Model::BooleanType>(c);
        } else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->compare(QLatin1String("Subtract"), Qt::CaseInsensitive) == 0 ||
                s->compare(QLatin1String("Cut"), Qt::CaseInsensitive) == 0) {
                m_operation = Model::BooleanType::Cut;
            } else if (s->compare(QLatin1String("Common"), Qt::CaseInsensitive) == 0 ||
                       s->compare(QLatin1String("Intersection"), Qt::CaseInsensitive) == 0) {
                m_operation = Model::BooleanType::Intersection;
            } else {
                m_operation = Model::BooleanType::Union;
            }
        }
    } else if (key == QLatin1String("keepToolBodies")) {
        if (const auto* b = std::get_if<bool>(&value)) m_keepToolBodies = *b;
    } else if (key == QLatin1String("mainFeatureId") || key == QLatin1String("firstShapeId")) {
        if (const auto* id = std::get_if<int>(&value)) setMainFeatureId(*id);
    } else if (key == QLatin1String("toolFeatureId") || key == QLatin1String("secondShapeId")) {
        if (const auto* id = std::get_if<int>(&value)) toggleToolFeatureId(*id);
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) m_customName = s->trimmed();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CombineBodiesTool::setMainFeatureId(int featureId)
{
    if (!m_document || featureId <= 0 || !m_document->feature(featureId)) return;
    m_mainFeatureId = featureId;
    m_toolFeatureIds.erase(
        std::remove(m_toolFeatureIds.begin(), m_toolFeatureIds.end(), featureId),
        m_toolFeatureIds.end());
    m_activeSlot = 1;
}

bool CombineBodiesTool::toggleToolFeatureId(int featureId)
{
    if (!m_document || featureId <= 0 || featureId == m_mainFeatureId) return false;
    if (!m_document->feature(featureId)) return false;
    const auto it = std::find(m_toolFeatureIds.begin(), m_toolFeatureIds.end(), featureId);
    if (it != m_toolFeatureIds.end()) {
        m_toolFeatureIds.erase(it);
    } else {
        m_toolFeatureIds.push_back(featureId);
    }
    return true;
}

bool CombineBodiesTool::toggleExternalTubeTool(int tubeMemberId, const TopoDS_Shape& shape, const QString& label)
{
    if (shape.IsNull()) return false;
    const auto it = std::find_if(m_externalTools.begin(), m_externalTools.end(),
        [tubeMemberId](const ExternalCombineTool& t) {
            return tubeMemberId > 0 && t.tubeMemberId == tubeMemberId;
        });
    if (it != m_externalTools.end()) {
        m_externalTools.erase(it);
    } else {
        m_externalTools.push_back({tubeMemberId, label.isEmpty() ? QStringLiteral("Tube #%1").arg(tubeMemberId) : label, shape});
    }
    return true;
}

bool CombineBodiesTool::removeChipAt(int slotIndex, int chipIndex)
{
    if (chipIndex < 0) return false;
    if (slotIndex == 0) {
        if (m_mainFeatureId <= 0) return false;
        m_mainFeatureId = -1;
        m_activeSlot = 0;
        return true;
    }
    if (slotIndex == 1) {
        const size_t idx = static_cast<size_t>(chipIndex);
        if (idx < m_toolFeatureIds.size()) {
            m_toolFeatureIds.erase(m_toolFeatureIds.begin() + static_cast<std::ptrdiff_t>(idx));
            return true;
        }
        const size_t extIdx = idx - m_toolFeatureIds.size();
        if (extIdx < m_externalTools.size()) {
            m_externalTools.erase(m_externalTools.begin() + static_cast<std::ptrdiff_t>(extIdx));
            return true;
        }
    }
    return false;
}

void CombineBodiesTool::clearTools()
{
    m_toolFeatureIds.clear();
    m_externalTools.clear();
}

QStringList CombineBodiesTool::mainChipLabels() const
{
    QStringList out;
    if (m_document && m_mainFeatureId > 0) {
        if (const auto* f = m_document->feature(m_mainFeatureId)) {
            out.append(f->name());
        }
    }
    return out;
}

QStringList CombineBodiesTool::toolChipLabels() const
{
    QStringList out;
    if (m_document) {
        for (int tid : m_toolFeatureIds) {
            if (const auto* f = m_document->feature(tid)) out.append(f->name());
        }
    }
    for (const auto& ext : m_externalTools) {
        out.append(ext.label);
    }
    return out;
}

bool CombineBodiesTool::configureFeature(Model::BooleanFeature& feat) const
{
    if (!m_document) return false;
    auto* mainF = m_document->feature(m_mainFeatureId);
    if (!mainF || !mainF->hasShape()) return false;

    feat.setBooleanType(m_operation);
    feat.setFirstShape(mainF);
    feat.setKeepToolBodies(m_keepToolBodies);

    std::vector<Model::IFeature*> toolFeats;
    for (int tid : m_toolFeatureIds) {
        if (tid == m_mainFeatureId) continue;
        if (auto* tf = m_document->feature(tid); tf && tf->hasShape()) {
            toolFeats.push_back(tf);
        }
    }
    if (!toolFeats.empty()) {
        feat.setSecondShape(toolFeats.front());
        if (toolFeats.size() > 1) {
            feat.setExtraToolShapes(std::vector<Model::IFeature*>(toolFeats.begin() + 1, toolFeats.end()));
        }
    } else {
        feat.setSecondShape(nullptr);
    }

    if (!m_externalTools.empty()) {
        std::vector<TopoDS_Shape> shapes;
        std::vector<int> ids;
        std::vector<QString> labels;
        shapes.reserve(m_externalTools.size());
        ids.reserve(m_externalTools.size());
        labels.reserve(m_externalTools.size());
        for (const auto& ext : m_externalTools) {
            shapes.push_back(ext.shape);
            ids.push_back(ext.tubeMemberId);
            labels.push_back(ext.label);
        }
        feat.setExternalToolShapes(shapes, ids, labels);
    }
    return (!toolFeats.empty() || !m_externalTools.empty());
}

ValidationSummary CombineBodiesTool::validate() const
{
    if (!m_document) {
        return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    }
    auto* mainF = m_document->feature(m_mainFeatureId);
    if (!mainF || !mainF->hasShape()) {
        return ValidationSummary::error(QStringLiteral("NO_MAIN_BODY"), QStringLiteral("Pick a Main 3D solid body first."));
    }
    if (totalToolCount() == 0) {
        return ValidationSummary::error(QStringLiteral("NO_TOOL_BODY"), QStringLiteral("Pick 1 or more Tool Bodies (or Roll Cage Tubes)."));
    }
    for (int tid : m_toolFeatureIds) {
        if (tid == m_mainFeatureId) {
            return ValidationSummary::error(QStringLiteral("SELF_TOOL"), QStringLiteral("Main body cannot also be a Tool body."));
        }
    }
    return ValidationSummary::ok();
}

bool CombineBodiesTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

TopoDS_Shape CombineBodiesTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = (m_operation == Model::BooleanType::Cut);
    if (!isReadyToPreview()) return TopoDS_Shape();
    Model::BooleanFeature prev(-985);
    if (!configureFeature(prev)) return TopoDS_Shape();
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

bool CombineBodiesTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    if (outTargetFeatureId) *outTargetFeatureId = m_mainFeatureId;
    return isReadyToPreview() && m_mainFeatureId > 0;
}

TopoDS_Shape CombineBodiesTool::buildHighlightedFacesShape() const
{
    if (!m_document || m_toolFeatureIds.empty() && m_externalTools.empty()) return TopoDS_Shape();
    BRep_Builder bb;
    TopoDS_Compound comp;
    bb.MakeCompound(comp);
    int added = 0;
    for (int tid : m_toolFeatureIds) {
        if (auto* f = m_document->feature(tid); f && f->hasShape()) {
            bb.Add(comp, f->shape());
            ++added;
        }
    }
    for (const auto& ext : m_externalTools) {
        if (!ext.shape.IsNull()) {
            bb.Add(comp, ext.shape);
            ++added;
        }
    }
    return added > 0 ? TopoDS_Shape(comp) : TopoDS_Shape();
}

std::unique_ptr<QUndoCommand> CombineBodiesTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;

    auto feat = std::make_unique<Model::BooleanFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) feat->setName(m_customName);
    if (!configureFeature(*feat)) return nullptr;
    if (!feat->recompute()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("COMBINE_FAILED"), feat->errorMessage()));
        }
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(
        m_document.data(), std::move(feat), QStringLiteral("Combine Bodies"));
}

void CombineBodiesTool::onCancel()
{
    m_mainFeatureId = -1;
    m_toolFeatureIds.clear();
    m_externalTools.clear();
    m_activeSlot = 0;
}

QString CombineBodiesTool::liveMetricText() const
{
    if (!m_document) return QStringLiteral("No document attached");
    const auto* mainF = m_document->feature(m_mainFeatureId);
    if (!mainF) return QStringLiteral("Pick Main Body, then pick Tool Body / Tube");
    const QString opName = (m_operation == Model::BooleanType::Union) ? QStringLiteral("Add")
        : ((m_operation == Model::BooleanType::Cut) ? QStringLiteral("Subtract") : QStringLiteral("Common"));
    return QStringLiteral("%1: Main '%2' + %3 tool(s) | Keep Tools: %4")
        .arg(opName, mainF->name())
        .arg(totalToolCount())
        .arg(m_keepToolBodies ? QStringLiteral("ON") : QStringLiteral("OFF"));
}

DiagnosticSeverity CombineBodiesTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
