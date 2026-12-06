// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchRelationOps.h
// Layer 2 contextual relation matrix, anti-twist Symmetric & manual constraint applier (0% VTK / QtWidgets / QtGui).
#pragma once

#include <QString>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

enum class SketchRelationKind {
    Horizontal,
    Vertical,
    Coincident,
    Midpoint,
    PointOnCurve,
    Parallel,
    Perpendicular,
    Tangent,
    Equal,
    Concentric,
    Collinear,
    Symmetric,
    Fix,
    ToggleConstruction
};

struct RelationOption {
    SketchRelationKind kind = SketchRelationKind::Coincident;
    QString id;
    QString glyph;
    QString label;
    QString tooltip;
    bool alreadyApplied = false;
};

struct RelationApplyResult {
    bool success = false;
    std::vector<int> createdConstraintIds;
    QString message;
};

class SketchRelationOps {
public:
    // Evaluate all geometrically valid manual relations for 1..3 selected sketch entities
    static std::vector<RelationOption> evaluateValidRelations(
        const Sketch& sketch,
        const std::vector<int>& selectedEntityIds);

    // Apply the chosen relation safely (guards degenerate axes/identical points & prevents 180-deg Symmetric twist)
    static RelationApplyResult applyRelation(
        Sketch& sketch,
        SketchRelationKind kind,
        const std::vector<int>& selectedEntityIds);
};

} // namespace TubeCAD::Model
