// libs/TubeCAD.SheetMetalCore/src/BaseFlangeSketchExtractor.cpp
// Layer 2 Sketch & STL FitPlane extraction into BaseFlangeSpec (ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>

#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <cmath>
#include <utility>
#include <vector>

namespace TubeCAD::SheetMetalCore {

namespace {

bool extractOrderedOpenChain(const Model::Sketch& sketch,
                             std::vector<std::pair<double, double>>& outPolyline) {
    struct Seg {
        std::pair<double, double> a;
        std::pair<double, double> b;
    };
    std::vector<Seg> segs;
    for (const Model::SketchLine* line : sketch.lines()) {
        if (!line || line->isConstruction() || !line->startPoint() || !line->endPoint()) {
            continue;
        }
        segs.push_back({{line->startPoint()->x(), line->startPoint()->y()},
                        {line->endPoint()->x(), line->endPoint()->y()}});
    }
    if (segs.empty()) {
        return false;
    }

    auto samePt = [](const std::pair<double, double>& p, const std::pair<double, double>& q) {
        return std::hypot(p.first - q.first, p.second - q.second) <= 1e-4;
    };

    std::vector<std::pair<double, double>> nodes;
    std::vector<std::pair<int, int>> edges;
    auto internPt = [&](const std::pair<double, double>& p) -> int {
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (samePt(nodes[i], p)) {
                return static_cast<int>(i);
            }
        }
        nodes.push_back(p);
        return static_cast<int>(nodes.size() - 1U);
    };

    for (const auto& s : segs) {
        const int u = internPt(s.a);
        const int v = internPt(s.b);
        if (u != v) {
            edges.emplace_back(u, v);
        }
    }
    if (edges.empty()) {
        return false;
    }

    std::vector<std::vector<int>> adj(nodes.size());
    for (const auto& e : edges) {
        adj[static_cast<size_t>(e.first)].push_back(e.second);
        adj[static_cast<size_t>(e.second)].push_back(e.first);
    }

    int startNode = -1;
    int degree1Count = 0;
    for (size_t i = 0; i < adj.size(); ++i) {
        if (adj[i].size() == 1U) {
            if (startNode < 0) startNode = static_cast<int>(i);
            ++degree1Count;
        } else if (adj[i].size() != 2U) {
            return false; // Branched sketch is not a single open contour chain
        }
    }
    if (degree1Count != 2 || startNode < 0) {
        return false;
    }

    outPolyline.clear();
    outPolyline.reserve(nodes.size());
    int prev = -1;
    int cur = startNode;
    while (cur >= 0) {
        outPolyline.push_back(nodes[static_cast<size_t>(cur)]);
        int next = -1;
        for (int nb : adj[static_cast<size_t>(cur)]) {
            if (nb != prev) {
                next = nb;
                break;
            }
        }
        prev = cur;
        cur = next;
    }
    return outPolyline.size() == nodes.size();
}

} // namespace

Geometry::Plane BaseFlangeBuilder::planeFromScanFit(const Scan::PlaneFitResult& fit, bool* outValid) {
    if (!fit.valid) {
        if (outValid) *outValid = false;
        return {};
    }
    const Geometry::Point3 origin(fit.origin.x(), fit.origin.y(), fit.origin.z());
    const Geometry::Vector3 normal(fit.normal.x(), fit.normal.y(), fit.normal.z());
    const Geometry::Vector3 uAxis(fit.uAxis.x(), fit.uAxis.y(), fit.uAxis.z());
    if (normal.length() <= 1e-9) {
        if (outValid) *outValid = false;
        return {};
    }
    if (outValid) *outValid = true;
    return Geometry::Plane(origin, normal, uAxis);
}

bool BaseFlangeBuilder::extractSpecFromSketch(const Model::Sketch& sketch,
                                              BaseFlangeSpec& outSpec,
                                              QString* errorOut) {
    outSpec = BaseFlangeSpec{};
    outSpec.hostPlane = sketch.plane();

    const std::vector<Model::SketchProfile> profiles = Model::ClosedProfileFinder::findProfiles(sketch);
    if (!profiles.empty() && !profiles.front().outerEdges.empty()) {
        outSpec.isOpenContour = false;
        auto edgesToLoop = [](const std::vector<Model::ProfileEdge2D>& edges) {
            std::vector<std::pair<double, double>> loop;
            loop.reserve(edges.size());
            for (const auto& e : edges) {
                loop.emplace_back(e.start.x(), e.start.y());
            }
            return loop;
        };
        outSpec.closedLoops2D.push_back(edgesToLoop(profiles.front().outerEdges));
        for (const auto& hole : profiles.front().innerHoleLoops) {
            if (!hole.empty()) {
                outSpec.closedLoops2D.push_back(edgesToLoop(hole));
            }
        }
        return true;
    }

    std::vector<std::pair<double, double>> openChain;
    if (extractOrderedOpenChain(sketch, openChain)) {
        outSpec.isOpenContour = true;
        outSpec.openPolyline2D = std::move(openChain);
        return true;
    }

    if (errorOut) {
        *errorOut = QStringLiteral("ERR_SM_SKETCH_UNSUPPORTED: sketch has neither closed loop nor single open chain");
    }
    return false;
}

BaseFlangeBuildResult BaseFlangeBuilder::buildFromSketch(const Model::Sketch& sketch,
                                                         const ShopRuleSpec& rule,
                                                         double extrudeDepthMm,
                                                         bool midPlane,
                                                         bool reverseThicknessSide,
                                                         const QString& hostReferenceName,
                                                         int sourceOpId) {
    BaseFlangeSpec spec;
    QString err;
    if (!extractSpecFromSketch(sketch, spec, &err)) {
        BaseFlangeBuildResult fail;
        fail.valid = false;
        fail.errorCode = QStringLiteral("ERR_SM_SKETCH_EXTRACT");
        fail.errorMessage = err;
        return fail;
    }
    spec.extrudeDepth1Mm = extrudeDepthMm;
    spec.midPlane = midPlane;
    spec.reverseThicknessSide = reverseThicknessSide;
    if (!hostReferenceName.isEmpty()) {
        spec.hostReferenceName = hostReferenceName;
    }
    return build(spec, rule, sourceOpId);
}

} // namespace TubeCAD::SheetMetalCore
