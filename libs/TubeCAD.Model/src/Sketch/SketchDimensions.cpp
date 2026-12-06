// libs/TubeCAD.Model/src/Sketch/SketchDimensions.cpp
// Smart Dimension creation, lookup, editing, driven toggle, and removal for 2D Sketch (Layer 2, 0% VTK/QtGui).
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchSmartDimensionOps.h>

#include <cmath>

namespace TubeCAD::Model {

namespace {

double solverValueForDimension(const DimensionInfo& dim, double displayVal)
{
    const double absVal = std::abs(displayVal);
    switch (dim.type) {
        case DimensionType::Length:
        case DimensionType::Radius:
            return absVal;
        case DimensionType::Diameter:
            return 0.5 * absVal;
        case DimensionType::Diametral:
            return dim.constraintSign * 0.5 * absVal;
        case DimensionType::Angle:
            return dim.angleSupplementary ? -absVal : absVal;
        case DimensionType::HorizontalDistance:
        case DimensionType::VerticalDistance:
        case DimensionType::Distance:
            return dim.constraintSign * absVal;
    }
    return displayVal;
}

} // namespace

int Sketch::createConstraintForDimension(const DimensionInfo& dim, double value)
{
    const int flags = (dim.anchorMode1 & 0x3) | ((dim.anchorMode2 & 0x3) << 2);
    const double sVal = solverValueForDimension(dim, value);

    switch (dim.type) {
        case DimensionType::Length: {
            if (auto* line = dynamic_cast<SketchLine*>(entity(dim.entity1Id)); line && line->startPoint() && line->endPoint()) {
                return addDistanceConstraint(line->startPoint()->id(), line->endPoint()->id(), std::abs(value));
            }
            return -1;
        }
        case DimensionType::HorizontalDistance: {
            if (dim.entity2Id < 0) {
                if (auto* line = dynamic_cast<SketchLine*>(entity(dim.entity1Id)); line && line->startPoint() && line->endPoint()) {
                    return addHorizontalDistanceConstraint(line->startPoint()->id(), line->endPoint()->id(), sVal, 0);
                }
                return -1;
            }
            return addHorizontalDistanceConstraint(dim.entity1Id, dim.entity2Id, sVal, flags);
        }
        case DimensionType::VerticalDistance: {
            if (dim.entity2Id < 0) {
                if (auto* line = dynamic_cast<SketchLine*>(entity(dim.entity1Id)); line && line->startPoint() && line->endPoint()) {
                    return addVerticalDistanceConstraint(line->startPoint()->id(), line->endPoint()->id(), sVal, 0);
                }
                return -1;
            }
            return addVerticalDistanceConstraint(dim.entity1Id, dim.entity2Id, sVal, flags);
        }
        case DimensionType::Distance:
        case DimensionType::Diametral: {
            if (dim.entity2Id >= 0) {
                return recordConstraint(Solver::ConstraintType::Distance, dim.entity1Id, dim.entity2Id, sVal, -1, -1, flags);
            }
            if (auto* line = dynamic_cast<SketchLine*>(entity(dim.entity1Id)); line && line->startPoint() && line->endPoint()) {
                return addDistanceConstraint(line->startPoint()->id(), line->endPoint()->id(), std::abs(value));
            }
            return -1;
        }
        case DimensionType::Radius:
        case DimensionType::Diameter:
            return addRadiusConstraint(dim.entity1Id, sVal);
        case DimensionType::Angle:
            return addAngleConstraint(dim.entity1Id, dim.entity2Id, sVal);
    }
    return -1;
}

int Sketch::addConfiguredDimension(const DimensionInfo& spec)
{
    if (!std::isfinite(spec.value) || spec.value <= 1e-6) return -1;
    if (!entity(spec.entity1Id)) return -1;
    if (spec.entity2Id >= 0 && !entity(spec.entity2Id)) return -1;

    DimensionInfo dim = spec;
    dim.id = m_nextDimensionId++;
    dim.constraintSign = (dim.constraintSign < 0.0) ? -1.0 : 1.0;

    if (dim.isDriven) {
        dim.constraintId = -1;
    } else {
        dim.constraintId = createConstraintForDimension(dim, dim.value);
        if (dim.constraintId < 0) return -1;
    }

    m_dimensions.push_back(dim);
    m_isDirty = true;
    return dim.id;
}

bool Sketch::setDimensionDriven(int dimId, bool driven)
{
    DimensionInfo* dim = dimension(dimId);
    if (!dim) return false;
    if (dim->isDriven == driven) return true;

    if (driven) {
        if (dim->constraintId >= 0) {
            removeConstraint(dim->constraintId);
            dim->constraintId = -1;
        }
        dim->isDriven = true;
        m_isDirty = true;
        return true;
    }

    const int cid = createConstraintForDimension(*dim, dim->value);
    if (cid < 0) return false;
    dim->constraintId = cid;
    dim->isDriven = false;
    m_isDirty = true;
    return true;
}

int Sketch::addSmartDimension(int entityId, double value)
{
    auto* ent = entity(entityId);
    if (!ent || !std::isfinite(value) || value <= 1e-6) return -1;
    DimensionInfo dim;
    dim.entity1Id = entityId;
    dim.entity2Id = -1;
    dim.value = value;

    switch (ent->type()) {
        case SketchEntityType::Line: {
            dim.type = DimensionType::Length;
            auto* line = static_cast<SketchLine*>(ent);
            dim.displayX = 0.5 * (line->startPoint()->x() + line->endPoint()->x());
            dim.displayY = 0.5 * (line->startPoint()->y() + line->endPoint()->y()) + dim.offsetDistance;
            break;
        }
        case SketchEntityType::Circle: {
            dim.type = DimensionType::Radius;
            auto* circle = static_cast<SketchCircle*>(ent);
            dim.displayX = circle->center()->x() + value * 0.7;
            dim.displayY = circle->center()->y() + value * 0.7;
            break;
        }
        case SketchEntityType::Arc: {
            dim.type = DimensionType::Radius;
            auto* arc = static_cast<SketchArc*>(ent);
            dim.displayX = arc->center()->x() + value * 0.7;
            dim.displayY = arc->center()->y() + value * 0.7;
            break;
        }
        default:
            return -1;
    }
    return addConfiguredDimension(dim);
}

int Sketch::addDiameterDimension(int circleEntityId, double diameter)
{
    if (!std::isfinite(diameter) || diameter <= 1e-6) return -1;
    auto* ent = entity(circleEntityId);
    if (!ent || ent->type() != SketchEntityType::Circle) return -1;

    auto* circle = static_cast<SketchCircle*>(ent);
    const double radius = 0.5 * diameter;
    const double diag = 0.7071067811865475 * (radius + 14.0);

    DimensionInfo dim;
    dim.type = DimensionType::Diameter;
    dim.entity1Id = circleEntityId;
    dim.entity2Id = -1;
    dim.value = diameter;
    dim.displayX = circle->center()->x() + diag;
    dim.displayY = circle->center()->y() + diag;
    dim.offsetDistance = 0.0;
    return addConfiguredDimension(dim);
}

int Sketch::addSmartDimension(int entity1Id, int entity2Id, double value)
{
    auto* ent1 = entity(entity1Id);
    auto* ent2 = entity(entity2Id);
    if (!ent1 || !ent2 || !std::isfinite(value) || value <= 1e-6) return -1;

    DimensionInfo dim;
    dim.entity1Id = entity1Id;
    dim.entity2Id = entity2Id;
    dim.value = value;

    const bool isPoint1 = (ent1->type() == SketchEntityType::Point);
    const bool isPoint2 = (ent2->type() == SketchEntityType::Point);
    const bool isLine1 = (ent1->type() == SketchEntityType::Line);
    const bool isLine2 = (ent2->type() == SketchEntityType::Line);

    if (isPoint1 && isPoint2) {
        dim.type = DimensionType::Distance;
        auto* p1 = static_cast<SketchPoint*>(ent1);
        auto* p2 = static_cast<SketchPoint*>(ent2);
        dim.displayX = 0.5 * (p1->x() + p2->x());
        dim.displayY = 0.5 * (p1->y() + p2->y()) + dim.offsetDistance;
    } else if (isLine1 && isLine2) {
        dim.type = DimensionType::Angle;
        auto* line1 = static_cast<SketchLine*>(ent1);
        dim.displayX = line1->startPoint()->x();
        dim.displayY = line1->startPoint()->y() + dim.offsetDistance;
    } else {
        dim.type = DimensionType::Distance;
        auto* pt = isPoint1 ? static_cast<SketchPoint*>(ent1)
                            : (isPoint2 ? static_cast<SketchPoint*>(ent2) : nullptr);
        auto* ln = isLine1 ? static_cast<SketchLine*>(ent1)
                           : (isLine2 ? static_cast<SketchLine*>(ent2) : nullptr);
        if (pt && ln && ln->startPoint() && ln->endPoint()) {
            const double sd = SketchSmartDimensionOps::signedPointLineDistance(
                pt->x(), pt->y(), ln->startPoint()->x(), ln->startPoint()->y(),
                ln->endPoint()->x(), ln->endPoint()->y());
            if (std::abs(sd) > 1e-6) dim.constraintSign = (sd < 0.0) ? -1.0 : 1.0;
        }
        if (pt) {
            dim.displayX = pt->x();
            dim.displayY = pt->y() + dim.offsetDistance;
        }
    }
    return addConfiguredDimension(dim);
}

DimensionInfo* Sketch::dimension(int dimId)
{
    for (auto& dim : m_dimensions) {
        if (dim.id == dimId) return &dim;
    }
    return nullptr;
}

const DimensionInfo* Sketch::dimension(int dimId) const
{
    for (const auto& dim : m_dimensions) {
        if (dim.id == dimId) return &dim;
    }
    return nullptr;
}

bool Sketch::updateDimensionValue(int dimId, double newValue)
{
    DimensionInfo* dim = dimension(dimId);
    if (!dim || !std::isfinite(newValue) || newValue <= 1e-6) return false;

    if (dim->isDriven) {
        dim->value = newValue;
        return true;
    }

    const double constraintVal = solverValueForDimension(*dim, newValue);
    if (!updateConstraintValue(dim->constraintId, constraintVal)) {
        if (dim->constraintId >= 0) removeConstraint(dim->constraintId);
        const int newConstraintId = createConstraintForDimension(*dim, newValue);
        if (newConstraintId < 0) return false;
        dim->constraintId = newConstraintId;
    }

    dim->value = newValue;
    m_isDirty = true;
    return solve();
}

void Sketch::setDimensionDisplayPos(int dimId, double x, double y)
{
    if (DimensionInfo* dim = dimension(dimId)) {
        dim->displayX = x;
        dim->displayY = y;
    }
}

bool Sketch::removeDimension(int dimId)
{
    for (auto it = m_dimensions.begin(); it != m_dimensions.end(); ++it) {
        if (it->id != dimId) continue;
        if (it->constraintId >= 0) removeConstraint(it->constraintId);
        m_dimensions.erase(it);
        m_isDirty = true;
        return true;
    }
    return false;
}

} // namespace TubeCAD::Model
