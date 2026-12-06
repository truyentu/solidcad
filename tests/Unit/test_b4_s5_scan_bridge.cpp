// tests/Unit/test_b4_s5_scan_bridge.cpp
// Stage B-4 Slice 5 (B4-04): FitPlane cyan inliers + Live Slice bridge, FitCylinder span (>=50mm) +
// CutWeld prefillFromCylinder bridge, and 3-2-1 Align guided 3-step RAW pick on an already-aligned scan.

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <scan/ScanDatumTools.h>
#include <scan/ScanPrepTools.h>
#include <tube/CutWeldTubeTool.h>
#include <tube/TubeToolSession.h>

#include <Eigen/Geometry>
#include <QCoreApplication>
#include <QUndoStack>

#include <cmath>
#include <iostream>
#include <memory>
#include <set>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

#define CHECK(cond)                                                                             \
    do {                                                                                        \
        if (!(cond)) {                                                                          \
            std::cerr << "CHECK FAILED at line " << __LINE__ << ": " << #cond << std::endl;     \
            std::exit(1);                                                                       \
        }                                                                                       \
    } while (0)

void appendTri(std::vector<float>& verts, std::vector<float>& norms,
               const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c)
{
    verts.push_back(float(a.x())); verts.push_back(float(a.y())); verts.push_back(float(a.z()));
    verts.push_back(float(b.x())); verts.push_back(float(b.y())); verts.push_back(float(b.z()));
    verts.push_back(float(c.x())); verts.push_back(float(c.y())); verts.push_back(float(c.z()));
    Eigen::Vector3d n = (b - a).cross(c - a);
    if (n.squaredNorm() > 1e-18) n.normalize();
    else n = Eigen::Vector3d::UnitZ();
    norms.push_back(float(n.x())); norms.push_back(float(n.y())); norms.push_back(float(n.z()));
}

std::shared_ptr<const TubeCAD::Scan::ImmutableRawMesh> buildCombinedPlaneAndCylinderMesh(double cylLenMm)
{
    std::vector<float> verts, norms;
    // 1. Flat planar plate on Z = 25.0 mm, X in [-60, 60], Y in [-60, 60] (10x10 grid = 200 tris)
    const int n = 10;
    for (int ix = 0; ix < n; ++ix) {
        for (int iy = 0; iy < n; ++iy) {
            const double x0 = -60.0 + 120.0 * ix / n, x1 = -60.0 + 120.0 * (ix + 1) / n;
            const double y0 = -60.0 + 120.0 * iy / n, y1 = -60.0 + 120.0 * (iy + 1) / n;
            appendTri(verts, norms, {x0, y0, 25.0}, {x1, y0, 25.0}, {x1, y1, 25.0});
            appendTri(verts, norms, {x0, y0, 25.0}, {x1, y1, 25.0}, {x0, y1, 25.0});
        }
    }
    // 2. Cylinder along +X centered at (Y=160, Z=60), X in [0, cylLenMm], OD = 48.3 mm (R = 24.15 mm)
    const double R = 24.15;
    const int segU = 36, segX = 12;
    for (int iu = 0; iu < segU; ++iu) {
        const double a0 = 2.0 * kPi * iu / segU;
        const double a1 = 2.0 * kPi * (iu + 1) / segU;
        for (int ix = 0; ix < segX; ++ix) {
            const double x0 = cylLenMm * ix / segX;
            const double x1 = cylLenMm * (ix + 1) / segX;
            const Eigen::Vector3d p00(x0, 160.0 + R * std::cos(a0), 60.0 + R * std::sin(a0));
            const Eigen::Vector3d p10(x1, 160.0 + R * std::cos(a0), 60.0 + R * std::sin(a0));
            const Eigen::Vector3d p11(x1, 160.0 + R * std::cos(a1), 60.0 + R * std::sin(a1));
            const Eigen::Vector3d p01(x0, 160.0 + R * std::cos(a1), 60.0 + R * std::sin(a1));
            appendTri(verts, norms, p00, p10, p11);
            appendTri(verts, norms, p00, p11, p01);
        }
    }
    auto mesh = TubeCAD::Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(norms));
    CHECK(mesh != nullptr && !mesh->empty());
    return mesh;
}

void testFitPlaneInliersAndSketchSliceBridge()
{
    auto raw = buildCombinedPlaneAndCylinderMesh(200.0);
    auto bvh = TubeCAD::Scan::ScanBvh::build(raw);
    TubeCAD::Model::PartDocument doc;

    auto state = std::make_shared<TubeCAD::App::ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    state->partDocument = &doc;
    int inlierCallbacks = 0;
    state->onInlierHighlightChanged = [&inlierCallbacks]() { ++inlierCallbacks; };

    TubeCAD::App::CommandRegistry reg;
    reg.registerTool([state]() { return std::make_unique<TubeCAD::App::FitPlaneTool>(state); });
    QUndoStack undo;
    TubeCAD::App::InteractionCoordinator coord(reg, &undo);

    CHECK(coord.activateTool(QStringLiteral("datum.fit_plane")));
    coord.handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, 0, -1, 0.0, 0.0, 25.0, {}});

    auto* fp = dynamic_cast<TubeCAD::App::FitPlaneTool*>(coord.activeTool());
    CHECK(fp != nullptr && fp->hasFit());
    CHECK(!state->inlierTriangleIndices.empty());
    CHECK(state->inlierTriangleIndices.size() <= 60000ULL);
    CHECK(inlierCallbacks >= 1);
    CHECK(std::abs(std::abs(fp->fittedNormalWorld().z()) - 1.0) < 1e-3);

    const Eigen::Vector3d origin = fp->fittedOriginWorld();
    const Eigen::Vector3d normal = fp->fittedNormalWorld();
    const size_t planesBefore = doc.referencePlanes().size();
    CHECK(coord.requestCommit());
    CHECK(state->inlierTriangleIndices.empty());
    CHECK(doc.referencePlanes().size() == planesBefore + 1ULL);

    // 1-Click Live Slice + Auto-Clip on fitted plane
    CHECK(TubeCAD::App::sliceScanSessionWithPlane(*state, origin, normal, true));
    CHECK(state->liveSection.active && state->liveSection.autoClip);
}

void testFitCylinderSpanAndBuildTubeBridge()
{
    // A) Full 200 mm tube
    {
        auto raw = buildCombinedPlaneAndCylinderMesh(200.0);
        auto bvh = TubeCAD::Scan::ScanBvh::build(raw);
        auto state = std::make_shared<TubeCAD::App::ScanSessionState>();
        state->resetForNewMesh(raw);
        state->bvh = bvh;

        TubeCAD::App::CommandRegistry reg;
        reg.registerTool([state]() { return std::make_unique<TubeCAD::App::FitCylinderTool>(state); });
        QUndoStack undo;
        TubeCAD::App::InteractionCoordinator coord(reg, &undo);

        CHECK(coord.activateTool(QStringLiteral("datum.fit_cylinder")));
        coord.handlePropertyChanged(QStringLiteral("search_r"), 120.0);
        coord.handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, -1, -1, 100.0, 160.0 + 24.15, 60.0, {}});

        auto* fc = dynamic_cast<TubeCAD::App::FitCylinderTool*>(coord.activeTool());
        CHECK(fc != nullptr && fc->hasFit());
        CHECK(!state->inlierTriangleIndices.empty());
        CHECK(std::abs(fc->fittedDiameterMm() - 48.3) < 1.5);
        const Eigen::Vector3d startW = fc->fittedAxisStartWorld();
        const Eigen::Vector3d endW = fc->fittedAxisEndWorld();
        CHECK((endW - startW).norm() >= 50.0);

        // Bridge into CutWeldTubeTool::prefillFromCylinder
        auto tubeSession = std::make_shared<TubeCAD::App::TubeToolSession>();
        TubeCAD::App::CommandRegistry tReg;
        tReg.registerTool([tubeSession]() { return std::make_unique<TubeCAD::App::CutWeldTubeTool>(tubeSession); });
        QUndoStack tUndo;
        TubeCAD::App::InteractionCoordinator tCoord(tReg, &tUndo);
        CHECK(tCoord.activateTool(QStringLiteral("tube.cut_weld")));
        auto* cw = dynamic_cast<TubeCAD::App::CutWeldTubeTool*>(tCoord.activeTool());
        CHECK(cw != nullptr);
        cw->prefillFromCylinder(startW, endW, fc->fittedDiameterMm(), 2.5);
        CHECK(tCoord.requestCommit());
        CHECK(tubeSession->assembly.members().size() == 1ULL);
        const auto& m = tubeSession->assembly.members().front();
        CHECK(std::abs(m.outerDiameterMm() - fc->fittedDiameterMm()) < 0.2);
        CHECK((m.cutWeldSpec.endPoint - m.cutWeldSpec.startPoint).norm() >= 50.0);
    }

    // B) Short 18 mm cylindrical stub -> FitCylinderTool MUST clamp span to >= 50.0 mm!
    {
        auto raw = buildCombinedPlaneAndCylinderMesh(18.0);
        auto bvh = TubeCAD::Scan::ScanBvh::build(raw);
        auto state = std::make_shared<TubeCAD::App::ScanSessionState>();
        state->resetForNewMesh(raw);
        state->bvh = bvh;

        TubeCAD::App::CommandRegistry reg;
        reg.registerTool([state]() { return std::make_unique<TubeCAD::App::FitCylinderTool>(state); });
        QUndoStack undo;
        TubeCAD::App::InteractionCoordinator coord(reg, &undo);

        CHECK(coord.activateTool(QStringLiteral("datum.fit_cylinder")));
        coord.handlePropertyChanged(QStringLiteral("search_r"), 45.0);
        coord.handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, -1, -1, 9.0, 160.0 + 24.15, 60.0, {}});

        auto* fc = dynamic_cast<TubeCAD::App::FitCylinderTool*>(coord.activeTool());
        CHECK(fc != nullptr && fc->hasFit());
        const double spanLen = (fc->fittedAxisEndWorld() - fc->fittedAxisStartWorld()).norm();
        CHECK(spanLen >= 49.99);
    }
}

void testAlign321GuidedThreeStepOnAlreadyAlignedScan()
{
    auto raw = buildCombinedPlaneAndCylinderMesh(150.0);
    auto bvh = TubeCAD::Scan::ScanBvh::build(raw);
    auto state = std::make_shared<TubeCAD::App::ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;

    // Pre-apply a non-identity rigid alignment (F5 test: scan is ALREADY aligned!)
    const Eigen::Matrix3d initRot = Eigen::AngleAxisd(0.65, Eigen::Vector3d(0.3, 0.7, 0.6).normalized()).toRotationMatrix();
    state->transform.alignmentMatrix = Eigen::Matrix4d::Identity();
    state->transform.alignmentMatrix.block<3, 3>(0, 0) = initRot;
    state->transform.alignmentMatrix.block<3, 1>(0, 3) = Eigen::Vector3d(40.0, -25.0, 15.0);

    TubeCAD::App::CommandRegistry reg;
    reg.registerTool([state]() { return std::make_unique<TubeCAD::App::Align321Tool>(state); });
    QUndoStack undo;
    TubeCAD::App::InteractionCoordinator coord(reg, &undo);

    CHECK(coord.activateTool(QStringLiteral("scan.align_321")));
    const auto schema = coord.activeTool()->propertySchema();
    // F10 contract: pickSlotCount() == 1 + 2 tabs
    CHECK(schema.pickSlotCount() == 1);
    std::set<QString> tabs;
    for (const auto& f : schema.fields) {
        std::visit([&tabs](const auto& field) {
            using T = std::decay_t<decltype(field)>;
            if constexpr (!std::is_same_v<T, TubeCAD::App::LiveMetricBanner>) {
                if (!field.tabGroup.isEmpty()) tabs.insert(field.tabGroup);
            }
        }, f);
    }
    CHECK(tabs.size() == 2ULL);

    // 3 guided picks in WORLD coords corresponding to RAW points on the Z=25 plane!
    const Eigen::Vector3d rawP1(0.0, 0.0, 25.0);
    const Eigen::Vector3d rawP2(40.0, 0.0, 25.0);   // +X in raw plane
    const Eigen::Vector3d rawP3(10.0, -20.0, 25.0); // explicit origin
    const Eigen::Vector3d w1 = state->transform.rawToWorld(rawP1);
    const Eigen::Vector3d w2 = state->transform.rawToWorld(rawP2);
    const Eigen::Vector3d w3 = state->transform.rawToWorld(rawP3);

    coord.handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, -1, -1, w1.x(), w1.y(), w1.z(), {}});
    coord.handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, -1, -1, w2.x(), w2.y(), w2.z(), {}});
    coord.handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, -1, -1, w3.x(), w3.y(), w3.z(), {}});

    auto* align = dynamic_cast<TubeCAD::App::Align321Tool*>(coord.activeTool());
    CHECK(align != nullptr);
    CHECK(align->livePickCount() == 3);
    CHECK(align->stepChipLabels().size() == 3);
    CHECK(!state->datumDraftPreview.empty());

    CHECK(coord.requestCommit());
    CHECK(state->datumDraftPreview.empty());

    const Eigen::Matrix3d R = state->transform.alignmentMatrix.block<3, 3>(0, 0);
    CHECK((R.transpose() * R - Eigen::Matrix3d::Identity()).cwiseAbs().maxCoeff() <= 1e-12);
    CHECK(std::abs(R.determinant() - 1.0) <= 1e-12);
    // Explicit Origin rawP3 must land at World (0, 0, 0)
    CHECK(state->transform.rawToWorld(rawP3).norm() <= 0.05);
    // Secondary axis (rawP2 - rawP1 = +X) must align with World +X
    const Eigen::Vector3d mappedX = (state->transform.rawToWorld(rawP2) - state->transform.rawToWorld(rawP1)).normalized();
    CHECK(std::abs(mappedX.x() - 1.0) < 1e-3);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testFitPlaneInliersAndSketchSliceBridge();
    testFitCylinderSpanAndBuildTubeBridge();
    testAlign321GuidedThreeStepOnAlreadyAlignedScan();
    std::cout << "StageB4ScanBridgeTest: ALL PASSED" << std::endl;
    return 0;
}
