#include <core/import/solidworks/SolidWorksTubePayloadReader.h>
#include <core/import/solidworks/SolidWorksTubePayloadConverter.h>

#include <QFile>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(e) do{if(!(e)){std::cerr<<"FAIL " #e " line "<<__LINE__<<std::endl;return 1;}}while(0)
#define EXPECT_EQ(a,b) do{if(!((a)==(b))){std::cerr<<"FAIL EQ line "<<__LINE__<<std::endl;return 1;}}while(0)
#define EXPECT_NEAR(a,b,t) do{if(std::abs((a)-(b))>(t)){std::cerr<<"FAIL NEAR line "<<__LINE__<<std::endl;return 1;}}while(0)

static bool writeText(const QString& path, const QByteArray& data) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return f.write(data) == data.size();
}

static int testReadsValidPayloadMetadata() {
    using namespace TubeCAD::Import::SolidWorks;

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    EXPECT_TRUE(writeText(dir.filePath("tube_trimmed.step"), "ISO-10303-21;\nEND-ISO-10303-21;\n"));
    EXPECT_TRUE(writeText(dir.filePath("tube_metadata.json"), R"JSON({
      "schemaVersion": 1,
      "source": {"system":"SolidWorks","version":"2025","documentPath":"C:/tmp/tube.SLDPRT","bodyName":"TubeBody"},
      "units": "mm",
      "stepFile": "tube_trimmed.step",
      "tube": {"id": 7, "name": "SW Tube", "outerDiameterMm": 38.1, "wallThicknessMm": 2.0},
      "centerline": [
        {"type":"line","p1":[0,0,0],"p2":[100,0,0]},
        {"type":"arc","p1":[100,0,0],"p2":[135.355339,14.644661,0],"p3":[150,50,0],"center":[100,50,0],"normal":[0,0,1],"radiusMm":50}
      ]
    })JSON"));

    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(payload.has_value());
    EXPECT_EQ(payload->tubeId, 7);
    EXPECT_EQ(payload->tubeName, QStringLiteral("SW Tube"));
    EXPECT_NEAR(payload->outerDiameterMm, 38.1, 1e-9);
    EXPECT_EQ(payload->segments.size(), size_t(2));
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testRejectsMissingMetadata() {
    using namespace TubeCAD::Import::SolidWorks;

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(!payload.has_value());
    EXPECT_TRUE(error.contains("tube_metadata.json", Qt::CaseInsensitive));
    return 0;
}

static int testReadsNotchBoundaryLoops() {
    using namespace TubeCAD::Import::SolidWorks;

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    EXPECT_TRUE(writeText(dir.filePath("tube_trimmed.step"), "ISO-10303-21;\nEND-ISO-10303-21;\n"));
    EXPECT_TRUE(writeText(dir.filePath("tube_metadata.json"), R"JSON({
      "schemaVersion": 1,
      "source": {"system":"SolidWorks","version":"2025","documentPath":"C:/tmp/tube.SLDPRT","bodyName":"ActivePart"},
      "units": "mm",
      "stepFile": "tube_trimmed.step",
      "tube": {"id": 1, "name": "Notched Tube", "outerDiameterMm": 38.1, "wallThicknessMm": 2.0},
      "centerline": [
        {"type":"line","p1":[0,0,0],"p2":[120,0,0]}
      ],
      "notches": [
        {
          "id": "TubeNotch_1",
          "sourceFeature": "TubeNotch_1",
          "sourceSketch": "Sketch14",
          "extraction": "featureCutBoundary",
          "boundaryLoops": [
            {
              "id": "TubeNotch_1_loop_1",
              "extraction": "featureFaceLoop",
              "points": [[60,19.05,0],[60,0,19.05],[60,-19.05,0],[60,0,-19.05]]
            }
          ],
          "profileSegments": [
            {"type":"circle","center":[60,0,0],"normal":[1,0,0],"radiusMm":19.05}
          ]
        }
      ]
    })JSON"));

    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(payload.has_value());
    EXPECT_EQ(payload->notches.size(), size_t(1));
    EXPECT_EQ(payload->notches[0].id, QStringLiteral("TubeNotch_1"));
    EXPECT_EQ(payload->notches[0].sourceFeature, QStringLiteral("TubeNotch_1"));
    EXPECT_EQ(payload->notches[0].boundaryLoops.size(), size_t(1));
    EXPECT_EQ(payload->notches[0].boundaryLoops[0].id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_EQ(payload->notches[0].boundaryLoops[0].points.size(), size_t(4));
    EXPECT_NEAR(payload->notches[0].boundaryLoops[0].points[0].X(), 60.0, 1e-9);
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testReadsPreferredOdBoundaryLoops() {
    using namespace TubeCAD::Import::SolidWorks;

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    EXPECT_TRUE(writeText(dir.filePath("tube_trimmed.step"), "ISO-10303-21;\nEND-ISO-10303-21;\n"));
    EXPECT_TRUE(writeText(dir.filePath("tube_metadata.json"), R"JSON({
      "schemaVersion": 1,
      "source": {"system":"SolidWorks","version":"2025","documentPath":"C:/tmp/tube.SLDPRT","bodyName":"ActivePart"},
      "units": "mm",
      "stepFile": "tube_trimmed.step",
      "tube": {"id": 1, "name": "OD Slot Tube", "outerDiameterMm": 38.1, "wallThicknessMm": 2.0},
      "centerline": [
        {"type":"line","p1":[0,0,0],"p2":[120,0,0]}
      ],
      "notches": [
        {
          "id": "AutoNotch_1",
          "sourceFeature": "AutoNotch_1",
          "sourceSketch": "SketchSlot",
          "extraction": "autoFeatureCutBoundary",
          "boundaryLoops": [
            {
              "id": "AutoNotch_1_loop_mixed",
              "extraction": "featureFaceLoop",
              "points": [[60,17.05,0],[65,0,17.05],[60,-17.05,0]]
            }
          ],
          "odBoundaryLoops": [
            {
              "id": "AutoNotch_1_od_loop_1",
              "extraction": "odAdjacentFaceLoop",
              "points": [[50,19.05,0],[60,0,19.05],[70,-19.05,0],[80,0,-19.05]]
            }
          ],
          "profileSegments": []
        }
      ]
    })JSON"));

    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(payload.has_value());
    EXPECT_EQ(payload->notches.size(), size_t(1));
    EXPECT_EQ(payload->notches[0].boundaryLoops.size(), size_t(1));
    EXPECT_EQ(payload->notches[0].odBoundaryLoops.size(), size_t(1));
    EXPECT_EQ(payload->notches[0].odBoundaryLoops[0].id, QStringLiteral("AutoNotch_1_od_loop_1"));
    EXPECT_EQ(payload->notches[0].odBoundaryLoops[0].points.size(), size_t(4));
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testReadsCutExtrudeCutterContour() {
    using namespace TubeCAD::Import::SolidWorks;

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    EXPECT_TRUE(writeText(dir.filePath("tube_trimmed.step"), "ISO-10303-21;\nEND-ISO-10303-21;\n"));
    EXPECT_TRUE(writeText(dir.filePath("tube_metadata.json"), R"JSON({
      "schemaVersion": 1,
      "source": {"system":"SolidWorks","version":"2025","documentPath":"C:/tmp/tube.SLDPRT","bodyName":"ActivePart"},
      "units": "mm",
      "stepFile": "tube_trimmed.step",
      "tube": {"id": 1, "name": "Slot Cutter Tube", "outerDiameterMm": 38.1, "wallThicknessMm": 2.0},
      "centerline": [
        {"type":"line","p1":[0,0,0],"p2":[120,0,0]}
      ],
      "notches": [
        {
          "id": "AutoNotch_slot",
          "sourceFeature": "AutoNotch_slot",
          "sourceSketch": "SketchSlot",
          "extraction": "autoFeatureCutBoundary",
          "boundaryLoops": [],
          "odBoundaryLoops": [],
          "cutExtrude": {
            "available": true,
            "sourceFeatureType": "ICE",
            "sourceSolidWorksFeature": "Cut-Extrude3",
            "depthMm": 100.0,
            "direction": [0,0,-1],
            "endCondition": "blind",
            "contours": [
              {
                "id": "AutoNotch_slot_contour_1",
                "closed": true,
                "sourceSketch": "SketchSlot",
                "segments": [
                  {"type":"line","p1":[50,5,0],"p2":[70,5,0]},
                  {"type":"arc","p1":[70,5,0],"p2":[75,0,0],"p3":[70,-5,0],"center":[70,0,0],"normal":[0,0,1],"radiusMm":5},
                  {"type":"line","p1":[70,-5,0],"p2":[50,-5,0]},
                  {"type":"arc","p1":[50,-5,0],"p2":[45,0,0],"p3":[50,5,0],"center":[50,0,0],"normal":[0,0,1],"radiusMm":5}
                ]
              }
            ],
            "diagnostics": {"accessSelectionsOk": true, "contourCount": 1, "exportedContourCount": 1, "warning": ""}
          },
          "profileSegments": []
        }
      ]
    })JSON"));

    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(payload.has_value());
    EXPECT_EQ(payload->notches.size(), size_t(1));
    EXPECT_TRUE(payload->notches[0].cutExtrude.available);
    EXPECT_EQ(payload->notches[0].cutExtrude.contours.size(), size_t(1));
    EXPECT_TRUE(payload->notches[0].cutExtrude.contours[0].closed);
    EXPECT_EQ(payload->notches[0].cutExtrude.contours[0].segments.size(), size_t(4));
    EXPECT_EQ(payload->notches[0].cutExtrude.contours[0].segments[1].type, PayloadCutterSegmentType::Arc);
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testConvertsPayloadToTubeMember() {
    using namespace TubeCAD::Import::SolidWorks;

    SolidWorksTubePayload payload;
    payload.tubeId = 42;
    payload.tubeName = QStringLiteral("Converted Tube");
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;

    PayloadSegment line;
    line.type = PayloadSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(100, 0, 0);
    payload.segments.push_back(line);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(tube.has_value());
    EXPECT_EQ(tube->id, 42);
    EXPECT_EQ(tube->name, QStringLiteral("Converted Tube"));
    EXPECT_EQ(tube->builderSegments.size(), size_t(1));
    EXPECT_TRUE(tube->explicitNotchLoops.empty());
    EXPECT_TRUE(tube->isBuilt);
    EXPECT_TRUE(tube->isTrimmed);
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testConvertsNotchBoundaryLoopsToTubeMember() {
    using namespace TubeCAD::Import::SolidWorks;

    SolidWorksTubePayload payload;
    payload.tubeId = 44;
    payload.tubeName = QStringLiteral("Notched Converted Tube");
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;

    PayloadSegment line;
    line.type = PayloadSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(120, 0, 0);
    payload.segments.push_back(line);

    PayloadNotch notch;
    notch.id = QStringLiteral("TubeNotch_1");
    notch.sourceFeature = QStringLiteral("TubeNotch_1");
    PayloadNotchBoundaryLoop loop;
    loop.id = QStringLiteral("TubeNotch_1_loop_1");
    loop.points = {gp_Pnt(60, 19.05, 0), gp_Pnt(60, 0, 19.05), gp_Pnt(60, -19.05, 0)};
    notch.boundaryLoops.push_back(loop);
    payload.notches.push_back(notch);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(tube.has_value());
    EXPECT_EQ(tube->explicitNotchLoops.size(), size_t(1));
    EXPECT_EQ(tube->explicitNotchLoops[0].id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_EQ(tube->explicitNotchLoops[0].sourceFeature, QStringLiteral("TubeNotch_1"));
    EXPECT_EQ(tube->explicitNotchLoops[0].points.size(), size_t(3));
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testConvertsOdBoundaryLoopsBeforeLegacyBoundaryLoops() {
    using namespace TubeCAD::Import::SolidWorks;

    SolidWorksTubePayload payload;
    payload.tubeId = 45;
    payload.tubeName = QStringLiteral("OD Preferred Tube");
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;

    PayloadSegment line;
    line.type = PayloadSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(120, 0, 0);
    payload.segments.push_back(line);

    PayloadNotch notch;
    notch.id = QStringLiteral("AutoNotch_1");
    notch.sourceFeature = QStringLiteral("AutoNotch_1");

    PayloadNotchBoundaryLoop legacy;
    legacy.id = QStringLiteral("AutoNotch_1_mixed_loop");
    legacy.points = {gp_Pnt(60, 17.05, 0), gp_Pnt(60, 0, 17.05), gp_Pnt(60, -17.05, 0)};
    notch.boundaryLoops.push_back(legacy);

    PayloadNotchBoundaryLoop od;
    od.id = QStringLiteral("AutoNotch_1_od_loop_1");
    od.points = {gp_Pnt(50, 19.05, 0), gp_Pnt(60, 0, 19.05), gp_Pnt(70, -19.05, 0), gp_Pnt(80, 0, -19.05)};
    notch.odBoundaryLoops.push_back(od);

    payload.notches.push_back(notch);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(tube.has_value());
    EXPECT_EQ(tube->explicitNotchLoops.size(), size_t(2));
    EXPECT_EQ(tube->explicitNotchLoops[0].id, QStringLiteral("AutoNotch_1_od_loop_1"));
    EXPECT_EQ(tube->explicitNotchLoops[0].points.size(), size_t(4));
    EXPECT_EQ(tube->explicitNotchLoops[1].id, QStringLiteral("AutoNotch_1_mixed_loop__legacy"));
    EXPECT_TRUE(tube->explicitNotchLoops[1].extraction.startsWith(QStringLiteral("legacyFallback:")));
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testConvertsCutExtrudeIntentToTubeMember() {
    using namespace TubeCAD::Import::SolidWorks;

    SolidWorksTubePayload payload;
    payload.tubeId = 46;
    payload.tubeName = QStringLiteral("Cut Intent Tube");
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;

    PayloadSegment line;
    line.type = PayloadSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(120, 0, 0);
    payload.segments.push_back(line);

    PayloadNotch notch;
    notch.id = QStringLiteral("AutoNotch_slot");
    notch.sourceFeature = QStringLiteral("AutoNotch_slot");
    notch.cutExtrude.available = true;
    notch.cutExtrude.sourceSolidWorksFeature = QStringLiteral("Cut-Extrude3");
    notch.cutExtrude.endCondition = QStringLiteral("blind");
    notch.cutExtrude.depthMm = 100.0;
    notch.cutExtrude.direction = gp_Dir(0, 0, -1);

    PayloadCutterContour contour;
    contour.id = QStringLiteral("AutoNotch_slot_contour_1");
    contour.sourceSketch = QStringLiteral("SketchSlot");
    contour.closed = true;

    PayloadCutterSegment segment;
    segment.type = PayloadCutterSegmentType::Line;
    segment.p1 = gp_Pnt(50, 5, 0);
    segment.p2 = gp_Pnt(70, 5, 0);
    contour.segments.push_back(segment);

    notch.cutExtrude.contours.push_back(contour);
    payload.notches.push_back(notch);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(tube.has_value());
    EXPECT_EQ(tube->explicitCutExtrudes.size(), size_t(1));
    EXPECT_EQ(tube->explicitCutExtrudes[0].sourceFeature, QStringLiteral("AutoNotch_slot"));
    EXPECT_EQ(tube->explicitCutExtrudes[0].sourceSolidWorksFeature, QStringLiteral("Cut-Extrude3"));
    EXPECT_EQ(tube->explicitCutExtrudes[0].contours.size(), size_t(1));
    EXPECT_EQ(tube->explicitCutExtrudes[0].contours[0].segments.size(), size_t(1));
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testConvertsUnorderedPayloadToConnectedTubeMember() {
    using namespace TubeCAD::Import::SolidWorks;

    SolidWorksTubePayload payload;
    payload.tubeId = 43;
    payload.tubeName = QStringLiteral("Unordered Tube");
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;

    PayloadSegment arc;
    arc.type = PayloadSegmentType::Arc;
    arc.p1 = gp_Pnt(100, 50, 0);
    arc.p2 = gp_Pnt(85.355339, 14.644661, 0);
    arc.p3 = gp_Pnt(50, 0, 0);
    arc.center = gp_Pnt(100, 0, 0);
    arc.normal = gp_Dir(0, 0, 1);
    arc.radiusMm = 50.0;
    payload.segments.push_back(arc);

    PayloadSegment leftLine;
    leftLine.type = PayloadSegmentType::Line;
    leftLine.p1 = gp_Pnt(0, 0, 0);
    leftLine.p2 = gp_Pnt(50, 0, 0);
    payload.segments.push_back(leftLine);

    PayloadSegment rightLine;
    rightLine.type = PayloadSegmentType::Line;
    rightLine.p1 = gp_Pnt(100, 50, 0);
    rightLine.p2 = gp_Pnt(150, 50, 0);
    payload.segments.push_back(rightLine);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(tube.has_value());
    EXPECT_EQ(tube->builderSegments.size(), size_t(3));
    EXPECT_NEAR(tube->builderSegments[0].p1.X(), 0.0, 1e-9);
    EXPECT_NEAR(tube->builderSegments[0].p2.X(), 50.0, 1e-9);
    EXPECT_TRUE(tube->builderSegments[1].type == CenterlineSegmentType::Arc);
    EXPECT_NEAR(tube->builderSegments[1].p1.X(), 50.0, 1e-9);
    EXPECT_NEAR(tube->builderSegments[1].p3.X(), 100.0, 1e-9);
    EXPECT_NEAR(tube->builderSegments[2].p1.X(), 100.0, 1e-9);
    EXPECT_NEAR(tube->builderSegments[2].p2.X(), 150.0, 1e-9);
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testRejectsDisconnectedPayloadCenterline() {
    using namespace TubeCAD::Import::SolidWorks;

    SolidWorksTubePayload payload;
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;

    PayloadSegment first;
    first.type = PayloadSegmentType::Line;
    first.p1 = gp_Pnt(0, 0, 0);
    first.p2 = gp_Pnt(50, 0, 0);
    payload.segments.push_back(first);

    PayloadSegment second;
    second.type = PayloadSegmentType::Line;
    second.p1 = gp_Pnt(100, 0, 0);
    second.p2 = gp_Pnt(150, 0, 0);
    payload.segments.push_back(second);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(!tube.has_value());
    EXPECT_TRUE(error.contains("connected", Qt::CaseInsensitive));
    return 0;
}

static int testImportStepRejectsInvalidStep() {
    using namespace TubeCAD::Import::SolidWorks;

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    const QString stepPath = dir.filePath("bad.step");
    EXPECT_TRUE(writeText(stepPath, "not a step file"));

    SolidWorksTubePayloadReader reader;
    QString error;
    TopoDS_Shape shape = reader.importStepShape(stepPath, error);
    EXPECT_TRUE(shape.IsNull());
    EXPECT_TRUE(error.contains("STEP", Qt::CaseInsensitive));
    return 0;
}

int main() {
    EXPECT_EQ(testReadsValidPayloadMetadata(), 0);
    EXPECT_EQ(testRejectsMissingMetadata(), 0);
    EXPECT_EQ(testReadsNotchBoundaryLoops(), 0);
    EXPECT_EQ(testReadsPreferredOdBoundaryLoops(), 0);
    EXPECT_EQ(testReadsCutExtrudeCutterContour(), 0);
    EXPECT_EQ(testConvertsPayloadToTubeMember(), 0);
    EXPECT_EQ(testConvertsNotchBoundaryLoopsToTubeMember(), 0);
    EXPECT_EQ(testConvertsOdBoundaryLoopsBeforeLegacyBoundaryLoops(), 0);
    EXPECT_EQ(testConvertsCutExtrudeIntentToTubeMember(), 0);
    EXPECT_EQ(testConvertsUnorderedPayloadToConnectedTubeMember(), 0);
    EXPECT_EQ(testRejectsDisconnectedPayloadCenterline(), 0);
    EXPECT_EQ(testImportStepRejectsInvalidStep(), 0);
    std::cout << "SolidWorks tube payload tests passed" << std::endl;
    return 0;
}
