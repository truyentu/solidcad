// libs/TubeCAD.Solver/src/Sketch/SketchSolverSystemBuilder.cpp
// Builds deterministic SolveSpace parameter/entity/constraint arrays + 1st-hop handle reverse map.
#include "SketchSolverImpl.h"

#include <algorithm>
#include <cmath>

namespace TubeCAD::Solver {

void SketchSolver::Impl::recomputeHeuristicDof()
{
    int d = 0;
    for (const auto& [id, e] : entities) {
        (void)id;
        if (e.type == EntityType::Point) d += 2;
        else if (e.type == EntityType::Circle) d += 1;
        else if (e.type == EntityType::Arc) d -= 1;
    }
    for (const auto& [id, c] : constraints) {
        (void)id;
        if (c.type == ConstraintType::Fixed || c.type == ConstraintType::Coincident ||
            c.type == ConstraintType::Symmetric || c.type == ConstraintType::Collinear ||
            c.type == ConstraintType::Concentric) {
            d -= 2;
        } else if (c.type == ConstraintType::PointOnLine) {
            d -= (std::abs(c.value - 0.5) < 1e-6) ? 2 : 1;
        } else {
            d -= 1;
        }
    }
    dof = std::max(0, d);
}

bool SketchSolver::Impl::arePointsJoined(int ptA, int ptB) const
{
    if (ptA < 0 || ptB < 0) return false;
    if (ptA == ptB) return true;
    for (const auto& [cid, c] : constraints) {
        (void)cid;
        if (!c.hasRawSlvsType && c.type == ConstraintType::Coincident &&
            ((c.entity1 == ptA && c.entity2 == ptB) || (c.entity1 == ptB && c.entity2 == ptA))) {
            return true;
        }
    }
    return false;
}

bool SketchSolver::Impl::areLinesConstrainedParallel(int lineA, int lineB, int excludeConstraintId) const
{
    if (lineA < 0 || lineB < 0) return false;
    if (lineA == lineB) return true;
    bool aHoriz = false, bHoriz = false, aVert = false, bVert = false;
    for (const auto& [cid, c] : constraints) {
        if (cid == excludeConstraintId || c.hasRawSlvsType) continue;
        if ((c.type == ConstraintType::Parallel || c.type == ConstraintType::Collinear) &&
            ((c.entity1 == lineA && c.entity2 == lineB) || (c.entity1 == lineB && c.entity2 == lineA))) {
            return true;
        }
        if (c.type == ConstraintType::Horizontal) {
            if (c.entity1 == lineA) aHoriz = true;
            if (c.entity1 == lineB) bHoriz = true;
        } else if (c.type == ConstraintType::Vertical) {
            if (c.entity1 == lineA) aVert = true;
            if (c.entity1 == lineB) bVert = true;
        }
    }
    return (aHoriz && bHoriz) || (aVert && bVert);
}

bool SketchSolver::Impl::hasNonFiniteState() const
{
    for (const auto& [id, e] : entities) {
        (void)id;
        if (!std::isfinite(e.x) || !std::isfinite(e.y) || !std::isfinite(e.radius)) return true;
    }
    for (const auto& [id, c] : constraints) {
        (void)id;
        if (!std::isfinite(c.value)) return true;
    }
    return false;
}

#ifdef TUBECAD_HAS_SOLVESPACE
BuiltSlvsSystem SketchSolver::Impl::buildDeterministicSlvsSystem(int excludedSolverConstraintId) const
{
    const auto& impl = *this;
    BuiltSlvsSystem out;
    out.params.reserve(impl.entities.size() * 2 + 16);
    out.entities.reserve(impl.entities.size() * 2 + 8);
    out.constraints.reserve(impl.constraints.size() * 3 + 4);
    out.mappedEntities.reserve(impl.entities.size());
    out.handleToSolverConstraintId.reserve(impl.constraints.size() * 3 + 4);

    SlvsBuilderCursor cur{out, impl};
    auto pushParam = [&](Slvs_hGroup grp, double val) -> Slvs_hParam { return cur.pushParam(grp, val); };
    auto pushConstraint = [&](int ctype, Slvs_hEntity wrkpl, double valA,
                              Slvs_hEntity ptA, Slvs_hEntity ptB,
                              Slvs_hEntity entA, Slvs_hEntity entB,
                              int other = 0, int other2 = 0) {
        cur.pushConstraint(ctype, wrkpl, valA, ptA, ptB, entA, entB, other, other2);
    };

    double qw = 1.0, qx = 0.0, qy = 0.0, qz = 0.0;
    Slvs_MakeQuaternion(1.0, 0.0, 0.0, 0.0, 1.0, 0.0, &qw, &qx, &qy, &qz);
    const Slvs_hParam ox = pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 0.0);
    const Slvs_hParam oy = pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 0.0);
    const Slvs_hParam oz = pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 0.0);
    const Slvs_Entity origin3d = Slvs_MakePoint3d(cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, ox, oy, oz);
    out.entities.push_back(origin3d);

    const Slvs_hParam pw = pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, qw);
    const Slvs_hParam px = pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, qx);
    const Slvs_hParam py = pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, qy);
    const Slvs_hParam pz = pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, qz);
    const Slvs_Entity normal3d = Slvs_MakeNormal3d(cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, pw, px, py, pz);
    out.entities.push_back(normal3d);

    const Slvs_Entity workplane = Slvs_MakeWorkplane(
        cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, origin3d.h, normal3d.h);
    out.entities.push_back(workplane);
    cur.workplane = workplane;

    // Fixed unit U and V axis segments in WORKPLANE_GROUP_ID = 1 (0 extra DOF in GROUP_ID = 2)
    const Slvs_Entity wpO2d = Slvs_MakePoint2d(
        cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, workplane.h,
        pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 0.0),
        pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 0.0));
    const Slvs_Entity wpU2d = Slvs_MakePoint2d(
        cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, workplane.h,
        pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 1.0),
        pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 0.0));
    const Slvs_Entity wpV2d = Slvs_MakePoint2d(
        cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, workplane.h,
        pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 0.0),
        pushParam(SketchSolver::Impl::WORKPLANE_GROUP_ID, 1.0));
    // Note: SolveSpace LINE_SEGMENT::VectorGetExprs() returns point[0] - point[1],
    // so (1,0)->(0,0) yields (+1,0,0) and (0,1)->(0,0) yields (0,+1,0).
    cur.uAxisSeg = Slvs_MakeLineSegment(
        cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, workplane.h, wpU2d.h, wpO2d.h);
    cur.vAxisSeg = Slvs_MakeLineSegment(
        cur.nextEntityH++, SketchSolver::Impl::WORKPLANE_GROUP_ID, workplane.h, wpV2d.h, wpO2d.h);
    out.entities.push_back(wpO2d);
    out.entities.push_back(wpU2d);
    out.entities.push_back(wpV2d);
    out.entities.push_back(cur.uAxisSeg);
    out.entities.push_back(cur.vAxisSeg);

    std::vector<int> sortedEntityIds;
    sortedEntityIds.reserve(impl.entities.size());
    for (const auto& [id, _] : impl.entities) sortedEntityIds.push_back(id);
    std::sort(sortedEntityIds.begin(), sortedEntityIds.end());

    for (int id : sortedEntityIds) {
        const EntityData& data = impl.entities.at(id);
        if (data.type != EntityType::Point) continue;
        MappedSlvsEntity m;
        m.uParam = pushParam(SketchSolver::Impl::GROUP_ID, data.x);
        m.vParam = pushParam(SketchSolver::Impl::GROUP_ID, data.y);
        m.ent = Slvs_MakePoint2d(cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, m.uParam, m.vParam);
        out.entities.push_back(m.ent);
        out.mappedEntities[id] = m;
    }

    for (int id : sortedEntityIds) {
        const EntityData& data = impl.entities.at(id);
        if (data.type == EntityType::Line) {
            auto it1 = out.mappedEntities.find(data.ref1);
            auto it2 = out.mappedEntities.find(data.ref2);
            if (it1 != out.mappedEntities.end() && it2 != out.mappedEntities.end()) {
                MappedSlvsEntity m;
                m.ent = Slvs_MakeLineSegment(
                    cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, it1->second.ent.h, it2->second.ent.h);
                out.entities.push_back(m.ent);
                out.mappedEntities[id] = m;
            }
        } else if (data.type == EntityType::Circle) {
            auto itC = out.mappedEntities.find(data.ref1);
            if (itC != out.mappedEntities.end()) {
                MappedSlvsEntity m;
                m.rParam = pushParam(SketchSolver::Impl::GROUP_ID, std::max(1e-4, data.radius));
                const Slvs_Entity distE = Slvs_MakeDistance(
                    cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, m.rParam);
                out.entities.push_back(distE);
                m.ent = Slvs_MakeCircle(
                    cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, itC->second.ent.h, normal3d.h, distE.h);
                out.entities.push_back(m.ent);
                out.mappedEntities[id] = m;
            }
        } else if (data.type == EntityType::Arc) {
            auto itC = out.mappedEntities.find(data.ref1);
            auto itS = out.mappedEntities.find(data.ref2);
            auto itE = out.mappedEntities.find(data.ref3);
            if (itC != out.mappedEntities.end() && itS != out.mappedEntities.end() && itE != out.mappedEntities.end()) {
                MappedSlvsEntity m;
                m.ent = Slvs_MakeArcOfCircle(
                    cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, normal3d.h,
                    itC->second.ent.h, itS->second.ent.h, itE->second.ent.h);
                out.entities.push_back(m.ent);
                out.mappedEntities[id] = m;
            }
        }
    }

    const auto isRoundType = [](EntityType t) { return t == EntityType::Circle || t == EntityType::Arc; };
    const auto geomRadiusOf = [&](const EntityData& d) -> double { return cur.geomRadiusOf(d); };

    std::vector<int> sortedConstraintIds;
    sortedConstraintIds.reserve(impl.constraints.size());
    for (const auto& [cid, _] : impl.constraints) sortedConstraintIds.push_back(cid);
    std::sort(sortedConstraintIds.begin(), sortedConstraintIds.end());

    for (int cid : sortedConstraintIds) {
        if (cid == excludedSolverConstraintId) continue;
        cur.activeSolverCid = cid;
        const ConstraintData& cdata = impl.constraints.at(cid);
        auto itD1 = impl.entities.find(cdata.entity1), itD2 = impl.entities.find(cdata.entity2);
        auto itD3 = impl.entities.find(cdata.entity3);
        auto itM1 = out.mappedEntities.find(cdata.entity1), itM2 = out.mappedEntities.find(cdata.entity2);
        auto itM3 = out.mappedEntities.find(cdata.entity3);
        const EntityData* d1 = (itD1 != impl.entities.end()) ? &itD1->second : nullptr;
        const EntityData* d2 = (itD2 != impl.entities.end()) ? &itD2->second : nullptr;
        const EntityData* d3 = (itD3 != impl.entities.end()) ? &itD3->second : nullptr;
        const Slvs_Entity e1 = (itM1 != out.mappedEntities.end()) ? itM1->second.ent : Slvs_Entity{};
        const Slvs_Entity e2 = (itM2 != out.mappedEntities.end()) ? itM2->second.ent : Slvs_Entity{};
        const Slvs_Entity e3 = (itM3 != out.mappedEntities.end()) ? itM3->second.ent : Slvs_Entity{};

        if (cdata.hasRawSlvsType) {
            pushConstraint(cdata.rawSlvsType, workplane.h, cdata.value, e1.h, e2.h, 0, 0);
            continue;
        }

        switch (cdata.type) {
            case ConstraintType::Coincident:
                if (!d1 || !d2 || !e1.h || !e2.h) break;
                if (d1->type == EntityType::Point && d2->type == EntityType::Point)
                    pushConstraint(SLVS_C_POINTS_COINCIDENT, workplane.h, 0.0, e1.h, e2.h, 0, 0);
                else if (d1->type == EntityType::Point && d2->type == EntityType::Line)
                    pushConstraint(SLVS_C_PT_LINE_DISTANCE, workplane.h, 0.0, e1.h, 0, e2.h, 0);
                else if (d2->type == EntityType::Point && d1->type == EntityType::Line)
                    pushConstraint(SLVS_C_PT_LINE_DISTANCE, workplane.h, 0.0, e2.h, 0, e1.h, 0);
                else if (d1->type == EntityType::Point && isRoundType(d2->type))
                    pushConstraint(SLVS_C_PT_ON_CIRCLE, workplane.h, 0.0, e1.h, 0, e2.h, 0);
                else if (d2->type == EntityType::Point && isRoundType(d1->type))
                    pushConstraint(SLVS_C_PT_ON_CIRCLE, workplane.h, 0.0, e2.h, 0, e1.h, 0);
                break;

            case ConstraintType::Horizontal:
            case ConstraintType::Vertical: {
                const int ctype = (cdata.type == ConstraintType::Horizontal) ? SLVS_C_HORIZONTAL : SLVS_C_VERTICAL;
                if (d1 && e1.h && d1->type == EntityType::Line) pushConstraint(ctype, workplane.h, 0.0, 0, 0, e1.h, 0);
                else if (d1 && d2 && e1.h && e2.h && d1->type == EntityType::Point && d2->type == EntityType::Point)
                    pushConstraint(ctype, workplane.h, 0.0, e1.h, e2.h, 0, 0);
                break;
            }
            case ConstraintType::Distance:
            case ConstraintType::HorizontalDistance:
            case ConstraintType::VerticalDistance:
                emitExtendedDistanceConstraint(cur, cdata);
                break;

            case ConstraintType::Symmetric: {
                if (!d1 || !d2 || !d3 || !e1.h || !e2.h || !e3.h) break;
                if (d1->type == EntityType::Point && d2->type == EntityType::Point &&
                    d3->type == EntityType::Line && cdata.entity1 != cdata.entity2) {
                    auto itA = impl.entities.find(d3->ref1), itB = impl.entities.find(d3->ref2);
                    if (itA != impl.entities.end() && itB != impl.entities.end() &&
                        std::hypot(itB->second.x - itA->second.x, itB->second.y - itA->second.y) > 1e-4) {
                        pushConstraint(SLVS_C_SYMMETRIC_LINE, workplane.h, 0.0, e1.h, e2.h, e3.h, 0);
                    }
                }
                break;
            }
            case ConstraintType::Collinear: {
                if (!d1 || !d2 || !e1.h || !e2.h || cdata.entity1 == cdata.entity2) break;
                if (d1->type == EntityType::Line && d2->type == EntityType::Line) {
                    if (!impl.areLinesConstrainedParallel(cdata.entity1, cdata.entity2, cid)) {
                        pushConstraint(SLVS_C_PARALLEL, workplane.h, 0.0, 0, 0, e1.h, e2.h);
                    }
                    auto itS1 = out.mappedEntities.find(d1->ref1);
                    if (itS1 != out.mappedEntities.end()) {
                        pushConstraint(SLVS_C_PT_LINE_DISTANCE, workplane.h, 0.0, itS1->second.ent.h, 0, e2.h, 0);
                    }
                }
                break;
            }
            case ConstraintType::Concentric: {
                if (!d1 || !d2 || !e1.h || !e2.h) break;
                const Slvs_hEntity c1H = isRoundType(d1->type)
                    ? (out.mappedEntities.count(d1->ref1) ? out.mappedEntities.at(d1->ref1).ent.h : 0)
                    : (d1->type == EntityType::Point ? e1.h : 0);
                const Slvs_hEntity c2H = isRoundType(d2->type)
                    ? (out.mappedEntities.count(d2->ref1) ? out.mappedEntities.at(d2->ref1).ent.h : 0)
                    : (d2->type == EntityType::Point ? e2.h : 0);
                if (c1H && c2H && c1H != c2H) {
                    pushConstraint(SLVS_C_POINTS_COINCIDENT, workplane.h, 0.0, c1H, c2H, 0, 0);
                }
                break;
            }

            case ConstraintType::Parallel:
                if (d1 && d2 && e1.h && e2.h && d1->type == EntityType::Line && d2->type == EntityType::Line)
                    pushConstraint(SLVS_C_PARALLEL, workplane.h, 0.0, 0, 0, e1.h, e2.h);
                break;

            case ConstraintType::Perpendicular:
                if (d1 && d2 && e1.h && e2.h && d1->type == EntityType::Line && d2->type == EntityType::Line)
                    pushConstraint(SLVS_C_PERPENDICULAR, workplane.h, 0.0, 0, 0, e1.h, e2.h, 0);
                break;

            case ConstraintType::Equal:
                if (!d1 || !d2 || !e1.h || !e2.h) break;
                if (d1->type == EntityType::Line && d2->type == EntityType::Line)
                    pushConstraint(SLVS_C_EQUAL_LENGTH_LINES, workplane.h, 0.0, 0, 0, e1.h, e2.h);
                else if (isRoundType(d1->type) && isRoundType(d2->type))
                    pushConstraint(SLVS_C_EQUAL_RADIUS, workplane.h, 0.0, 0, 0, e1.h, e2.h);
                else if (d1->type == EntityType::Line && d2->type == EntityType::Arc)
                    pushConstraint(SLVS_C_EQUAL_LINE_ARC_LEN, workplane.h, 0.0, 0, 0, e1.h, e2.h);
                else if (d2->type == EntityType::Line && d1->type == EntityType::Arc)
                    pushConstraint(SLVS_C_EQUAL_LINE_ARC_LEN, workplane.h, 0.0, 0, 0, e2.h, e1.h);
                else if ((d1->type == EntityType::Line && d2->type == EntityType::Circle) ||
                         (d2->type == EntityType::Line && d1->type == EntityType::Circle)) {
                    const EntityData* crD = (d1->type == EntityType::Circle) ? d1 : d2;
                    const Slvs_hEntity lnH = (d1->type == EntityType::Line) ? e1.h : e2.h;
                    const Slvs_hEntity crH = (d1->type == EntityType::Circle) ? e1.h : e2.h;
                    auto itCC = impl.entities.find(crD->ref1);
                    auto itMC = out.mappedEntities.find(crD->ref1);
                    if (itCC != impl.entities.end() && itMC != out.mappedEntities.end()) {
                        const Slvs_Entity ptR = Slvs_MakePoint2d(
                            cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h,
                            pushParam(SketchSolver::Impl::GROUP_ID, itCC->second.x + geomRadiusOf(*crD)),
                            pushParam(SketchSolver::Impl::GROUP_ID, itCC->second.y));
                        out.entities.push_back(ptR);
                        const Slvs_Entity segR = Slvs_MakeLineSegment(
                            cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, itMC->second.ent.h, ptR.h);
                        out.entities.push_back(segR);
                        pushConstraint(SLVS_C_PT_ON_CIRCLE, workplane.h, 0.0, ptR.h, 0, crH, 0);
                        pushConstraint(SLVS_C_HORIZONTAL, workplane.h, 0.0, 0, 0, segR.h, 0);
                        pushConstraint(SLVS_C_EQUAL_LENGTH_LINES, workplane.h, 0.0, 0, 0, segR.h, lnH);
                    }
                }
                break;

            case ConstraintType::Fixed:
                if (d1 && e1.h && d1->type == EntityType::Point)
                    pushConstraint(SLVS_C_WHERE_DRAGGED, workplane.h, 0.0, e1.h, 0, 0, 0);
                break;

            case ConstraintType::Radius:
            case ConstraintType::Diameter:
                if (d1 && e1.h && isRoundType(d1->type)) {
                    const double diam = (cdata.type == ConstraintType::Radius) ? (cdata.value * 2.0) : cdata.value;
                    pushConstraint(SLVS_C_DIAMETER, SLVS_FREE_IN_3D, diam, 0, 0, e1.h, 0);
                }
                break;

            case ConstraintType::Angle:
                if (d1 && d2 && e1.h && e2.h && d1->type == EntityType::Line && d2->type == EntityType::Line)
                    pushConstraint(SLVS_C_ANGLE, workplane.h, std::abs(cdata.value), 0, 0, e1.h, e2.h, (cdata.value < 0.0) ? 1 : 0);
                break;

            case ConstraintType::PointOnLine: {
                if (!d1 || !d2 || !e1.h || !e2.h) break;
                const Slvs_hEntity ptH = (d1->type == EntityType::Point) ? e1.h : ((d2->type == EntityType::Point) ? e2.h : 0);
                const Slvs_hEntity lnH = (d1->type == EntityType::Line) ? e1.h : ((d2->type == EntityType::Line) ? e2.h : 0);
                if (ptH && lnH) {
                    const int ct = (std::abs(cdata.value - 0.5) < 1e-6) ? SLVS_C_AT_MIDPOINT : SLVS_C_PT_LINE_DISTANCE;
                    pushConstraint(ct, workplane.h, 0.0, ptH, 0, lnH, 0);
                }
                break;
            }
            case ConstraintType::PointOnCircle: {
                if (!d1 || !d2 || !e1.h || !e2.h) break;
                const Slvs_hEntity ptH = (d1->type == EntityType::Point) ? e1.h : ((d2->type == EntityType::Point) ? e2.h : 0);
                const Slvs_hEntity crH = isRoundType(d1->type) ? e1.h : (isRoundType(d2->type) ? e2.h : 0);
                if (ptH && crH) pushConstraint(SLVS_C_PT_ON_CIRCLE, workplane.h, 0.0, ptH, 0, crH, 0);
                break;
            }
            case ConstraintType::Tangent: {
                if (!d1 || !d2 || !e1.h || !e2.h) break;
                if ((d1->type == EntityType::Line && isRoundType(d2->type)) ||
                    (d2->type == EntityType::Line && isRoundType(d1->type))) {
                    const EntityData* lnD = (d1->type == EntityType::Line) ? d1 : d2;
                    const EntityData* crD = (d1->type == EntityType::Line) ? d2 : d1;
                    const Slvs_hEntity lnH = (d1->type == EntityType::Line) ? e1.h : e2.h;
                    const Slvs_hEntity crH = (d1->type == EntityType::Line) ? e2.h : e1.h;
                    const bool startJoined = (crD->type == EntityType::Arc) &&
                        (impl.arePointsJoined(lnD->ref1, crD->ref2) || impl.arePointsJoined(lnD->ref2, crD->ref2));
                    const bool endJoined = (crD->type == EntityType::Arc) &&
                        (impl.arePointsJoined(lnD->ref1, crD->ref3) || impl.arePointsJoined(lnD->ref2, crD->ref3));
                    if (startJoined || endJoined) {
                        pushConstraint(SLVS_C_ARC_LINE_TANGENT, workplane.h, 0.0, 0, 0, crH, lnH, endJoined ? 1 : 0);
                    } else {
                        auto itLA = impl.entities.find(lnD->ref1), itLB = impl.entities.find(lnD->ref2);
                        auto itCC = impl.entities.find(crD->ref1);
                        auto itMC = out.mappedEntities.find(crD->ref1);
                        if (itLA != impl.entities.end() && itLB != impl.entities.end() &&
                            itCC != impl.entities.end() && itMC != out.mappedEntities.end()) {
                            const double R = geomRadiusOf(*crD);
                            const double dx = itLB->second.x - itLA->second.x, dy = itLB->second.y - itLA->second.y;
                            const double len2 = dx * dx + dy * dy;
                            const double t = (len2 > 1e-12)
                                ? (((itCC->second.x - itLA->second.x) * dx + (itCC->second.y - itLA->second.y) * dy) / len2)
                                : 0.0;
                            const double rx = (itLA->second.x + t * dx) - itCC->second.x;
                            const double ry = (itLA->second.y + t * dy) - itCC->second.y;
                            const double rLen = std::hypot(rx, ry);
                            double ux = 0.0, uy = 1.0;
                            if (rLen > 1e-6) { ux = rx / rLen; uy = ry / rLen; }
                            else if (len2 > 1e-12) { const double l = std::sqrt(len2); ux = -dy / l; uy = dx / l; }
                            const Slvs_Entity ptT = Slvs_MakePoint2d(
                                cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h,
                                pushParam(SketchSolver::Impl::GROUP_ID, itCC->second.x + ux * R),
                                pushParam(SketchSolver::Impl::GROUP_ID, itCC->second.y + uy * R));
                            out.entities.push_back(ptT);
                            const Slvs_Entity segR = Slvs_MakeLineSegment(
                                cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, itMC->second.ent.h, ptT.h);
                            out.entities.push_back(segR);
                            pushConstraint(SLVS_C_PT_ON_CIRCLE, workplane.h, 0.0, ptT.h, 0, crH, 0);
                            pushConstraint(SLVS_C_PERPENDICULAR, workplane.h, 0.0, 0, 0, segR.h, lnH, 0);
                            pushConstraint(SLVS_C_PT_LINE_DISTANCE, workplane.h, 0.0, ptT.h, 0, lnH, 0);
                        }
                    }
                } else if (isRoundType(d1->type) && isRoundType(d2->type) && d1->ref1 != d2->ref1) {
                    int arcO1 = -1, arcO2 = -1;
                    if (d1->type == EntityType::Arc && d2->type == EntityType::Arc) {
                        if (impl.arePointsJoined(d1->ref2, d2->ref2))      { arcO1 = 0; arcO2 = 0; }
                        else if (impl.arePointsJoined(d1->ref2, d2->ref3)) { arcO1 = 0; arcO2 = 1; }
                        else if (impl.arePointsJoined(d1->ref3, d2->ref2)) { arcO1 = 1; arcO2 = 0; }
                        else if (impl.arePointsJoined(d1->ref3, d2->ref3)) { arcO1 = 1; arcO2 = 1; }
                    }
                    if (arcO1 >= 0 && arcO2 >= 0) {
                        pushConstraint(SLVS_C_CURVE_CURVE_TANGENT, workplane.h, 0.0, 0, 0, e1.h, e2.h, arcO1, arcO2);
                    } else {
                        auto itC1 = impl.entities.find(d1->ref1), itC2 = impl.entities.find(d2->ref1);
                        auto itMC1 = out.mappedEntities.find(d1->ref1), itMC2 = out.mappedEntities.find(d2->ref1);
                        if (itC1 != impl.entities.end() && itC2 != impl.entities.end() &&
                            itMC1 != out.mappedEntities.end() && itMC2 != out.mappedEntities.end()) {
                            const double r1 = geomRadiusOf(*d1), r2 = geomRadiusOf(*d2);
                            const double dx = itC2->second.x - itC1->second.x, dy = itC2->second.y - itC1->second.y;
                            const double cd = std::hypot(dx, dy);
                            double ux = (cd > 1e-6) ? (dx / cd) : 1.0, uy = (cd > 1e-6) ? (dy / cd) : 0.0;
                            if (cd < std::max(r1, r2) * 0.92 && r1 < r2) { ux = -ux; uy = -uy; }
                            const Slvs_Entity ptT = Slvs_MakePoint2d(
                                cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h,
                                pushParam(SketchSolver::Impl::GROUP_ID, itC1->second.x + ux * r1),
                                pushParam(SketchSolver::Impl::GROUP_ID, itC1->second.y + uy * r1));
                            out.entities.push_back(ptT);
                            const Slvs_Entity cLn = Slvs_MakeLineSegment(
                                cur.nextEntityH++, SketchSolver::Impl::GROUP_ID, workplane.h, itMC1->second.ent.h, itMC2->second.ent.h);
                            out.entities.push_back(cLn);
                            pushConstraint(SLVS_C_PT_LINE_DISTANCE, workplane.h, 0.0, ptT.h, 0, cLn.h, 0);
                            pushConstraint(SLVS_C_PT_ON_CIRCLE, workplane.h, 0.0, ptT.h, 0, e1.h, 0);
                            pushConstraint(SLVS_C_PT_ON_CIRCLE, workplane.h, 0.0, ptT.h, 0, e2.h, 0);
                        }
                    }
                }
                break;
            }
        }
    }
    if (excludedSolverConstraintId < 0 && !impl.pendingDraggedEntityIds.empty()) {
        out.draggedParams.reserve(impl.pendingDraggedEntityIds.size() * 2);
        for (int draggedId : impl.pendingDraggedEntityIds) {
            auto itM = out.mappedEntities.find(draggedId);
            if (itM == out.mappedEntities.end()) continue;
            if (itM->second.uParam != 0) out.draggedParams.push_back(itM->second.uParam);
            if (itM->second.vParam != 0) out.draggedParams.push_back(itM->second.vParam);
            if (itM->second.rParam != 0) out.draggedParams.push_back(itM->second.rParam);
        }
    }
    return out;
}
#endif

} // namespace TubeCAD::Solver
