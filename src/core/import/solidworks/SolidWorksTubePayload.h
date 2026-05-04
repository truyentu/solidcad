#pragma once

#include <QString>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <vector>

namespace TubeCAD::Import::SolidWorks {

enum class PayloadSegmentType { Line, Arc };
enum class PayloadCutterSegmentType { Line, Arc, SplinePolyline, Circle };

struct PayloadSegment {
    PayloadSegmentType type = PayloadSegmentType::Line;
    gp_Pnt p1;
    gp_Pnt p2;
    gp_Pnt p3;
    gp_Pnt center;
    gp_Dir normal{0, 0, 1};
    double radiusMm = 0.0;
};

struct PayloadNotchBoundaryLoop {
    QString id;
    QString extraction;
    std::vector<gp_Pnt> points;
};

struct PayloadCutterSegment {
    PayloadCutterSegmentType type = PayloadCutterSegmentType::Line;
    gp_Pnt p1;
    gp_Pnt p2;
    gp_Pnt p3;
    gp_Pnt center;
    gp_Dir normal{0, 0, 1};
    double radiusMm = 0.0;
    std::vector<gp_Pnt> points;
};

struct PayloadCutterContour {
    QString id;
    QString sourceSketch;
    bool closed = false;
    std::vector<PayloadCutterSegment> segments;
};

struct PayloadCutExtrude {
    bool available = false;
    QString sourceFeatureType;
    QString sourceSolidWorksFeature;
    QString endCondition;
    double depthMm = 0.0;
    gp_Dir direction{0, 0, 1};
    QString warning;
    std::vector<PayloadCutterContour> contours;
};

struct PayloadNotch {
    QString id;
    QString sourceFeature;
    QString sourceSketch;
    QString extraction;
    std::vector<PayloadNotchBoundaryLoop> boundaryLoops;
    std::vector<PayloadNotchBoundaryLoop> odBoundaryLoops;
    PayloadCutExtrude cutExtrude;
};

struct SolidWorksTubePayload {
    int schemaVersion = 1;
    QString sourceDocumentPath;
    QString bodyName;
    QString payloadFolder;
    QString stepPath;
    int tubeId = 1;
    QString tubeName;
    double outerDiameterMm = 0.0;
    double wallThicknessMm = 0.0;
    std::vector<PayloadSegment> segments;
    std::vector<PayloadNotch> notches;
};

} // namespace TubeCAD::Import::SolidWorks
