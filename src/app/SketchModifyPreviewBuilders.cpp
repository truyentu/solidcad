// src/app/SketchModifyPreviewBuilders.cpp
// Live yellow screen-space preview builders for Fillet 2D, Chamfer 2D, Mirror 2D & Pattern 2D (with Skip dots).
#include "SketchModifyCanvasDriver.h"

#include "SketchFabController.h"

#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <sketch/SketchWave2Tools.h>
#endif

#include <algorithm>
#include <cmath>
#include <set>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

bool sharedCornerVertex(const TubeCAD::Model::SketchLine* l1,
                        const TubeCAD::Model::SketchLine* l2,
                        Eigen::Vector2d& outCorner,
                        Eigen::Vector2d& outOther1,
                        Eigen::Vector2d& outOther2)
{
    if (!l1 || !l2 || l1 == l2 || l1->isConstruction() || l2->isConstruction()) return false;
    if (!l1->startPoint() || !l1->endPoint() || !l2->startPoint() || !l2->endPoint()) return false;
    const Eigen::Vector2d a0(l1->startPoint()->x(), l1->startPoint()->y());
    const Eigen::Vector2d a1(l1->endPoint()->x(), l1->endPoint()->y());
    const Eigen::Vector2d b0(l2->startPoint()->x(), l2->startPoint()->y());
    const Eigen::Vector2d b1(l2->endPoint()->x(), l2->endPoint()->y());
    const Eigen::Vector2d cands[4][4] = {
        {a0, a1, b0, b1}, {a0, a1, b1, b0}, {a1, a0, b0, b1}, {a1, a0, b1, b0}
    };
    for (const auto& pr : cands) {
        if ((pr[0] - pr[2]).norm() <= 1e-3) {
            const Eigen::Vector2d v1 = pr[1] - pr[0], v2 = pr[3] - pr[0];
            if (v1.norm() > 1e-4 && v2.norm() > 1e-4) {
                const Eigen::Vector2d t1 = v1.normalized(), t2 = v2.normalized();
                if (std::abs(t1.x() * t2.y() - t1.y() * t2.x()) > 1e-4) {
                    outCorner = pr[0]; outOther1 = pr[1]; outOther2 = pr[3];
                    return true;
                }
            }
        }
    }
    return false;
}

Eigen::Vector2d reflectPoint(const Eigen::Vector2d& p, const Eigen::Vector2d& a, const Eigen::Vector2d& u)
{
    return a + 2.0 * (p - a).dot(u) * u - (p - a);
}

Eigen::Vector2d rotateAround(const Eigen::Vector2d& p, const Eigen::Vector2d& c, double rad)
{
    const Eigen::Vector2d d = p - c;
    const double cs = std::cos(rad), sn = std::sin(rad);
    return {c.x() + d.x() * cs - d.y() * sn, c.y() + d.x() * sn + d.y() * cs};
}

} // namespace

void SketchModifyCanvasDriver::buildFilletChamferPreview(const TubeCAD::Model::Sketch& sk)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* tool = dynamic_cast<TubeCAD::App::SketchFilletChamfer2DTool*>(m_sketchFab->coordinator()->activeTool());
    if (!tool) return;
    const auto allCorners = findAllLineCorners(sk);
    const auto& targets = !tool->pickedCorners().empty() ? tool->pickedCorners() : allCorners;
    const size_t limit = tool->pickedCorners().empty() ? std::min<size_t>(1, targets.size()) : targets.size();

    for (size_t i = 0; i < limit; ++i) {
        auto* l1 = dynamic_cast<const TubeCAD::Model::SketchLine*>(sk.entity(targets[i].first));
        auto* l2 = dynamic_cast<const TubeCAD::Model::SketchLine*>(sk.entity(targets[i].second));
        Eigen::Vector2d c, o1, o2;
        if (!sharedCornerVertex(l1, l2, c, o1, o2)) continue;
        const Eigen::Vector2d u1 = (o1 - c).normalized(), u2 = (o2 - c).normalized();
        const double len1 = (o1 - c).norm(), len2 = (o2 - c).norm();

        QPointF vsPx;
        if (tool->keepVirtualSharp() && sketch2DToQt(c, vsPx)) appendVirtualSharp(vsPx);

        if (tool->isChamfer()) {
            const double d1 = std::min(tool->val1Mm(), len1 * 0.9);
            const double d2 = std::min(tool->chamferMode() == 0 ? tool->val1Mm() : tool->val2OrAngle(), len2 * 0.9);
            QPointF qa, qb;
            if (sketch2DToQt(c + d1 * u1, qa) && sketch2DToQt(c + d2 * u2, qb)) appendYellowPoly({qa, qb});
        } else {
            const double cosA = std::clamp(u1.dot(u2), -0.9999, 0.9999);
            const double halfA = 0.5 * std::acos(cosA);
            const double tanHalf = std::tan(halfA);
            if (tanHalf <= 1e-4) continue;
            const double r = tool->val1Mm(), tDist = r / tanHalf;
            if (tDist >= len1 * 0.95 || tDist >= len2 * 0.95) continue;
            const Eigen::Vector2d t1 = c + tDist * u1, t2 = c + tDist * u2;
            const Eigen::Vector2d arcC = c + (r / std::sin(halfA)) * (u1 + u2).normalized();
            const double a1 = std::atan2(t1.y() - arcC.y(), t1.x() - arcC.x());
            const double a2 = std::atan2(t2.y() - arcC.y(), t2.x() - arcC.x());
            double dAng = std::fmod(a2 - a1 + kTwoPi, kTwoPi);
            if (dAng > kPi) dAng -= kTwoPi;
            std::vector<QPointF> poly;
            for (int k = 0; k <= 16; ++k) {
                const double a = a1 + dAng * (static_cast<double>(k) / 16.0);
                QPointF qp;
                if (sketch2DToQt(arcC + r * Eigen::Vector2d(std::cos(a), std::sin(a)), qp)) poly.push_back(qp);
            }
            appendYellowPoly(std::move(poly));
        }
    }
#else
    Q_UNUSED(sk);
#endif
}

void SketchModifyCanvasDriver::buildMirrorPreview(const TubeCAD::Model::Sketch& sk)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* tool = dynamic_cast<TubeCAD::App::SketchMirror2DTool*>(m_sketchFab->coordinator()->activeTool());
    if (!tool) return;
    auto* axLn = dynamic_cast<const TubeCAD::Model::SketchLine*>(sk.entity(tool->currentAxisLineId(sk)));
    if (!axLn || !axLn->startPoint() || !axLn->endPoint()) return;
    const Eigen::Vector2d ax0(axLn->startPoint()->x(), axLn->startPoint()->y());
    const Eigen::Vector2d axD = Eigen::Vector2d(axLn->endPoint()->x(), axLn->endPoint()->y()) - ax0;
    if (axD.norm() <= 1e-6) return;
    const Eigen::Vector2d axU = axD.normalized();

    for (int id : tool->currentSourceIds(sk)) {
        const auto* ent = sk.entity(id);
        if (!ent) continue;
        if (ent->type() == TubeCAD::Model::SketchEntityType::Line) {
            const auto* ln = static_cast<const TubeCAD::Model::SketchLine*>(ent);
            if (!ln->startPoint() || !ln->endPoint()) continue;
            QPointF qa, qb;
            if (sketch2DToQt(reflectPoint({ln->startPoint()->x(), ln->startPoint()->y()}, ax0, axU), qa) &&
                sketch2DToQt(reflectPoint({ln->endPoint()->x(), ln->endPoint()->y()}, ax0, axU), qb)) {
                appendYellowPoly({qa, qb});
            }
        } else if (ent->type() == TubeCAD::Model::SketchEntityType::Circle) {
            const auto* cir = static_cast<const TubeCAD::Model::SketchCircle*>(ent);
            if (!cir->center()) continue;
            const Eigen::Vector2d mc = reflectPoint({cir->center()->x(), cir->center()->y()}, ax0, axU);
            std::vector<QPointF> poly;
            for (int k = 0; k <= 32; ++k) {
                const double a = kTwoPi * (static_cast<double>(k) / 32.0);
                QPointF qp;
                if (sketch2DToQt(mc + cir->radius() * Eigen::Vector2d(std::cos(a), std::sin(a)), qp)) poly.push_back(qp);
            }
            appendYellowPoly(std::move(poly));
        }
    }
#else
    Q_UNUSED(sk);
#endif
}

void SketchModifyCanvasDriver::buildPatternPreview(const TubeCAD::Model::Sketch& sk)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* tool = dynamic_cast<TubeCAD::App::SketchPattern2DTool*>(m_sketchFab->coordinator()->activeTool());
    if (!tool) return;
    const auto seeds = tool->currentSeedIds(sk);
    if (seeds.empty()) return;
    const auto skipVec = tool->currentSkippedIndices();
    const std::set<int> skipped(skipVec.begin(), skipVec.end());

    Eigen::Vector2d centroid(0.0, 0.0);
    int cCount = 0;
    for (int id : seeds) {
        const auto* e = sk.entity(id);
        if (!e) continue;
        if (e->type() == TubeCAD::Model::SketchEntityType::Line) {
            const auto* ln = static_cast<const TubeCAD::Model::SketchLine*>(e);
            if (ln->startPoint() && ln->endPoint()) {
                centroid += Eigen::Vector2d(ln->startPoint()->x() + ln->endPoint()->x(),
                                            ln->startPoint()->y() + ln->endPoint()->y()) * 0.5;
                ++cCount;
            }
        } else if (e->type() == TubeCAD::Model::SketchEntityType::Circle) {
            const auto* cir = static_cast<const TubeCAD::Model::SketchCircle*>(e);
            if (cir->center()) { centroid += Eigen::Vector2d(cir->center()->x(), cir->center()->y()); ++cCount; }
        }
    }
    if (cCount > 0) centroid /= static_cast<double>(cCount);

    auto emitInstance = [&](int flatIdx, const std::function<Eigen::Vector2d(const Eigen::Vector2d&)>& xform) {
        if (flatIdx <= 0) return;
        const bool isSkip = skipped.count(flatIdx) != 0;
        const Eigen::Vector2d dot2D = xform(centroid);
        QPointF dotPx;
        if (sketch2DToQt(dot2D, dotPx)) m_skipDots.push_back({flatIdx, dot2D, dotPx, isSkip});
        if (isSkip) return;
        for (int id : seeds) {
            const auto* e = sk.entity(id);
            if (!e) continue;
            if (e->type() == TubeCAD::Model::SketchEntityType::Line) {
                const auto* ln = static_cast<const TubeCAD::Model::SketchLine*>(e);
                if (!ln->startPoint() || !ln->endPoint()) continue;
                QPointF qa, qb;
                if (sketch2DToQt(xform({ln->startPoint()->x(), ln->startPoint()->y()}), qa) &&
                    sketch2DToQt(xform({ln->endPoint()->x(), ln->endPoint()->y()}), qb)) {
                    appendYellowPoly({qa, qb});
                }
            } else if (e->type() == TubeCAD::Model::SketchEntityType::Circle) {
                const auto* cir = static_cast<const TubeCAD::Model::SketchCircle*>(e);
                if (!cir->center()) continue;
                const Eigen::Vector2d c = xform({cir->center()->x(), cir->center()->y()});
                std::vector<QPointF> poly;
                for (int k = 0; k <= 24; ++k) {
                    const double a = kTwoPi * (static_cast<double>(k) / 24.0);
                    QPointF qp;
                    if (sketch2DToQt(c + cir->radius() * Eigen::Vector2d(std::cos(a), std::sin(a)), qp)) poly.push_back(qp);
                }
                appendYellowPoly(std::move(poly));
            }
        }
    };

    if (tool->mode() == 0) {
        const double a1 = tool->dir1AngleDeg() * kPi / 180.0, a2 = tool->dir2AngleDeg() * kPi / 180.0;
        const Eigen::Vector2d s1(tool->dir1SpacingMm() * std::cos(a1), tool->dir1SpacingMm() * std::sin(a1));
        const Eigen::Vector2d s2(tool->dir2SpacingMm() * std::cos(a2), tool->dir2SpacingMm() * std::sin(a2));
        const int n1 = std::clamp(tool->count1(), 1, 20), n2 = std::clamp(tool->count2(), 1, 20);
        int idx = 0;
        for (int j = 0; j < n2; ++j)
            for (int i = 0; i < n1; ++i, ++idx)
                emitInstance(idx, [off = static_cast<double>(i) * s1 + static_cast<double>(j) * s2](const Eigen::Vector2d& p) { return p + off; });
    } else {
        const int n = std::clamp(tool->count1(), 2, 48);
        const Eigen::Vector2d cen(tool->centerX(), tool->centerY());
        const double stepDeg = tool->equalSpacing() ? (tool->totalAngleDeg() / n) : (n > 1 ? tool->totalAngleDeg() / (n - 1) : 0.0);
        for (int i = 1; i < n; ++i)
            emitInstance(i, [cen, rad = (stepDeg * i) * kPi / 180.0](const Eigen::Vector2d& p) { return rotateAround(p, cen, rad); });
    }
    syncSkipDotsToOverlay();
#else
    Q_UNUSED(sk);
#endif
}
