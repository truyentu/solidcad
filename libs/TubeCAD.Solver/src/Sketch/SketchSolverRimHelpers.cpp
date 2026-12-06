// libs/TubeCAD.Solver/src/Sketch/SketchSolverRimHelpers.cpp
// Extended SolveSpace distance emitters: ΔX/ΔY, Parallel Line-Line, and Shift Min/Max parametric Circle/Arc rim.
#include "SketchSolverImpl.h"

#include <cmath>

namespace TubeCAD::Solver {

#ifdef TUBECAD_HAS_SOLVESPACE

Slvs_hParam SketchSolver::Impl::SlvsBuilderCursor::pushParam(Slvs_hGroup grp, double val)
{
    const Slvs_hParam h = nextParamH++;
    out.params.push_back(Slvs_MakeParam(h, grp, val));
    return h;
}

void SketchSolver::Impl::SlvsBuilderCursor::pushConstraint(int ctype, Slvs_hEntity wrkpl, double valA,
                                                           Slvs_hEntity ptA, Slvs_hEntity ptB,
                                                           Slvs_hEntity entA, Slvs_hEntity entB,
                                                           int other, int other2)
{
    const Slvs_hConstraint h = nextConstraintH++;
    Slvs_Constraint c = Slvs_MakeConstraint(
        h, SketchSolver::Impl::GROUP_ID, ctype, wrkpl, valA, ptA, ptB, entA, entB);
    c.other = other;
    c.other2 = other2;
    out.constraints.push_back(c);
    if (activeSolverCid > 0) {
        out.handleToSolverConstraintId[h] = activeSolverCid;
    }
}

double SketchSolver::Impl::SlvsBuilderCursor::geomRadiusOf(const EntityData& d) const
{
    if (d.type == EntityType::Arc) {
        auto itC = impl.entities.find(d.ref1);
        auto itS = impl.entities.find(d.ref2);
        if (itC != impl.entities.end() && itS != impl.entities.end()) {
            return std::max(1e-3, std::hypot(itS->second.x - itC->second.x, itS->second.y - itC->second.y));
        }
    }
    return std::max(1e-3, d.radius);
}

namespace {

bool isRoundType(EntityType t)
{
    return t == EntityType::Circle || t == EntityType::Arc;
}

} // namespace

void SketchSolver::Impl::emitExtendedDistanceConstraint(SlvsBuilderCursor& cur, const ConstraintData& cdata)
{
    auto emitPointPointDistance = [](SlvsBuilderCursor& c, ConstraintType type,
                                     Slvs_hEntity ptA, Slvs_hEntity ptB, double val) {
        if (!ptA || !ptB || ptA == ptB) return;
        if (type == ConstraintType::HorizontalDistance) {
            c.pushConstraint(SLVS_C_PROJ_PT_DISTANCE, c.workplane.h, val, ptA, ptB, c.uAxisSeg.h, 0);
        } else if (type == ConstraintType::VerticalDistance) {
            c.pushConstraint(SLVS_C_PROJ_PT_DISTANCE, c.workplane.h, val, ptA, ptB, c.vAxisSeg.h, 0);
        } else {
            c.pushConstraint(SLVS_C_PT_PT_DISTANCE, c.workplane.h, std::abs(val), ptA, ptB, 0, 0);
        }
    };

    auto emitLineRoundDistance = [](SlvsBuilderCursor& c, const EntityData& lnD, Slvs_hEntity lnH,
                                    const EntityData& crD, Slvs_hEntity crH, int crAnchor, double val) {
        auto itLA = c.impl.entities.find(lnD.ref1);
        auto itLB = c.impl.entities.find(lnD.ref2);
        auto itCC = c.impl.entities.find(crD.ref1);
        auto itMC = c.out.mappedEntities.find(crD.ref1);
        if (itLA == c.impl.entities.end() || itLB == c.impl.entities.end() ||
            itCC == c.impl.entities.end() || itMC == c.out.mappedEntities.end()) return;

        if (crAnchor != 1 && crAnchor != 2) {
            c.pushConstraint(SLVS_C_PT_LINE_DISTANCE, c.workplane.h, val, itMC->second.ent.h, 0, lnH, 0);
            return;
        }
        const double dx = itLB->second.x - itLA->second.x;
        const double dy = itLB->second.y - itLA->second.y;
        const double len2 = dx * dx + dy * dy;
        if (len2 < 1e-12) return;

        const double t = ((itCC->second.x - itLA->second.x) * dx + (itCC->second.y - itLA->second.y) * dy) / len2;
        const double rx = itCC->second.x - (itLA->second.x + t * dx);
        const double ry = itCC->second.y - (itLA->second.y + t * dy);
        const double rLen = std::hypot(rx, ry);
        double ux = 0.0, uy = 1.0;
        if (rLen > 1e-6) { ux = rx / rLen; uy = ry / rLen; }
        else { const double l = std::sqrt(len2); ux = -dy / l; uy = dx / l; }

        const double R = c.geomRadiusOf(crD);
        const double poleSign = (crAnchor == 1) ? -1.0 : 1.0;
        const Slvs_Entity ptTan = Slvs_MakePoint2d(
            c.nextEntityH++, SketchSolver::Impl::GROUP_ID, c.workplane.h,
            c.pushParam(SketchSolver::Impl::GROUP_ID, itCC->second.x + poleSign * ux * R),
            c.pushParam(SketchSolver::Impl::GROUP_ID, itCC->second.y + poleSign * uy * R));
        c.out.entities.push_back(ptTan);
        const Slvs_Entity segR = Slvs_MakeLineSegment(
            c.nextEntityH++, SketchSolver::Impl::GROUP_ID, c.workplane.h, itMC->second.ent.h, ptTan.h);
        c.out.entities.push_back(segR);

        c.pushConstraint(SLVS_C_PT_ON_CIRCLE, c.workplane.h, 0.0, ptTan.h, 0, crH, 0);
        c.pushConstraint(SLVS_C_PERPENDICULAR, c.workplane.h, 0.0, 0, 0, segR.h, lnH, 0);
        c.pushConstraint(SLVS_C_PT_LINE_DISTANCE, c.workplane.h, val, ptTan.h, 0, lnH, 0);
    };

    auto emitPointOrRoundPairDistance = [&](SlvsBuilderCursor& c, const EntityData& d1, Slvs_hEntity e1H,
                                            const EntityData& d2, Slvs_hEntity e2H, int anchor1, int anchor2) {
        const int p1Id = isRoundType(d1.type) ? d1.ref1 : cdata.entity1;
        const int p2Id = isRoundType(d2.type) ? d2.ref1 : cdata.entity2;
        auto itC1 = c.impl.entities.find(p1Id), itC2 = c.impl.entities.find(p2Id);
        auto itM1 = c.out.mappedEntities.find(p1Id), itM2 = c.out.mappedEntities.find(p2Id);
        if (itC1 == c.impl.entities.end() || itC2 == c.impl.entities.end() ||
            itM1 == c.out.mappedEntities.end() || itM2 == c.out.mappedEntities.end()) return;

        const bool useRim1 = isRoundType(d1.type) && (anchor1 == 1 || anchor1 == 2);
        const bool useRim2 = isRoundType(d2.type) && (anchor2 == 1 || anchor2 == 2);
        if (!useRim1 && !useRim2) {
            emitPointPointDistance(c, cdata.type, itM1->second.ent.h, itM2->second.ent.h, cdata.value);
            return;
        }

        double ux = 1.0, uy = 0.0;
        if (cdata.type == ConstraintType::HorizontalDistance) { ux = (itC2->second.x >= itC1->second.x) ? 1.0 : -1.0; }
        else if (cdata.type == ConstraintType::VerticalDistance) { ux = 0.0; uy = (itC2->second.y >= itC1->second.y) ? 1.0 : -1.0; }
        else if (const double cd = std::hypot(itC2->second.x - itC1->second.x, itC2->second.y - itC1->second.y); cd > 1e-6) {
            ux = (itC2->second.x - itC1->second.x) / cd;
            uy = (itC2->second.y - itC1->second.y) / cd;
        }

        Slvs_Entity centerLine = {};
        if (cdata.type == ConstraintType::Distance && p1Id != p2Id) {
            centerLine = Slvs_MakeLineSegment(
                c.nextEntityH++, SketchSolver::Impl::GROUP_ID, c.workplane.h,
                itM1->second.ent.h, itM2->second.ent.h);
            c.out.entities.push_back(centerLine);
        }

        auto makeRimPoint = [&](const EntityData& d, Slvs_hEntity roundH, const EntityData& cData,
                                Slvs_hEntity cH, int anchor, double towardSign) -> Slvs_hEntity {
            if (!isRoundType(d.type) || (anchor != 1 && anchor != 2)) return cH;
            const double R = c.geomRadiusOf(d);
            const double s = (anchor == 1) ? towardSign : -towardSign;
            const Slvs_Entity pt = Slvs_MakePoint2d(
                c.nextEntityH++, SketchSolver::Impl::GROUP_ID, c.workplane.h,
                c.pushParam(SketchSolver::Impl::GROUP_ID, cData.x + s * ux * R),
                c.pushParam(SketchSolver::Impl::GROUP_ID, cData.y + s * uy * R));
            c.out.entities.push_back(pt);
            c.pushConstraint(SLVS_C_PT_ON_CIRCLE, c.workplane.h, 0.0, pt.h, 0, roundH, 0);
            if (cdata.type == ConstraintType::HorizontalDistance) {
                c.pushConstraint(SLVS_C_HORIZONTAL, c.workplane.h, 0.0, cH, pt.h, 0, 0);
            } else if (cdata.type == ConstraintType::VerticalDistance) {
                c.pushConstraint(SLVS_C_VERTICAL, c.workplane.h, 0.0, cH, pt.h, 0, 0);
            } else if (centerLine.h != 0) {
                c.pushConstraint(SLVS_C_PT_LINE_DISTANCE, c.workplane.h, 0.0, pt.h, 0, centerLine.h, 0);
            }
            return pt.h;
        };

        const Slvs_hEntity h1 = makeRimPoint(d1, e1H, itC1->second, itM1->second.ent.h, anchor1, 1.0);
        const Slvs_hEntity h2 = makeRimPoint(d2, e2H, itC2->second, itM2->second.ent.h, anchor2, -1.0);
        emitPointPointDistance(c, cdata.type, h1, h2, cdata.value);
    };

    auto itD1 = cur.impl.entities.find(cdata.entity1);
    auto itD2 = cur.impl.entities.find(cdata.entity2);
    auto itM1 = cur.out.mappedEntities.find(cdata.entity1);
    auto itM2 = cur.out.mappedEntities.find(cdata.entity2);
    if (itD1 == cur.impl.entities.end() || itD2 == cur.impl.entities.end() ||
        itM1 == cur.out.mappedEntities.end() || itM2 == cur.out.mappedEntities.end()) return;

    const EntityData& d1 = itD1->second;
    const EntityData& d2 = itD2->second;
    const Slvs_hEntity e1H = itM1->second.ent.h;
    const Slvs_hEntity e2H = itM2->second.ent.h;
    if (!e1H || !e2H) return;

    const int anchor1 = (cdata.flags & 0x3);
    const int anchor2 = ((cdata.flags >> 2) & 0x3);

    if (d1.type == EntityType::Point && d2.type == EntityType::Point) {
        emitPointPointDistance(cur, cdata.type, e1H, e2H, cdata.value);
    } else if (d1.type == EntityType::Point && d2.type == EntityType::Line) {
        cur.pushConstraint(SLVS_C_PT_LINE_DISTANCE, cur.workplane.h, cdata.value, e1H, 0, e2H, 0);
    } else if (d2.type == EntityType::Point && d1.type == EntityType::Line) {
        cur.pushConstraint(SLVS_C_PT_LINE_DISTANCE, cur.workplane.h, cdata.value, e2H, 0, e1H, 0);
    } else if (d1.type == EntityType::Line && d2.type == EntityType::Line) {
        auto itS1 = cur.out.mappedEntities.find(d1.ref1);
        if (itS1 == cur.out.mappedEntities.end()) return;
        if (!cur.impl.areLinesConstrainedParallel(cdata.entity1, cdata.entity2, cur.activeSolverCid)) {
            cur.pushConstraint(SLVS_C_PARALLEL, cur.workplane.h, 0.0, 0, 0, e1H, e2H);
        }
        cur.pushConstraint(SLVS_C_PT_LINE_DISTANCE, cur.workplane.h, cdata.value, itS1->second.ent.h, 0, e2H, 0);
    } else if (d1.type == EntityType::Line && isRoundType(d2.type)) {
        emitLineRoundDistance(cur, d1, e1H, d2, e2H, anchor2, cdata.value);
    } else if (d2.type == EntityType::Line && isRoundType(d1.type)) {
        emitLineRoundDistance(cur, d2, e2H, d1, e1H, anchor1, cdata.value);
    } else if ((d1.type == EntityType::Point || isRoundType(d1.type)) &&
               (d2.type == EntityType::Point || isRoundType(d2.type))) {
        emitPointOrRoundPairDistance(cur, d1, e1H, d2, e2H, anchor1, anchor2);
    }
}

#endif // TUBECAD_HAS_SOLVESPACE

} // namespace TubeCAD::Solver
