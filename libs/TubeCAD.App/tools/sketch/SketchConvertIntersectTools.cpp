// libs/TubeCAD.App/tools/sketch/SketchConvertIntersectTools.cpp
#include "SketchConvertIntersectTools.h"

#include <TubeCAD/Model/Sketch/SketchFastOps.h>

#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Pnt.hxx>

#include <cmath>
#include <variant>

namespace TubeCAD::App {

namespace {

double parseSketchNum(const PropertyValue& val, bool& ok)
{
    ok = true;
    if (const auto* d = std::get_if<double>(&val)) return *d;
    if (const auto* i = std::get_if<int>(&val)) return static_cast<double>(*i);
    if (const auto* s = std::get_if<QString>(&val)) {
        const auto parsed = NumericExprParser::evaluateMm(*s, QStringLiteral("mm"));
        if (parsed.has_value() && std::isfinite(*parsed)) return *parsed;
    }
    ok = false;
    return 0.0;
}

} // namespace

// =============================================================================
// SketchConvertEntitiesTool (sketch.convert_entities)
// =============================================================================
SketchConvertEntitiesTool::SketchConvertEntitiesTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state))
{
}

CommandDescriptor SketchConvertEntitiesTool::descriptor() const
{
    return {QStringLiteral("sketch.convert_entities"), QStringLiteral("Convert Entities"),
            WorkflowTab::Sketch2D, QStringLiteral("Ref"), QStringLiteral("sk_convert"),
            QString(), QStringLiteral("Project 3D solid edges/loops onto the active 2D Sketch plane"), true};
}

PropertySchema SketchConvertEntitiesTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{
        QStringLiteral("scopeMode"), QStringLiteral("Edge Scope"),
        {QStringLiteral("Picked / Near Plane"), QStringLiteral("All Body Edges")}, m_scopeMode});
    schema.addField(NumericExprField{
        QStringLiteral("planeBandMm"), QStringLiteral("Max Plane Dist"),
        QStringLiteral("mm"), 0.5, 5000.0, 5.0, m_planeBandMm});
    schema.addField(CheckboxField{
        QStringLiteral("asConstruction"), QStringLiteral("As Construction Geometry"), m_asConstruction});
    schema.addField(LiveMetricBanner{
        liveMetricKey(), QStringLiteral("Convert"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SketchConvertEntitiesTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_state) m_state->pickedConvertEdges.clear();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Convert Entities: click 3D solid/tube edges in viewport (or use Near Plane) and click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchConvertEntitiesTool::onCancel()
{
    if (m_state) m_state->pickedConvertEdges.clear();
    SketchFabToolBase::onCancel();
}

void SketchConvertEntitiesTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("scopeMode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_scopeMode = (*idx == 1) ? 1 : 0;
    } else if (key == QLatin1String("planeBandMm")) {
        m_planeBandMm = parseSketchNum(value, m_planeBandValid);
    } else if (key == QLatin1String("asConstruction")) {
        if (const auto* b = std::get_if<bool>(&value)) m_asConstruction = *b;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

std::vector<TopoDS_Edge> SketchConvertEntitiesTool::collectCandidateEdges() const
{
    std::vector<TopoDS_Edge> out;
    const Model::Sketch* sk = activeSketch();
    if (!sk || !m_state || !m_state->partDocument) return out;

    const auto& pl = sk->plane();
    auto isProjectableEdge = [&](const TopoDS_Edge& edge, bool checkBand) -> bool {
        double f = 0.0, l = 0.0;
        Handle(Geom_Curve) c = BRep_Tool::Curve(edge, f, l);
        if (c.IsNull()) return false;
        if (!c->IsClosed()) {
            const gp_Pnt pA = c->Value(f);
            const gp_Pnt pB = c->Value(l);
            const gp_Pnt pM = c->Value(0.5 * (f + l));
            const auto [ua, va] = pl.toLocal2D({pA.X(), pA.Y(), pA.Z()});
            const auto [ub, vb] = pl.toLocal2D({pB.X(), pB.Y(), pB.Z()});
            const auto [um, vm] = pl.toLocal2D({pM.X(), pM.Y(), pM.Z()});
            if (std::hypot(ub - ua, vb - va) <= 1e-3 && std::hypot(um - ua, vm - va) <= 1e-3) {
                return false; // Edge is perpendicular to Sketch plane (projects to a point)
            }
        }
        if (checkBand) {
            const gp_Pnt mid = c->Value(0.5 * (f + l));
            const double dist = std::abs(pl.signedDistance(Geometry::Point3(mid.X(), mid.Y(), mid.Z())));
            if (dist > m_planeBandMm) return false;
        }
        return true;
    };

    if (m_scopeMode == 0 && !m_state->pickedConvertEdges.empty()) {
        for (const auto& edge : m_state->pickedConvertEdges) {
            if (isProjectableEdge(edge, false)) out.push_back(edge);
        }
        return out;
    }

    auto appendFromShape = [&](const TopoDS_Shape& shape) {
        if (shape.IsNull()) return;
        TopTools_IndexedMapOfShape emap;
        TopExp::MapShapes(shape, TopAbs_EDGE, emap);
        for (int i = 1; i <= emap.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(emap(i));
            if (isProjectableEdge(edge, m_scopeMode == 0)) out.push_back(edge);
        }
    };

    for (const auto& body : m_state->partDocument->bodyRegistry().activeBodies()) {
        appendFromShape(body.shape);
    }
    if (m_state->externalShapesProvider) {
        for (const auto& s : m_state->externalShapesProvider()) appendFromShape(s);
    }
    return out;
}

ValidationSummary SketchConvertEntitiesTool::validate() const
{
    if (!activeSketch()) {
        return ValidationSummary::error(QStringLiteral("NO_SKETCH"), QStringLiteral("Enter Sketch 2D mode first."));
    }
    if (!m_planeBandValid || m_planeBandMm <= 0.0) {
        return ValidationSummary::error(QStringLiteral("BAD_BAND"), QStringLiteral("Max plane distance must be > 0 mm."));
    }
    if (collectCandidateEdges().empty()) {
        return ValidationSummary::error(QStringLiteral("NO_3D_EDGES"),
            QStringLiteral("No 3D solid/tube edges within range. Increase Max Plane Dist or switch to All Body Edges."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchConvertEntitiesTool::commit()
{
    Model::Sketch* sk = activeSketch();
    if (!sk || !isReadyToPreview()) return nullptr;
    const auto edges = collectCandidateEdges();
    if (edges.empty()) return nullptr;

    SketchSnapshot before = captureSketchSnapshot(*sk);
    const auto res = Model::SketchFastOps::convert3DEdgesToSketch(*sk, edges, m_asConstruction);
    if (!res.success || res.createdEntityIds.empty()) return nullptr;
    if (m_state) m_state->pickedConvertEdges.clear();
    SketchSnapshot after = captureSketchSnapshot(*sk);
    m_state->notifySketchModified(sk->id());
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, sk->id(), std::move(before), std::move(after),
        QStringLiteral("Convert Entities (%1)").arg(res.createdEntityIds.size()), true);
}

QString SketchConvertEntitiesTool::liveMetricText() const
{
    if (m_scopeMode == 0 && m_state && !m_state->pickedConvertEdges.empty()) {
        return QStringLiteral("%1 picked 3D edge(s) ready to project onto Sketch").arg(m_state->pickedConvertEdges.size());
    }
    const auto edges = collectCandidateEdges();
    return QStringLiteral("%1 3D edge(s) ready to project (click 3D edges to filter)").arg(edges.size());
}

DiagnosticSeverity SketchConvertEntitiesTool::liveMetricSeverity() const
{
    return collectCandidateEdges().empty() ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

// =============================================================================
// SketchIntersectionCurveTool (sketch.intersection_curve)
// =============================================================================
SketchIntersectionCurveTool::SketchIntersectionCurveTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state))
{
}

CommandDescriptor SketchIntersectionCurveTool::descriptor() const
{
    return {QStringLiteral("sketch.intersection_curve"), QStringLiteral("Intersection Curve"),
            WorkflowTab::Sketch2D, QStringLiteral("Ref"), QStringLiteral("sk_intersect"),
            QString(), QStringLiteral("Slice active 3D Solid Bodies & Roll Cage Tubes with active Sketch plane"), true};
}

PropertySchema SketchIntersectionCurveTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(CheckboxField{QStringLiteral("includeSolids"), QStringLiteral("Include 3D Solid Bodies"), m_includeSolids});
    schema.addField(CheckboxField{QStringLiteral("includeTubes"), QStringLiteral("Include Roll Cage Tubes"), m_includeTubes});
    schema.addField(NumericExprField{QStringLiteral("chordTolMm"), QStringLiteral("Spline Chord Tol"), QStringLiteral("mm"), 0.02, 5.0, 0.05, m_chordTolMm});
    schema.addField(CheckboxField{QStringLiteral("asConstruction"), QStringLiteral("As Construction Geometry"), m_asConstruction});
    schema.addField(LiveMetricBanner{liveMetricKey(), QStringLiteral("Intersect"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SketchIntersectionCurveTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Intersection Curve: slice 3D solids & tubes with active Sketch plane and click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchIntersectionCurveTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("includeSolids")) {
        if (const auto* b = std::get_if<bool>(&value)) m_includeSolids = *b;
    } else if (key == QLatin1String("includeTubes")) {
        if (const auto* b = std::get_if<bool>(&value)) m_includeTubes = *b;
    } else if (key == QLatin1String("asConstruction")) {
        if (const auto* b = std::get_if<bool>(&value)) m_asConstruction = *b;
    } else if (key == QLatin1String("chordTolMm")) {
        m_chordTolMm = parseSketchNum(value, m_tolValid);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

std::vector<TopoDS_Shape> SketchIntersectionCurveTool::collectIntersectableShapes() const
{
    std::vector<TopoDS_Shape> out;
    if (!m_state) return out;
    if (m_includeSolids && m_state->partDocument) {
        for (const auto& body : m_state->partDocument->bodyRegistry().activeBodies()) {
            if (!body.shape.IsNull()) out.push_back(body.shape);
        }
    }
    if (m_includeTubes && m_state->externalShapesProvider) {
        for (const auto& s : m_state->externalShapesProvider()) {
            if (!s.IsNull()) out.push_back(s);
        }
    }
    return out;
}

ValidationSummary SketchIntersectionCurveTool::validate() const
{
    if (!activeSketch()) {
        return ValidationSummary::error(QStringLiteral("NO_SKETCH"), QStringLiteral("Enter Sketch 2D mode first."));
    }
    if (!m_tolValid || m_chordTolMm < 0.01) {
        return ValidationSummary::error(QStringLiteral("BAD_TOL"), QStringLiteral("Chord tolerance must be >= 0.01 mm."));
    }
    if (collectIntersectableShapes().empty()) {
        return ValidationSummary::error(QStringLiteral("NO_SHAPES"),
            QStringLiteral("No active 3D Solid Bodies or Tubes available to intersect."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchIntersectionCurveTool::commit()
{
    Model::Sketch* sk = activeSketch();
    if (!sk || !isReadyToPreview()) return nullptr;
    const auto shapes = collectIntersectableShapes();
    if (shapes.empty()) return nullptr;

    SketchSnapshot before = captureSketchSnapshot(*sk);
    size_t totalCreated = 0;
    for (const auto& shape : shapes) {
        const auto res = Model::SketchFastOps::intersect3DShapeWithSketchPlane(
            *sk, shape, m_asConstruction);
        totalCreated += res.createdEntityIds.size();
    }
    if (totalCreated == 0) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                QStringLiteral("EMPTY_ISECT"), QStringLiteral("Sketch plane does not intersect any enabled 3D solid or tube.")));
        }
        return nullptr;
    }
    SketchSnapshot after = captureSketchSnapshot(*sk);
    m_state->notifySketchModified(sk->id());
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, sk->id(), std::move(before), std::move(after),
        QStringLiteral("Intersection Curve (%1)").arg(totalCreated), true);
}

QString SketchIntersectionCurveTool::liveMetricText() const
{
    return QStringLiteral("%1 3D solid/tube shape(s) enabled for plane slice")
        .arg(collectIntersectableShapes().size());
}

DiagnosticSeverity SketchIntersectionCurveTool::liveMetricSeverity() const
{
    return collectIntersectableShapes().empty() ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
