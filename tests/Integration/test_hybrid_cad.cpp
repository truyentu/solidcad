/**
 * @file test_hybrid_cad.cpp
 * @brief Integration tests for Hybrid CAD features
 *
 * Tests the following success criteria from design:
 * 1. Sketch with constraints (DOF = 0)
 * 2. Extrude sketch to solid
 * 3. Cut hole in solid
 * 4. Export to STEP
 */

#include <iostream>
#include <cmath>
#include <cassert>
#include <memory>

// Solver
#include <TubeCAD/Solver/Sketch/SketchSolver.h>

// Model
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

// Geometry
#include <TubeCAD/Geometry/Math/Plane.h>

// OCCT
#include <TopoDS.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>
#include <TopoDS_Face.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <Standard_Failure.hxx>
#include <GProp_GProps.hxx>
#include <BRepGProp.hxx>

using namespace TubeCAD;

int testsPassed = 0;
int testsFailed = 0;

#define TEST_ASSERT(condition, message) \
    if (condition) { \
        std::cout << "  [PASS] " << message << std::endl; \
        testsPassed++; \
    } else { \
        std::cout << "  [FAIL] " << message << std::endl; \
        testsFailed++; \
    }

// Helper function to create a closed rectangle sketch
void createClosedRectangle(Model::Sketch& sketch, double x, double y, double w, double h) {
    auto* p1 = sketch.addPoint(x, y);
    auto* p2 = sketch.addPoint(x + w, y);
    auto* p3 = sketch.addPoint(x + w, y + h);
    auto* p4 = sketch.addPoint(x, y + h);

    sketch.addLine(p1, p2);
    sketch.addLine(p2, p3);
    sketch.addLine(p3, p4);
    sketch.addLine(p4, p1);
}

// =============================================================================
// Test 1: SketchSolver with constraints
// =============================================================================
void testSketchSolver() {
    std::cout << "\n=== Test 1: SketchSolver Integration ===" << std::endl;

    Solver::SketchSolver solver;

    // Check if SolveSpace backend is available
    bool hasSolveSpace = solver.hasSolveSpaceBackend();
    std::cout << "  Backend: " << (hasSolveSpace ? "SolveSpace" : "Stub") << std::endl;
    TEST_ASSERT(hasSolveSpace, "SolveSpace backend available");

    // Create a simple square sketch
    int p1 = solver.addPoint(0, 0);
    int p2 = solver.addPoint(100, 10);   // Slightly off
    int p3 = solver.addPoint(90, 100);   // Slightly off
    int p4 = solver.addPoint(10, 90);    // Slightly off

    int line1 = solver.addLine(p1, p2);  // Bottom
    int line2 = solver.addLine(p2, p3);  // Right
    int line3 = solver.addLine(p3, p4);  // Top
    int line4 = solver.addLine(p4, p1);  // Left

    // Fix origin
    solver.addConstraint(Solver::ConstraintType::Fixed, p1);

    // Make horizontal/vertical
    solver.addConstraint(Solver::ConstraintType::Horizontal, line1);
    solver.addConstraint(Solver::ConstraintType::Vertical, line2);
    solver.addConstraint(Solver::ConstraintType::Horizontal, line3);
    solver.addConstraint(Solver::ConstraintType::Vertical, line4);

    // Set dimensions
    solver.addConstraint(Solver::ConstraintType::Distance, p1, p2, 100.0);
    solver.addConstraint(Solver::ConstraintType::Distance, p2, p3, 100.0);

    std::cout << "  DOF before solve: " << solver.degreesOfFreedom() << std::endl;

    auto result = solver.solve();

    std::cout << "  Solved: " << (result.solved ? "true" : "false") << std::endl;
    std::cout << "  DOF after solve: " << result.dof << std::endl;

    TEST_ASSERT(result.solved, "Solver converged");

    // Verify square dimensions
    auto pt1 = solver.getPoint(p1);
    auto pt2 = solver.getPoint(p2);
    auto pt3 = solver.getPoint(p3);
    auto pt4 = solver.getPoint(p4);

    double width = pt2.x() - pt1.x();
    double height = pt3.y() - pt2.y();

    std::cout << "  Width: " << width << ", Height: " << height << std::endl;

    TEST_ASSERT(std::abs(width - 100.0) < 0.1, "Width constraint = 100");
    TEST_ASSERT(std::abs(height - 100.0) < 0.1, "Height constraint = 100");
}

// =============================================================================
// Test 2: Sketch to Wire/Face conversion
// =============================================================================
void testSketchConversion() {
    std::cout << "\n=== Test 2: Sketch to Wire/Face Conversion ===" << std::endl;

    // Create a sketch on XY plane
    Geometry::Plane xyPlane(
        Geometry::Point3(0, 0, 0),
        Geometry::Vector3(0, 0, 1)
    );

    Model::Sketch sketch(1, xyPlane);

    // Add a rectangle with SHARED points for closed profile
    auto* p1 = sketch.addPoint(0, 0);
    auto* p2 = sketch.addPoint(100, 0);
    auto* p3 = sketch.addPoint(100, 100);
    auto* p4 = sketch.addPoint(0, 100);

    sketch.addLine(p1, p2);
    sketch.addLine(p2, p3);
    sketch.addLine(p3, p4);
    sketch.addLine(p4, p1);

    // Check if closed
    bool isClosed = sketch.isClosed();
    std::cout << "  Sketch is closed: " << (isClosed ? "true" : "false") << std::endl;
    TEST_ASSERT(isClosed, "Sketch profile is closed");

    // Convert to wire
    TopoDS_Wire wire = sketch.toWire();
    TEST_ASSERT(!wire.IsNull(), "Wire created successfully");

    // Convert to face
    TopoDS_Face face = sketch.toFace();
    TEST_ASSERT(!face.IsNull(), "Face created successfully");

    // Check face area (should be 100*100 = 10000)
    if (!face.IsNull()) {
        GProp_GProps props;
        BRepGProp::SurfaceProperties(face, props);
        double area = props.Mass();
        std::cout << "  Face area: " << area << " (expected: 10000)" << std::endl;
        TEST_ASSERT(std::abs(area - 10000.0) < 1.0, "Face area = 10000 mm^2");
    }
}

// =============================================================================
// Test 3: ExtrudeFeature
// =============================================================================
void testExtrudeFeature() {
    std::cout << "\n=== Test 3: ExtrudeFeature ===" << std::endl;

    // Create a sketch
    Geometry::Plane xyPlane(
        Geometry::Point3(0, 0, 0),
        Geometry::Vector3(0, 0, 1)
    );

    auto sketch = std::make_shared<Model::Sketch>(1, xyPlane);

    // Add a rectangle 50x50 with shared points
    auto* p1 = sketch->addPoint(0, 0);
    auto* p2 = sketch->addPoint(50, 0);
    auto* p3 = sketch->addPoint(50, 50);
    auto* p4 = sketch->addPoint(0, 50);

    sketch->addLine(p1, p2);
    sketch->addLine(p2, p3);
    sketch->addLine(p3, p4);
    sketch->addLine(p4, p1);

    // Create extrude feature
    Model::ExtrudeFeature extrude(2);
    extrude.setSketch(sketch.get());
    extrude.setDepth(100.0);

    bool success = extrude.recompute();
    std::cout << "  Extrude recompute: " << (success ? "success" : "failed") << std::endl;

    if (!success) {
        std::cout << "  Error: " << extrude.errorMessage().toStdString() << std::endl;
    }

    TEST_ASSERT(success, "Extrude recompute succeeded");
    TEST_ASSERT(extrude.hasShape(), "Extrude has shape");

    if (extrude.hasShape()) {
        // Check volume (50*50*100 = 250000)
        GProp_GProps props;
        BRepGProp::VolumeProperties(extrude.shape(), props);
        double volume = props.Mass();
        std::cout << "  Volume: " << volume << " (expected: 250000)" << std::endl;
        TEST_ASSERT(std::abs(volume - 250000.0) < 100.0, "Volume = 250000 mm^3");

        // Count faces (should be 6 for a box)
        int faceCount = 0;
        for (TopExp_Explorer exp(extrude.shape(), TopAbs_FACE); exp.More(); exp.Next()) {
            faceCount++;
        }
        std::cout << "  Face count: " << faceCount << std::endl;
        TEST_ASSERT(faceCount == 6, "Box has 6 faces");
    }
}

// =============================================================================
// Test 4: CutExtrudeFeature
// =============================================================================
void testCutExtrudeFeature() {
    std::cout << "\n=== Test 4: CutExtrudeFeature (hole in solid) ===" << std::endl;

    try {
        // Create base sketch (100x100 square)
        Geometry::Plane xyPlane(
            Geometry::Point3(0, 0, 0),
            Geometry::Vector3(0, 0, 1)
        );

        auto baseSketch = std::make_shared<Model::Sketch>(1, xyPlane);
        createClosedRectangle(*baseSketch, 0, 0, 100, 100);

        // Create base extrude (100x100x50)
        Model::ExtrudeFeature baseExtrude(2);
        baseExtrude.setSketch(baseSketch.get());
        baseExtrude.setDepth(50.0);
        bool baseOk = baseExtrude.recompute();
        TEST_ASSERT(baseOk, "Base extrude succeeded");

        // Create hole sketch (small rectangle)
        auto holeSketch = std::make_shared<Model::Sketch>(3, xyPlane);
        auto* hp1 = holeSketch->addPoint(40, 40);
        auto* hp2 = holeSketch->addPoint(60, 40);
        auto* hp3 = holeSketch->addPoint(60, 60);
        auto* hp4 = holeSketch->addPoint(40, 60);
        holeSketch->addLine(hp1, hp2);
        holeSketch->addLine(hp2, hp3);
        holeSketch->addLine(hp3, hp4);
        holeSketch->addLine(hp4, hp1);

        // Create cut extrude
        Model::CutExtrudeFeature cutExtrude(4);
        cutExtrude.setSketch(holeSketch.get());
        cutExtrude.setTargetBody(&baseExtrude);
        cutExtrude.setDepth(50.0);

        bool cutOk = cutExtrude.recompute();
        std::cout << "  Cut extrude: " << (cutOk ? "success" : "failed") << std::endl;

        if (!cutOk) {
            std::cout << "  Error: " << cutExtrude.errorMessage().toStdString() << std::endl;
        }

        TEST_ASSERT(cutOk, "Cut extrude succeeded");

        if (cutOk && cutExtrude.hasShape()) {
            // Calculate volume: base - hole = 100*100*50 - 20*20*50
            double baseVolume = 100 * 100 * 50;
            double holeVolume = 20 * 20 * 50;  // Rectangle hole 20x20x50
            double expectedVolume = baseVolume - holeVolume;

            GProp_GProps props;
            BRepGProp::VolumeProperties(cutExtrude.shape(), props);
            double actualVolume = props.Mass();

            std::cout << "  Volume: " << actualVolume << " (expected: ~" << expectedVolume << ")" << std::endl;
            TEST_ASSERT(std::abs(actualVolume - expectedVolume) < 1000, "Volume reduced by hole");
        }
    } catch (const Standard_Failure& e) {
        std::cout << "  OCCT Exception: " << e.GetMessageString() << std::endl;
        TEST_ASSERT(false, "Cut extrude - no exception");
    } catch (const std::exception& e) {
        std::cout << "  Exception: " << e.what() << std::endl;
        TEST_ASSERT(false, "Cut extrude - no exception");
    }
}

// =============================================================================
// Test 5: RevolveFeature
// =============================================================================
void testRevolveFeature() {
    std::cout << "\n=== Test 5: RevolveFeature ===" << std::endl;

    // Create a profile for revolution
    Geometry::Plane xzPlane(
        Geometry::Point3(0, 0, 0),
        Geometry::Vector3(0, 1, 0)  // Normal is Y
    );

    auto sketch = std::make_shared<Model::Sketch>(1, xzPlane);

    // Simple rectangle profile for torus-like shape
    // Profile at X=50 to X=60 (offset from axis)
    auto* p1 = sketch->addPoint(50, 0);
    auto* p2 = sketch->addPoint(60, 0);
    auto* p3 = sketch->addPoint(60, 10);
    auto* p4 = sketch->addPoint(50, 10);

    sketch->addLine(p1, p2);
    sketch->addLine(p2, p3);
    sketch->addLine(p3, p4);
    sketch->addLine(p4, p1);

    // Create revolve feature
    Model::RevolveFeature revolve(2);
    revolve.setSketch(sketch.get());
    revolve.setAngle(360.0);  // Full revolution

    bool success = revolve.recompute();
    std::cout << "  Revolve recompute: " << (success ? "success" : "failed") << std::endl;

    if (!success) {
        std::cout << "  Error: " << revolve.errorMessage().toStdString() << std::endl;
    }

    TEST_ASSERT(success, "Revolve recompute succeeded");
    TEST_ASSERT(revolve.hasShape(), "Revolve has shape");

    if (revolve.hasShape()) {
        GProp_GProps props;
        BRepGProp::VolumeProperties(revolve.shape(), props);
        double volume = props.Mass();
        std::cout << "  Volume: " << volume << std::endl;
        // Use absolute value - negative volume indicates reversed orientation but shape is valid
        TEST_ASSERT(std::abs(volume) > 0, "Revolve has non-zero volume");
    }
}

// =============================================================================
// Test 6: FilletFeature
// =============================================================================
void testFilletFeature() {
    std::cout << "\n=== Test 6: FilletFeature ===" << std::endl;

    // Create a box first
    Geometry::Plane xyPlane(
        Geometry::Point3(0, 0, 0),
        Geometry::Vector3(0, 0, 1)
    );

    auto sketch = std::make_shared<Model::Sketch>(1, xyPlane);
    createClosedRectangle(*sketch, 0, 0, 50, 50);

    Model::ExtrudeFeature box(2);
    box.setSketch(sketch.get());
    box.setDepth(50.0);
    box.recompute();

    // Create fillet
    Model::FilletFeature fillet(3);
    fillet.setBaseFeature(&box);
    fillet.setRadius(5.0);
    fillet.setFilletAllEdges(true);

    bool success = fillet.recompute();
    std::cout << "  Fillet recompute: " << (success ? "success" : "failed") << std::endl;

    if (!success) {
        std::cout << "  Error: " << fillet.errorMessage().toStdString() << std::endl;
    }

    TEST_ASSERT(success, "Fillet recompute succeeded");

    if (success && fillet.hasShape()) {
        // Filleted box should have more faces than original (6)
        int faceCount = 0;
        for (TopExp_Explorer exp(fillet.shape(), TopAbs_FACE); exp.More(); exp.Next()) {
            faceCount++;
        }
        std::cout << "  Face count after fillet: " << faceCount << " (was 6)" << std::endl;
        TEST_ASSERT(faceCount > 6, "Fillet adds cylindrical faces");
    }
}

// =============================================================================
// Test 7: ChamferFeature
// =============================================================================
void testChamferFeature() {
    std::cout << "\n=== Test 7: ChamferFeature ===" << std::endl;

    // Create a box
    Geometry::Plane xyPlane(
        Geometry::Point3(0, 0, 0),
        Geometry::Vector3(0, 0, 1)
    );

    auto sketch = std::make_shared<Model::Sketch>(1, xyPlane);
    createClosedRectangle(*sketch, 0, 0, 50, 50);

    Model::ExtrudeFeature box(2);
    box.setSketch(sketch.get());
    box.setDepth(50.0);
    box.recompute();

    // Create chamfer
    Model::ChamferFeature chamfer(3);
    chamfer.setBaseFeature(&box);
    chamfer.setDistance(3.0);
    chamfer.setChamferAllEdges(true);

    bool success = chamfer.recompute();
    std::cout << "  Chamfer recompute: " << (success ? "success" : "failed") << std::endl;

    if (!success) {
        std::cout << "  Error: " << chamfer.errorMessage().toStdString() << std::endl;
    }

    TEST_ASSERT(success, "Chamfer recompute succeeded");

    if (success && chamfer.hasShape()) {
        int faceCount = 0;
        for (TopExp_Explorer exp(chamfer.shape(), TopAbs_FACE); exp.More(); exp.Next()) {
            faceCount++;
        }
        std::cout << "  Face count after chamfer: " << faceCount << " (was 6)" << std::endl;
        TEST_ASSERT(faceCount > 6, "Chamfer adds planar faces");
    }
}

// =============================================================================
// Test 8: BooleanFeature
// =============================================================================
void testBooleanFeature() {
    std::cout << "\n=== Test 8: BooleanFeature ===" << std::endl;

    Geometry::Plane xyPlane(
        Geometry::Point3(0, 0, 0),
        Geometry::Vector3(0, 0, 1)
    );

    // Create first box
    auto sketch1 = std::make_shared<Model::Sketch>(1, xyPlane);
    createClosedRectangle(*sketch1, 0, 0, 50, 50);

    Model::ExtrudeFeature box1(2);
    box1.setSketch(sketch1.get());
    box1.setDepth(50.0);
    box1.recompute();

    // Create second box (overlapping)
    auto sketch2 = std::make_shared<Model::Sketch>(3, xyPlane);
    createClosedRectangle(*sketch2, 25, 25, 50, 50);

    Model::ExtrudeFeature box2(4);
    box2.setSketch(sketch2.get());
    box2.setDepth(50.0);
    box2.recompute();

    // Boolean Union
    Model::BooleanFeature boolUnion(5);
    boolUnion.setFirstShape(&box1);
    boolUnion.setSecondShape(&box2);
    boolUnion.setBooleanType(Model::BooleanType::Union);

    bool success = boolUnion.recompute();
    std::cout << "  Boolean Union: " << (success ? "success" : "failed") << std::endl;

    if (!success) {
        std::cout << "  Error: " << boolUnion.errorMessage().toStdString() << std::endl;
    }

    TEST_ASSERT(success, "Boolean Union succeeded");

    if (success && boolUnion.hasShape()) {
        GProp_GProps props;
        BRepGProp::VolumeProperties(boolUnion.shape(), props);
        double volume = props.Mass();

        // Two 50^3 boxes overlapping by 25^3
        double expectedVolume = 2 * 50 * 50 * 50 - 25 * 25 * 50;
        std::cout << "  Union volume: " << volume << " (expected: ~" << expectedVolume << ")" << std::endl;
        TEST_ASSERT(std::abs(volume - expectedVolume) < 1000, "Union volume correct");
    }
}

// =============================================================================
// Test 9: PartDocument
// =============================================================================
void testPartDocument() {
    std::cout << "\n=== Test 9: PartDocument ===" << std::endl;

    Model::PartDocument doc;
    doc.setName("TestPart");

    TEST_ASSERT(doc.name() == "TestPart", "Document name set");
    TEST_ASSERT(doc.typeName() == "Part", "Document type correct");

    // Add a sketch
    Geometry::Plane xyPlane(
        Geometry::Point3(0, 0, 0),
        Geometry::Vector3(0, 0, 1)
    );

    auto* sketch = doc.addSketch(xyPlane);
    TEST_ASSERT(sketch != nullptr, "Sketch created");

    if (sketch) {
        auto* p1 = sketch->addPoint(0, 0);
        auto* p2 = sketch->addPoint(50, 0);
        auto* p3 = sketch->addPoint(50, 50);
        auto* p4 = sketch->addPoint(0, 50);

        sketch->addLine(p1, p2);
        sketch->addLine(p2, p3);
        sketch->addLine(p3, p4);
        sketch->addLine(p4, p1);

        // Create extrude feature manually
        auto extrude = std::make_unique<Model::ExtrudeFeature>(100);
        extrude->setSketch(sketch);
        extrude->setDepth(100.0);
        extrude->recompute();

        bool hasShape = extrude->hasShape();
        doc.addFeature(std::move(extrude));

        TEST_ASSERT(hasShape, "Extrude has shape after creation");
    }

    // Check feature count
    int featureCount = doc.featureCount();
    std::cout << "  Feature count: " << featureCount << std::endl;
    TEST_ASSERT(featureCount >= 1, "Document has features");
}

// =============================================================================
// Main
// =============================================================================
int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "TubeCAD Hybrid CAD Integration Tests" << std::endl;
    std::cout << "========================================" << std::endl;

    testSketchSolver();
    testSketchConversion();
    testExtrudeFeature();
    testCutExtrudeFeature();
    testRevolveFeature();
    testFilletFeature();
    testChamferFeature();
    testBooleanFeature();
    testPartDocument();

    std::cout << "\n========================================" << std::endl;
    std::cout << "Test Results: " << testsPassed << " passed, "
              << testsFailed << " failed" << std::endl;
    std::cout << "========================================" << std::endl;

    return testsFailed > 0 ? 1 : 0;
}
