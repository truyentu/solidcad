/**
 * @file test_mainwindow_integration.cpp
 * @brief PartDocument/model integration tests with QApplication; no MainWindow.
 */

#include <QApplication>
#include <iostream>
#include <cassert>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#endif

int testCount = 0;
int passCount = 0;

#define TEST(name) \
    std::cout << "TEST: " << name << "... "; \
    testCount++;

#define PASS() \
    std::cout << "PASS" << std::endl; \
    passCount++;

#define FAIL(msg) \
    std::cout << "FAIL: " << msg << std::endl;

#ifdef TUBECAD_NEW_MODEL
void testCreatePartDocument()
{
    TEST("Create PartDocument");

    TubeCAD::Model::PartDocument doc;
    assert(doc.featureCount() == 0);
    assert(doc.name() == "Untitled");

    PASS();
}

void testAddSketchToDocument()
{
    TEST("Add Sketch to Document");

    TubeCAD::Model::PartDocument doc;

    TubeCAD::Geometry::Plane xyPlane = TubeCAD::Geometry::Plane::XY();

    TubeCAD::Model::Sketch* sketch = doc.addSketch(xyPlane);
    assert(sketch != nullptr);
    assert(doc.sketches().size() == 1);

    PASS();
}

void testFullWorkflow()
{
    TEST("Full Workflow: Sketch -> Extrude");

    // Create document
    TubeCAD::Model::PartDocument doc;

    // Create sketch
    TubeCAD::Geometry::Plane xyPlane = TubeCAD::Geometry::Plane::XY();
    TubeCAD::Model::Sketch* sketch = doc.addSketch(xyPlane);

    // Draw rectangle
    auto* p1 = sketch->addPoint(0, 0);
    auto* p2 = sketch->addPoint(100, 0);
    auto* p3 = sketch->addPoint(100, 50);
    auto* p4 = sketch->addPoint(0, 50);
    sketch->addLine(p1, p2);
    sketch->addLine(p2, p3);
    sketch->addLine(p3, p4);
    sketch->addLine(p4, p1);

    assert(sketch->isClosed());

    // Create extrude
    auto extrude = std::make_unique<TubeCAD::Model::ExtrudeFeature>(1);
    extrude->setSketch(sketch);
    extrude->setDepth(30.0);

    doc.addFeature(std::move(extrude));
    doc.recompute();

    // Verify result
    assert(doc.featureCount() == 1);
    assert(!doc.shape().IsNull());

    PASS();
}
#endif

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

#ifdef TUBECAD_NEW_MODEL
    std::cout << "=== PartDocument Model Integration Tests (no MainWindow) ===" << std::endl;

    testCreatePartDocument();
    testAddSketchToDocument();
    testFullWorkflow();

    std::cout << "=== Results: " << passCount << "/" << testCount << " passed ===" << std::endl;

    return (passCount == testCount) ? 0 : 1;
#else
    std::cout << "TUBECAD_NEW_MODEL not enabled - skipping tests" << std::endl;
    return 0;
#endif
}
