/**
 * @file TubeBuilder.cpp
 * @brief OCCT-based tube/pipe builder implementation
 */

#include "TubeBuilder.h"

// OCCT Kernel
#include <gp_Vec.hxx>
#include <gp_Dir.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>

// OCCT Geometry
#include <Geom_TrimmedCurve.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GC_MakeSegment.hxx>

// OCCT Topology
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <BRep_Tool.hxx>

// OCCT Build API
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>

// OCCT Compound building
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>

// OCCT Transform
#include <gp_Trsf.hxx>
#include <BRepBuilderAPI_Transform.hxx>

// OCCT Analysis
#include <BRepAdaptor_CompCurve.hxx>
#include <BRepLProp_CLProps.hxx>

// OCCT Data Exchange
#include <STEPControl_Writer.hxx>
#include <Interface_Static.hxx>

#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================
// Implementation Details
// ============================================================

struct TubeBuilder::Impl {
    // Configuration
    double outerDiameter = 50.0;      // mm
    double wallThickness = 2.0;       // mm
    double defaultBendRadius = 75.0;  // mm (1.5D typical)

    // Input data
    std::vector<BendNode> nodes;

    // Build results
    TopoDS_Wire centerlineWire;
    TopoDS_Shape solidPipeShape;

    // State
    std::string lastError;
    gp_Pnt lastPT;  // Last tangent point for wire building

    // Helper functions
    std::pair<gp_Pnt, gp_Pnt> calculateTangentPoints(
        const gp_Pnt& prev, const gp_Pnt& pi, const gp_Pnt& next, double radius);

    TopoDS_Edge createStraightEdge(const gp_Pnt& p1, const gp_Pnt& p2);
    TopoDS_Edge createArcEdge(const gp_Pnt& start, const gp_Pnt& pi,
                               const gp_Pnt& end, double radius);

    double calculateBendAngle(const gp_Pnt& prev, const gp_Pnt& pi, const gp_Pnt& next);
};

// ============================================================
// Constructor / Destructor
// ============================================================

TubeBuilder::TubeBuilder() : m_impl(std::make_unique<Impl>()) {}
TubeBuilder::~TubeBuilder() = default;

// ============================================================
// Configuration
// ============================================================

void TubeBuilder::setOuterDiameter(double diameter) {
    m_impl->outerDiameter = diameter;
}

void TubeBuilder::setWallThickness(double thickness) {
    m_impl->wallThickness = thickness;
}

void TubeBuilder::setDefaultBendRadius(double radius) {
    m_impl->defaultBendRadius = radius;
}

double TubeBuilder::outerDiameter() const { return m_impl->outerDiameter; }
double TubeBuilder::wallThickness() const { return m_impl->wallThickness; }
double TubeBuilder::defaultBendRadius() const { return m_impl->defaultBendRadius; }

// ============================================================
// Node Management
// ============================================================

void TubeBuilder::addNode(const BendNode& node) {
    m_impl->nodes.push_back(node);
}

void TubeBuilder::addNode(double x, double y, double z, double bendRadius) {
    m_impl->nodes.emplace_back(x, y, z, bendRadius);
}

void TubeBuilder::insertNode(size_t index, const BendNode& node) {
    if (index <= m_impl->nodes.size()) {
        m_impl->nodes.insert(m_impl->nodes.begin() + index, node);
    }
}

void TubeBuilder::updateNode(size_t index, const BendNode& node) {
    if (index < m_impl->nodes.size()) {
        m_impl->nodes[index] = node;
    }
}

void TubeBuilder::removeNode(size_t index) {
    if (index < m_impl->nodes.size()) {
        m_impl->nodes.erase(m_impl->nodes.begin() + index);
    }
}

void TubeBuilder::clearNodes() {
    m_impl->nodes.clear();
    m_impl->centerlineWire.Nullify();
    m_impl->solidPipeShape.Nullify();
}

size_t TubeBuilder::nodeCount() const { return m_impl->nodes.size(); }

const BendNode& TubeBuilder::node(size_t index) const {
    return m_impl->nodes.at(index);
}

const std::vector<BendNode>& TubeBuilder::nodes() const {
    return m_impl->nodes;
}

// ============================================================
// Build Centerline (Line-Arc-Line Algorithm)
// ============================================================

bool TubeBuilder::buildCenterline() {
    m_impl->lastError.clear();
    m_impl->centerlineWire.Nullify();

    if (m_impl->nodes.size() < 2) {
        m_impl->lastError = "Need at least 2 nodes to build centerline";
        return false;
    }

    try {
        BRepBuilderAPI_MakeWire wireBuilder;

        // Special case: only 2 points = straight line
        if (m_impl->nodes.size() == 2) {
            TopoDS_Edge edge = m_impl->createStraightEdge(
                m_impl->nodes[0].position,
                m_impl->nodes[1].position);
            wireBuilder.Add(edge);
            m_impl->centerlineWire = wireBuilder.Wire();
            return true;
        }

        // General case: Line-Arc-Line pattern
        for (size_t i = 0; i < m_impl->nodes.size(); ++i) {
            const auto& currNode = m_impl->nodes[i];

            if (i == 0) {
                // First node: calculate first straight segment
                const auto& nextNode = m_impl->nodes[1];
                const auto& afterNode = m_impl->nodes[2];

                double radius = nextNode.bendRadius > 0 ?
                    nextNode.bendRadius : m_impl->defaultBendRadius;

                auto [pc, pt] = m_impl->calculateTangentPoints(
                    currNode.position, nextNode.position, afterNode.position, radius);

                // Straight from start to PC
                TopoDS_Edge straightEdge = m_impl->createStraightEdge(
                    currNode.position, pc);
                wireBuilder.Add(straightEdge);

                // Arc from PC to PT
                TopoDS_Edge arcEdge = m_impl->createArcEdge(
                    pc, nextNode.position, pt, radius);
                wireBuilder.Add(arcEdge);

                m_impl->lastPT = pt;
            }
            else if (i == m_impl->nodes.size() - 1) {
                // Last node: straight from previous PT to end
                TopoDS_Edge edge = m_impl->createStraightEdge(
                    m_impl->lastPT, currNode.position);
                wireBuilder.Add(edge);
            }
            else if (i > 1) {
                // Middle nodes: straight + arc
                const auto& nextNode = m_impl->nodes[i + 1];

                double radius = currNode.bendRadius > 0 ?
                    currNode.bendRadius : m_impl->defaultBendRadius;

                auto [pc, pt] = m_impl->calculateTangentPoints(
                    m_impl->lastPT, currNode.position, nextNode.position, radius);

                // Straight from previous PT to current PC
                TopoDS_Edge straightEdge = m_impl->createStraightEdge(
                    m_impl->lastPT, pc);
                wireBuilder.Add(straightEdge);

                // Arc
                TopoDS_Edge arcEdge = m_impl->createArcEdge(
                    pc, currNode.position, pt, radius);
                wireBuilder.Add(arcEdge);

                m_impl->lastPT = pt;
            }
        }

        if (!wireBuilder.IsDone()) {
            m_impl->lastError = "Failed to build wire: " +
                std::to_string(wireBuilder.Error());
            return false;
        }

        m_impl->centerlineWire = wireBuilder.Wire();
        return true;

    } catch (const Standard_Failure& e) {
        m_impl->lastError = std::string("OCCT Exception: ") + e.GetMessageString();
        return false;
    } catch (const std::exception& e) {
        m_impl->lastError = std::string("Exception: ") + e.what();
        return false;
    }
}

// ============================================================
// Build Centerline from Segments (for SegmentManager integration)
// ============================================================

bool TubeBuilder::buildCenterlineFromSegments(const std::vector<CenterlineSegment>& segments) {
    m_impl->lastError.clear();
    m_impl->centerlineWire.Nullify();

    if (segments.empty()) {
        m_impl->lastError = "No segments provided";
        return false;
    }

    try {
        BRepBuilderAPI_MakeWire wireBuilder;

        for (const auto& seg : segments) {
            if (seg.type == CenterlineSegmentType::Line) {
                // Create straight edge
                if (seg.p1.Distance(seg.p2) < 1e-6) continue;  // Skip degenerate

                Handle(Geom_TrimmedCurve) lineCurve = GC_MakeSegment(seg.p1, seg.p2);
                TopoDS_Edge lineEdge = BRepBuilderAPI_MakeEdge(lineCurve);
                wireBuilder.Add(lineEdge);
            }
            else if (seg.type == CenterlineSegmentType::Arc) {
                // Create arc through 3 points
                if (seg.p1.Distance(seg.p2) < 1e-6 || seg.p2.Distance(seg.p3) < 1e-6) continue;

                try {
                    GC_MakeArcOfCircle arcMaker(seg.p1, seg.p2, seg.p3);
                    if (arcMaker.IsDone()) {
                        Handle(Geom_TrimmedCurve) arcCurve = arcMaker.Value();
                        TopoDS_Edge arcEdge = BRepBuilderAPI_MakeEdge(arcCurve);
                        wireBuilder.Add(arcEdge);
                    } else {
                        // Arc construction failed, try as two line segments
                        Handle(Geom_TrimmedCurve) line1 = GC_MakeSegment(seg.p1, seg.p2);
                        Handle(Geom_TrimmedCurve) line2 = GC_MakeSegment(seg.p2, seg.p3);
                        wireBuilder.Add(BRepBuilderAPI_MakeEdge(line1));
                        wireBuilder.Add(BRepBuilderAPI_MakeEdge(line2));
                    }
                } catch (...) {
                    // Arc through 3 collinear points - use lines instead
                    Handle(Geom_TrimmedCurve) line1 = GC_MakeSegment(seg.p1, seg.p2);
                    Handle(Geom_TrimmedCurve) line2 = GC_MakeSegment(seg.p2, seg.p3);
                    wireBuilder.Add(BRepBuilderAPI_MakeEdge(line1));
                    wireBuilder.Add(BRepBuilderAPI_MakeEdge(line2));
                }
            }
        }

        if (!wireBuilder.IsDone()) {
            m_impl->lastError = "Failed to build wire from segments";
            return false;
        }

        m_impl->centerlineWire = wireBuilder.Wire();
        return true;

    } catch (const Standard_Failure& e) {
        m_impl->lastError = std::string("OCCT Exception: ") + e.GetMessageString();
        return false;
    } catch (const std::exception& e) {
        m_impl->lastError = std::string("Exception: ") + e.what();
        return false;
    }
}

// ============================================================
// Build Solid Pipe
// ============================================================

bool TubeBuilder::buildSolidPipe() {
    m_impl->lastError.clear();
    m_impl->solidPipeShape.Nullify();

    if (m_impl->centerlineWire.IsNull()) {
        m_impl->lastError = "Centerline not built. Call buildCenterline() first.";
        return false;
    }

    try {
        // Get tangent direction at start of wire
        BRepAdaptor_CompCurve curve(m_impl->centerlineWire);
        gp_Pnt startPoint;
        gp_Vec startTangent;
        curve.D1(curve.FirstParameter(), startPoint, startTangent);

        // Create circular profile perpendicular to wire
        gp_Dir tangentDir(startTangent);
        gp_Ax2 profileAxis(startPoint, tangentDir);

        double outerRadius = m_impl->outerDiameter / 2.0;

        // Create outer circle profile
        gp_Circ outerCircle(profileAxis, outerRadius);
        TopoDS_Edge outerEdge = BRepBuilderAPI_MakeEdge(outerCircle);
        TopoDS_Wire profileWire = BRepBuilderAPI_MakeWire(outerEdge);
        TopoDS_Face profileFace = BRepBuilderAPI_MakeFace(profileWire);

        // Sweep profile along centerline
        BRepOffsetAPI_MakePipe pipeMaker(m_impl->centerlineWire, profileFace);
        pipeMaker.Build();

        if (!pipeMaker.IsDone()) {
            m_impl->lastError = "MakePipe failed";
            return false;
        }

        m_impl->solidPipeShape = pipeMaker.Shape();
        return true;

    } catch (const Standard_Failure& e) {
        m_impl->lastError = std::string("OCCT Exception: ") + e.GetMessageString();
        return false;
    } catch (const std::exception& e) {
        m_impl->lastError = std::string("Exception: ") + e.what();
        return false;
    }
}

// ============================================================
// Build Solid Pipe from Segments (using BRepOffsetAPI_MakePipe)
// This creates SURFACE_OF_REVOLUTION for bends - compatible with YBC converter
// ============================================================

bool TubeBuilder::buildSolidPipeFromSegments(const std::vector<CenterlineSegment>& segments) {
    m_impl->lastError.clear();
    m_impl->solidPipeShape.Nullify();

    if (segments.empty()) {
        m_impl->lastError = "No segments provided";
        return false;
    }

    try {
        // Step 1: Build centerline wire from segments
        BRepBuilderAPI_MakeWire wireBuilder;

        for (const auto& seg : segments) {
            if (seg.type == CenterlineSegmentType::Line) {
                // Create straight edge
                if (seg.p1.Distance(seg.p2) < 1e-6) continue;  // Skip degenerate

                Handle(Geom_TrimmedCurve) lineCurve = GC_MakeSegment(seg.p1, seg.p2);
                TopoDS_Edge lineEdge = BRepBuilderAPI_MakeEdge(lineCurve);
                wireBuilder.Add(lineEdge);
            }
            else if (seg.type == CenterlineSegmentType::Arc) {
                // Create arc through 3 points (p1, p2=mid, p3)
                if (seg.p1.Distance(seg.p2) < 1e-6 || seg.p2.Distance(seg.p3) < 1e-6) continue;

                try {
                    GC_MakeArcOfCircle arcMaker(seg.p1, seg.p2, seg.p3);
                    if (arcMaker.IsDone()) {
                        Handle(Geom_TrimmedCurve) arcCurve = arcMaker.Value();
                        TopoDS_Edge arcEdge = BRepBuilderAPI_MakeEdge(arcCurve);
                        wireBuilder.Add(arcEdge);
                    } else {
                        // Arc construction failed, fallback to two line segments
                        Handle(Geom_TrimmedCurve) line1 = GC_MakeSegment(seg.p1, seg.p2);
                        Handle(Geom_TrimmedCurve) line2 = GC_MakeSegment(seg.p2, seg.p3);
                        wireBuilder.Add(BRepBuilderAPI_MakeEdge(line1));
                        wireBuilder.Add(BRepBuilderAPI_MakeEdge(line2));
                    }
                } catch (...) {
                    // Arc through 3 collinear points - use lines instead
                    Handle(Geom_TrimmedCurve) line1 = GC_MakeSegment(seg.p1, seg.p2);
                    Handle(Geom_TrimmedCurve) line2 = GC_MakeSegment(seg.p2, seg.p3);
                    wireBuilder.Add(BRepBuilderAPI_MakeEdge(line1));
                    wireBuilder.Add(BRepBuilderAPI_MakeEdge(line2));
                }
            }
        }

        if (!wireBuilder.IsDone()) {
            m_impl->lastError = "Failed to build centerline wire from segments";
            return false;
        }

        TopoDS_Wire centerlineWire = wireBuilder.Wire();

        // Step 2: Get tangent direction at start of wire
        BRepAdaptor_CompCurve curve(centerlineWire);
        gp_Pnt startPoint;
        gp_Vec startTangent;
        curve.D1(curve.FirstParameter(), startPoint, startTangent);

        // Step 3: Create circular profile perpendicular to wire at start point
        gp_Dir tangentDir(startTangent);
        gp_Ax2 profileAxis(startPoint, tangentDir);

        double outerRadius = m_impl->outerDiameter / 2.0;

        // Create outer circle profile
        gp_Circ outerCircle(profileAxis, outerRadius);
        TopoDS_Edge outerEdge = BRepBuilderAPI_MakeEdge(outerCircle);
        TopoDS_Wire profileWire = BRepBuilderAPI_MakeWire(outerEdge);
        TopoDS_Face profileFace = BRepBuilderAPI_MakeFace(profileWire);

        // Step 4: Sweep profile along centerline using MakePipe
        BRepOffsetAPI_MakePipe pipeMaker(centerlineWire, profileFace);
        pipeMaker.Build();

        if (!pipeMaker.IsDone()) {
            m_impl->lastError = "MakePipe failed";
            return false;
        }

        m_impl->solidPipeShape = pipeMaker.Shape();
        return true;

    } catch (const Standard_Failure& e) {
        m_impl->lastError = std::string("OCCT Exception: ") + e.GetMessageString();
        return false;
    } catch (const std::exception& e) {
        m_impl->lastError = std::string("Exception: ") + e.what();
        return false;
    }
}

// ============================================================
// Validation
// ============================================================

bool TubeBuilder::validate() const {
    if (m_impl->nodes.size() < 2) return false;
    if (m_impl->centerlineWire.IsNull()) return false;
    return true;
}

// ============================================================
// Results
// ============================================================

TopoDS_Wire TubeBuilder::centerline() const {
    return m_impl->centerlineWire;
}

TopoDS_Shape TubeBuilder::solidPipe() const {
    return m_impl->solidPipeShape;
}

// ============================================================
// LRA Calculation
// ============================================================

std::vector<LRARecord> TubeBuilder::calculateLRA() const {
    std::vector<LRARecord> records;

    if (m_impl->nodes.size() < 3) {
        // No bends = no LRA data
        return records;
    }

    gp_Vec prevNormal;
    bool hasFirstBend = false;

    for (size_t i = 1; i < m_impl->nodes.size() - 1; ++i) {
        const auto& prev = m_impl->nodes[i - 1];
        const auto& curr = m_impl->nodes[i];
        const auto& next = m_impl->nodes[i + 1];

        LRARecord record;
        record.bendIndex = static_cast<int>(i);
        record.clr = curr.bendRadius > 0 ? curr.bendRadius : m_impl->defaultBendRadius;

        // Vectors
        gp_Vec v1(curr.position, prev.position);
        gp_Vec v2(curr.position, next.position);

        if (v1.Magnitude() < 1e-6 || v2.Magnitude() < 1e-6) continue;

        v1.Normalize();
        v2.Normalize();

        // Bend angle (complementary angle)
        double alpha = v1.Angle(v2);
        record.angle = 180.0 - (alpha * 180.0 / M_PI);

        // Length: distance from previous point to tangent point
        double T = record.clr * std::tan(alpha / 2.0);
        record.length = prev.position.Distance(curr.position) - T;

        // Adjust for previous bend's tangent
        if (i > 1) {
            const auto& prevPrev = m_impl->nodes[i - 2];
            gp_Vec vPrev(prev.position, prevPrev.position);
            if (vPrev.Magnitude() > 1e-6) {
                vPrev.Normalize();
                double prevAlpha = v1.Reversed().Angle(vPrev);
                double prevRadius = prev.bendRadius > 0 ?
                    prev.bendRadius : m_impl->defaultBendRadius;
                double prevT = prevRadius * std::tan(prevAlpha / 2.0);
                record.length -= prevT;
            }
        }

        // Rotation angle (angle between bend planes)
        gp_Vec currentNormal = v1.Crossed(v2);

        if (hasFirstBend && currentNormal.Magnitude() > 1e-6) {
            currentNormal.Normalize();
            double dotProduct = prevNormal.Dot(currentNormal);
            dotProduct = std::max(-1.0, std::min(1.0, dotProduct));

            gp_Vec crossProduct = prevNormal.Crossed(currentNormal);
            double sign = crossProduct.Dot(v1) >= 0 ? 1.0 : -1.0;

            record.rotation = sign * std::acos(dotProduct) * 180.0 / M_PI;
        } else {
            record.rotation = 0.0;
            hasFirstBend = true;
        }

        if (currentNormal.Magnitude() > 1e-6) {
            prevNormal = currentNormal.Normalized();
        }

        records.push_back(record);
    }

    return records;
}

// ============================================================
// Export STEP
// ============================================================

bool TubeBuilder::exportSTEP(const std::string& filename) const {
    if (m_impl->solidPipeShape.IsNull()) {
        m_impl->lastError = "No solid pipe to export. Call buildSolidPipe() first.";
        return false;
    }

    try {
        // Set STEP AP203 schema for tube bending CNC compatibility
        // AP203 = CONFIG_CONTROL_DESIGN (standard for manufacturing)
        // AP214 = AUTOMOTIVE_DESIGN (OpenCASCADE default)
        // MUST set schema BEFORE creating writer or call Model(Standard_True) after
        Interface_Static::SetCVal("write.step.schema", "AP203");
        Interface_Static::SetCVal("write.step.unit", "MM");
        Interface_Static::SetIVal("write.step.assembly", 0);

        STEPControl_Writer writer;

        // CRITICAL: Rebuild model with new schema settings
        // Without this call, schema change will NOT be applied
        writer.Model(Standard_True);

        IFSelect_ReturnStatus status = writer.Transfer(
            m_impl->solidPipeShape,
            STEPControl_AsIs);

        if (status != IFSelect_RetDone) {
            m_impl->lastError = "STEP transfer failed";
            return false;
        }

        status = writer.Write(filename.c_str());
        if (status != IFSelect_RetDone) {
            m_impl->lastError = "STEP write failed";
            return false;
        }

        return true;

    } catch (const Standard_Failure& e) {
        m_impl->lastError = std::string("STEP export error: ") + e.GetMessageString();
        return false;
    }
}

// ============================================================
// Export LRA
// ============================================================

bool TubeBuilder::exportLRA(const std::string& filename) const {
    auto records = calculateLRA();

    std::ofstream file(filename);
    if (!file.is_open()) {
        m_impl->lastError = "Cannot open file: " + filename;
        return false;
    }

    // Header
    file << "Bend#,Length(mm),Rotation(deg),Angle(deg),CLR(mm)\n";

    // Data
    for (const auto& record : records) {
        file << record.bendIndex << ","
             << std::fixed << std::setprecision(3)
             << record.length << ","
             << record.rotation << ","
             << record.angle << ","
             << record.clr << "\n";
    }

    file.close();
    return true;
}

// ============================================================
// Error Handling
// ============================================================

std::string TubeBuilder::lastError() const {
    return m_impl->lastError;
}

bool TubeBuilder::hasError() const {
    return !m_impl->lastError.empty();
}

// ============================================================
// Helper Functions
// ============================================================

std::pair<gp_Pnt, gp_Pnt> TubeBuilder::Impl::calculateTangentPoints(
    const gp_Pnt& prev, const gp_Pnt& pi, const gp_Pnt& next, double radius) {

    // Vectors from PI to adjacent points
    gp_Vec v1(pi, prev);
    gp_Vec v2(pi, next);

    if (v1.Magnitude() < 1e-6 || v2.Magnitude() < 1e-6) {
        return {pi, pi};
    }

    v1.Normalize();
    v2.Normalize();

    // Angle between vectors
    double alpha = v1.Angle(v2);

    // Tangent distance from PI
    double T = radius * std::tan(alpha / 2.0);

    // Tangent points
    gp_Pnt pc = pi.Translated(v1.Multiplied(T));  // Point of Curvature (incoming)
    gp_Pnt pt = pi.Translated(v2.Multiplied(T));  // Point of Tangency (outgoing)

    return {pc, pt};
}

TopoDS_Edge TubeBuilder::Impl::createStraightEdge(const gp_Pnt& p1, const gp_Pnt& p2) {
    if (p1.Distance(p2) < 1e-6) {
        throw Standard_Failure("Points are too close for straight edge");
    }
    return BRepBuilderAPI_MakeEdge(p1, p2);
}

TopoDS_Edge TubeBuilder::Impl::createArcEdge(
    const gp_Pnt& start, const gp_Pnt& pi, const gp_Pnt& end, double radius) {

    // Vectors from PI
    gp_Vec v1(pi, start);
    gp_Vec v2(pi, end);

    if (v1.Magnitude() < 1e-6 || v2.Magnitude() < 1e-6) {
        throw Standard_Failure("Invalid arc geometry");
    }

    v1.Normalize();
    v2.Normalize();

    // Bisector direction (toward arc center)
    gp_Vec bisector = (v1 + v2);
    if (bisector.Magnitude() < 1e-6) {
        // 180 degree bend - rare case
        throw Standard_Failure("180 degree bend not supported");
    }
    bisector.Normalize();

    // Distance from PI to center
    double alpha = v1.Angle(v2);
    double distToCenter = radius / std::sin(alpha / 2.0);

    // Arc center
    gp_Pnt center = pi.Translated(bisector.Multiplied(-distToCenter));

    // Mid-point on arc
    gp_Vec toMid = (gp_Vec(center, start) + gp_Vec(center, end));
    if (toMid.Magnitude() < 1e-6) {
        throw Standard_Failure("Invalid arc mid-point");
    }
    toMid.Normalize();
    gp_Pnt midPoint = center.Translated(toMid.Multiplied(radius));

    // Create arc using 3 points
    GC_MakeArcOfCircle arcMaker(start, midPoint, end);
    if (!arcMaker.IsDone()) {
        throw Standard_Failure("Failed to create arc");
    }

    Handle(Geom_TrimmedCurve) arc = arcMaker.Value();
    return BRepBuilderAPI_MakeEdge(arc);
}

double TubeBuilder::Impl::calculateBendAngle(
    const gp_Pnt& prev, const gp_Pnt& pi, const gp_Pnt& next) {

    gp_Vec v1(pi, prev);
    gp_Vec v2(pi, next);

    if (v1.Magnitude() < 1e-6 || v2.Magnitude() < 1e-6) {
        return 0.0;
    }

    double alpha = v1.Angle(v2);
    return 180.0 - (alpha * 180.0 / M_PI);
}
