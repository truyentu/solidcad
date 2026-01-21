// libs/TubeCAD.Model/src/Sketch/Sketch.cpp
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>

#include <TopoDS_Wire.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Edge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <GC_MakeSegment.hxx>
#include <GC_MakeCircle.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pln.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Ax2.hxx>
#include <Geom_TrimmedCurve.hxx>

#include <Standard_Failure.hxx>

#include <unordered_map>
#include <unordered_set>

namespace TubeCAD::Model {

Sketch::Sketch(int id, const Geometry::Plane& plane)
    : m_id(id)
    , m_plane(plane)
    , m_solver(std::make_unique<Solver::SketchSolver>())
{
    m_name = QString("Sketch%1").arg(id);
}

Sketch::~Sketch() = default;

std::vector<int> Sketch::dependencies() const {
    // Sketch depends on its plane reference (if any)
    return {};
}

bool Sketch::recompute() {
    if (!m_isDirty) return true;

    bool result = solve();
    m_isDirty = false;
    return result;
}

bool Sketch::isValid() const {
    return m_errorMessage.isEmpty();
}

void Sketch::setPlane(const Geometry::Plane& plane) {
    m_plane = plane;
    m_isDirty = true;
}

// === Entity Creation ===

SketchPoint* Sketch::addPoint(double x, double y) {
    int entityId = m_nextEntityId++;
    auto point = std::make_unique<SketchPoint>(this, entityId, x, y);

    // Register with solver
    int solverId = m_solver->addPoint(x, y);
    point->setSolverEntityId(solverId);

    SketchPoint* ptr = point.get();
    m_entities.push_back(std::move(point));
    m_isDirty = true;
    return ptr;
}

SketchLine* Sketch::addLine(SketchPoint* start, SketchPoint* end) {
    int entityId = m_nextEntityId++;
    auto line = std::make_unique<SketchLine>(this, entityId, start, end);

    // Register with solver
    int solverId = m_solver->addLine(start->solverEntityId(), end->solverEntityId());
    line->setSolverEntityId(solverId);

    SketchLine* ptr = line.get();
    m_entities.push_back(std::move(line));
    m_isDirty = true;
    return ptr;
}

SketchLine* Sketch::addLine(double x1, double y1, double x2, double y2) {
    SketchPoint* p1 = addPoint(x1, y1);
    SketchPoint* p2 = addPoint(x2, y2);
    return addLine(p1, p2);
}

SketchCircle* Sketch::addCircle(SketchPoint* center, double radius) {
    int entityId = m_nextEntityId++;
    auto circle = std::make_unique<SketchCircle>(this, entityId, center, radius);

    // Register with solver
    int solverId = m_solver->addCircle(center->solverEntityId(), radius);
    circle->setSolverEntityId(solverId);

    SketchCircle* ptr = circle.get();
    m_entities.push_back(std::move(circle));
    m_isDirty = true;
    return ptr;
}

SketchCircle* Sketch::addCircle(double cx, double cy, double radius) {
    SketchPoint* center = addPoint(cx, cy);
    return addCircle(center, radius);
}

SketchArc* Sketch::addArc(SketchPoint* center, SketchPoint* start, SketchPoint* end) {
    int entityId = m_nextEntityId++;
    auto arc = std::make_unique<SketchArc>(this, entityId, center, start, end);

    // Register with solver
    int solverId = m_solver->addArc(center->solverEntityId(),
                                     start->solverEntityId(),
                                     end->solverEntityId());
    arc->setSolverEntityId(solverId);

    SketchArc* ptr = arc.get();
    m_entities.push_back(std::move(arc));
    m_isDirty = true;
    return ptr;
}

// === Entity Management ===

bool Sketch::removeEntity(int entityId) {
    for (auto it = m_entities.begin(); it != m_entities.end(); ++it) {
        if ((*it)->id() == entityId) {
            m_solver->removeEntity((*it)->id());
            m_entities.erase(it);
            m_isDirty = true;
            return true;
        }
    }
    return false;
}

ISketchEntity* Sketch::entity(int id) const {
    for (const auto& e : m_entities) {
        if (e->id() == id) return e.get();
    }
    return nullptr;
}

std::vector<ISketchEntity*> Sketch::entities() const {
    std::vector<ISketchEntity*> result;
    result.reserve(m_entities.size());
    for (const auto& e : m_entities) {
        result.push_back(e.get());
    }
    return result;
}

std::vector<SketchPoint*> Sketch::points() const {
    std::vector<SketchPoint*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Point) {
            result.push_back(static_cast<SketchPoint*>(e.get()));
        }
    }
    return result;
}

std::vector<SketchLine*> Sketch::lines() const {
    std::vector<SketchLine*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Line) {
            result.push_back(static_cast<SketchLine*>(e.get()));
        }
    }
    return result;
}

std::vector<SketchCircle*> Sketch::circles() const {
    std::vector<SketchCircle*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Circle) {
            result.push_back(static_cast<SketchCircle*>(e.get()));
        }
    }
    return result;
}

std::vector<SketchArc*> Sketch::arcs() const {
    std::vector<SketchArc*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Arc) {
            result.push_back(static_cast<SketchArc*>(e.get()));
        }
    }
    return result;
}

// === Constraints ===

int Sketch::addCoincidentConstraint(int entity1, int entity2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Coincident, entity1, entity2);
    return id;
}

int Sketch::addHorizontalConstraint(int lineId) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Horizontal, lineId);
    return id;
}

int Sketch::addVerticalConstraint(int lineId) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Vertical, lineId);
    return id;
}

int Sketch::addPerpendicularConstraint(int line1, int line2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Perpendicular, line1, line2);
    return id;
}

int Sketch::addParallelConstraint(int line1, int line2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Parallel, line1, line2);
    return id;
}

int Sketch::addEqualConstraint(int entity1, int entity2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Equal, entity1, entity2);
    return id;
}

int Sketch::addFixedConstraint(int pointId) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Fixed, pointId);
    return id;
}

int Sketch::addDistanceConstraint(int entity1, int entity2, double distance) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Distance, entity1, entity2, distance);
    return id;
}

int Sketch::addAngleConstraint(int line1, int line2, double angle) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Angle, line1, line2, angle);
    return id;
}

int Sketch::addRadiusConstraint(int circleOrArcId, double radius)
{
    if (!m_solver) return -1;

    auto* entity = this->entity(circleOrArcId);
    if (!entity) return -1;

    // Check entity type
    if (entity->type() != SketchEntityType::Circle &&
        entity->type() != SketchEntityType::Arc) {
        return -1;
    }

    // Get solver entity ID
    int solverEntityId = -1;
    if (entity->type() == SketchEntityType::Circle) {
        solverEntityId = static_cast<SketchCircle*>(entity)->solverEntityId();
    } else {
        solverEntityId = static_cast<SketchArc*>(entity)->solverEntityId();
    }

    if (solverEntityId < 0) return -1;

    int constraintId = m_solver->addConstraint(
        Solver::ConstraintType::Radius,
        solverEntityId,
        -1,
        radius
    );

    if (constraintId > 0) {
        entity->addConstraint(constraintId);
        m_isDirty = true;
    }

    return constraintId;
}

bool Sketch::removeConstraint(int constraintId) {
    m_solver->removeConstraint(constraintId);
    return true;
}

// === Solving ===

bool Sketch::solve() {
    auto result = m_solver->solve();

    if (!result.solved) {
        m_errorMessage = QString::fromStdString(result.message);
        return false;
    }

    // Update point positions from solver
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Point) {
            auto* point = static_cast<SketchPoint*>(e.get());
            auto pos = m_solver->getPoint(point->solverEntityId());
            point->setPosition(pos.x(), pos.y());
        }
    }

    m_errorMessage.clear();
    return true;
}

int Sketch::degreesOfFreedom() const {
    return m_solver->degreesOfFreedom();
}

bool Sketch::isClosed() const {
    // A sketch is closed if:
    // 1. It contains a circle (always closed), OR
    // 2. All line/arc endpoints are shared by exactly 2 curves

    // Check for standalone circles (always closed)
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Circle && !e->isConstruction()) {
            return true;
        }
    }

    // Build connectivity map for lines and arcs
    // Map: point ID -> count of curves using it as endpoint
    std::unordered_map<int, int> endpointCount;

    for (const auto& e : m_entities) {
        if (e->isConstruction()) continue;

        if (e->type() == SketchEntityType::Line) {
            auto* line = static_cast<SketchLine*>(e.get());
            endpointCount[line->startPoint()->id()]++;
            endpointCount[line->endPoint()->id()]++;
        } else if (e->type() == SketchEntityType::Arc) {
            auto* arc = static_cast<SketchArc*>(e.get());
            endpointCount[arc->startPoint()->id()]++;
            endpointCount[arc->endPoint()->id()]++;
        }
    }

    // If no curves, not closed
    if (endpointCount.empty()) {
        return false;
    }

    // Check all endpoints are used exactly twice
    for (const auto& [pointId, count] : endpointCount) {
        if (count != 2) {
            return false;
        }
    }

    return true;
}

std::vector<SketchPoint*> Sketch::openEndpoints() const {
    std::vector<SketchPoint*> result;

    // Build connectivity map
    std::unordered_map<int, int> endpointCount;
    std::unordered_map<int, SketchPoint*> pointMap;

    for (const auto& e : m_entities) {
        if (e->isConstruction()) continue;

        if (e->type() == SketchEntityType::Line) {
            auto* line = static_cast<SketchLine*>(e.get());
            endpointCount[line->startPoint()->id()]++;
            endpointCount[line->endPoint()->id()]++;
            pointMap[line->startPoint()->id()] = line->startPoint();
            pointMap[line->endPoint()->id()] = line->endPoint();
        } else if (e->type() == SketchEntityType::Arc) {
            auto* arc = static_cast<SketchArc*>(e.get());
            endpointCount[arc->startPoint()->id()]++;
            endpointCount[arc->endPoint()->id()]++;
            pointMap[arc->startPoint()->id()] = arc->startPoint();
            pointMap[arc->endPoint()->id()] = arc->endPoint();
        }
    }

    // Find endpoints used only once
    for (const auto& [pointId, count] : endpointCount) {
        if (count == 1) {
            result.push_back(pointMap[pointId]);
        }
    }

    return result;
}

TopoDS_Wire Sketch::toWire() const {
    BRepBuilderAPI_MakeWire wireBuilder;

    // Transform from sketch plane to 3D
    gp_Pnt origin(m_plane.origin().x(), m_plane.origin().y(), m_plane.origin().z());
    gp_Dir normal(m_plane.normal().x(), m_plane.normal().y(), m_plane.normal().z());

    // Process circles first (standalone closed wires)
    for (const auto& e : m_entities) {
        if (e->isConstruction()) continue;

        if (e->type() == SketchEntityType::Circle) {
            auto* circle = static_cast<SketchCircle*>(e.get());
            SketchPoint* center = circle->center();

            // Create circle in 3D space
            gp_Pnt centerPt(center->x(), center->y(), 0.0);
            gp_Ax2 axis(centerPt, gp_Dir(0, 0, 1));
            gp_Circ circ(axis, circle->radius());

            BRepBuilderAPI_MakeEdge edgeMaker(circ);
            if (edgeMaker.IsDone()) {
                wireBuilder.Add(edgeMaker.Edge());
            }
        }
    }

    // Process lines
    for (const auto& e : m_entities) {
        if (e->isConstruction()) continue;

        if (e->type() == SketchEntityType::Line) {
            auto* line = static_cast<SketchLine*>(e.get());
            gp_Pnt p1(line->startPoint()->x(), line->startPoint()->y(), 0.0);
            gp_Pnt p2(line->endPoint()->x(), line->endPoint()->y(), 0.0);

            if (p1.Distance(p2) > 1e-6) {
                BRepBuilderAPI_MakeEdge edgeMaker(p1, p2);
                if (edgeMaker.IsDone()) {
                    wireBuilder.Add(edgeMaker.Edge());
                }
            }
        }
    }

    // Process arcs
    for (const auto& e : m_entities) {
        if (e->isConstruction()) continue;

        if (e->type() == SketchEntityType::Arc) {
            auto* arc = static_cast<SketchArc*>(e.get());
            gp_Pnt centerPt(arc->center()->x(), arc->center()->y(), 0.0);
            gp_Pnt startPt(arc->startPoint()->x(), arc->startPoint()->y(), 0.0);
            gp_Pnt endPt(arc->endPoint()->x(), arc->endPoint()->y(), 0.0);

            double radius = arc->radius();
            if (radius > 1e-6 && startPt.Distance(endPt) > 1e-6) {
                gp_Ax2 axis(centerPt, gp_Dir(0, 0, 1));
                gp_Circ circ(axis, radius);

                GC_MakeArcOfCircle arcMaker(circ, startPt, endPt, true);
                if (arcMaker.IsDone()) {
                    BRepBuilderAPI_MakeEdge edgeMaker(arcMaker.Value());
                    if (edgeMaker.IsDone()) {
                        wireBuilder.Add(edgeMaker.Edge());
                    }
                }
            }
        }
    }

    if (wireBuilder.IsDone()) {
        return wireBuilder.Wire();
    }

    return TopoDS_Wire();
}

TopoDS_Face Sketch::toFace() const {
    if (!isClosed()) {
        return TopoDS_Face();
    }

    TopoDS_Wire wire = toWire();
    if (wire.IsNull()) {
        return TopoDS_Face();
    }

    try {
        // Create face using the sketch plane explicitly
        double nx = m_plane.normal().x();
        double ny = m_plane.normal().y();
        double nz = m_plane.normal().z();

        // Check if normal is valid (non-zero magnitude)
        double mag = std::sqrt(nx*nx + ny*ny + nz*nz);
        if (mag < 1e-10) {
            return TopoDS_Face();
        }

        gp_Pln gpPlane(
            gp_Pnt(m_plane.origin().x(), m_plane.origin().y(), m_plane.origin().z()),
            gp_Dir(nx, ny, nz)
        );

        BRepBuilderAPI_MakeFace faceMaker(gpPlane, wire, true);
        if (faceMaker.IsDone()) {
            return faceMaker.Face();
        }
    } catch (const Standard_Failure&) {
        // OCCT exception - return null face
    }

    return TopoDS_Face();
}

bool Sketch::hasSelfIntersections() const {
    // Basic implementation: check if any two lines intersect
    // (excluding at shared endpoints)
    auto lineList = lines();

    for (size_t i = 0; i < lineList.size(); ++i) {
        for (size_t j = i + 1; j < lineList.size(); ++j) {
            SketchLine* l1 = lineList[i];
            SketchLine* l2 = lineList[j];

            // Skip if lines share an endpoint
            if (l1->startPoint() == l2->startPoint() ||
                l1->startPoint() == l2->endPoint() ||
                l1->endPoint() == l2->startPoint() ||
                l1->endPoint() == l2->endPoint()) {
                continue;
            }

            // Check for intersection using parametric line intersection
            double x1 = l1->startPoint()->x(), y1 = l1->startPoint()->y();
            double x2 = l1->endPoint()->x(), y2 = l1->endPoint()->y();
            double x3 = l2->startPoint()->x(), y3 = l2->startPoint()->y();
            double x4 = l2->endPoint()->x(), y4 = l2->endPoint()->y();

            double denom = (x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4);
            if (std::abs(denom) < 1e-10) continue; // Parallel lines

            double t = ((x1 - x3) * (y3 - y4) - (y1 - y3) * (x3 - x4)) / denom;
            double u = -((x1 - x2) * (y1 - y3) - (y1 - y2) * (x1 - x3)) / denom;

            // Check if intersection is within both line segments
            if (t > 1e-6 && t < 1.0 - 1e-6 && u > 1e-6 && u < 1.0 - 1e-6) {
                return true;
            }
        }
    }

    return false;
}

} // namespace TubeCAD::Model
