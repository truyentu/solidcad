/**
 * @file RollCageProject.cpp
 * @brief Implementation of RollCageProject
 */

#include "RollCageProject.h"
#include "TubeBuilder.h"
#include "../datum/DatumManager.h"

#include <QFile>
#include <QDir>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Shape.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <STEPControl_Writer.hxx>
#include <StlAPI_Writer.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <IGESControl_Writer.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <gp_Ax2.hxx>
#include <gp_Trsf.hxx>

#include <algorithm>
#include <cmath>

RollCageProject::RollCageProject(QObject* parent)
    : QObject(parent)
    , m_tubeBuilder(std::make_unique<TubeBuilder>())
    , m_datumManager(std::make_unique<DatumManager>(this))
{
    m_projectName = "New Roll Cage";
    m_regulation = "Custom";

    // Create standard datum planes (XY, XZ, YZ)
    m_datumManager->createStandardPlanes();
}

RollCageProject::~RollCageProject() = default;

// === Tube Management ===

int RollCageProject::addTube(const QString& name)
{
    TubeMember tube;
    tube.id = generateTubeId();
    tube.name = name;
    tube.partNumber = QString("RC-%1").arg(tube.id, 3, 10, QChar('0'));
    tube.creationOrder = tube.id;  // Use ID as creation order
    tube.state = TubeState::DRAWING;

    m_tubes.push_back(std::move(tube));

    emit tubeAdded(m_tubes.back().id);
    emit projectModified();

    return m_tubes.back().id;
}

int RollCageProject::addTube(const TubeMember& tube)
{
    TubeMember newTube = tube;
    if (newTube.id == 0) {
        newTube.id = generateTubeId();
    }
    if (newTube.partNumber.isEmpty()) {
        newTube.partNumber = QString("RC-%1").arg(newTube.id, 3, 10, QChar('0'));
    }
    if (newTube.creationOrder == 0) {
        newTube.creationOrder = newTube.id;
    }

    m_tubes.push_back(std::move(newTube));

    emit tubeAdded(m_tubes.back().id);
    emit projectModified();

    return m_tubes.back().id;
}

TubeMember* RollCageProject::getTube(int id)
{
    auto it = std::find_if(m_tubes.begin(), m_tubes.end(),
        [id](const TubeMember& t) { return t.id == id; });
    return (it != m_tubes.end()) ? &(*it) : nullptr;
}

const TubeMember* RollCageProject::getTube(int id) const
{
    auto it = std::find_if(m_tubes.begin(), m_tubes.end(),
        [id](const TubeMember& t) { return t.id == id; });
    return (it != m_tubes.end()) ? &(*it) : nullptr;
}

TubeMember* RollCageProject::getTubeAt(int index)
{
    if (index < 0 || index >= static_cast<int>(m_tubes.size())) {
        return nullptr;
    }
    return &m_tubes[index];
}

const TubeMember* RollCageProject::getTubeAt(int index) const
{
    if (index < 0 || index >= static_cast<int>(m_tubes.size())) {
        return nullptr;
    }
    return &m_tubes[index];
}

int RollCageProject::findTubeIndex(int id) const
{
    for (size_t i = 0; i < m_tubes.size(); ++i) {
        if (m_tubes[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool RollCageProject::removeTube(int id)
{
    auto it = std::find_if(m_tubes.begin(), m_tubes.end(),
        [id](const TubeMember& t) { return t.id == id; });

    if (it == m_tubes.end()) {
        return false;
    }

    m_tubes.erase(it);

    // Remove from any nodes
    for (auto& node : m_nodes) {
        auto nodeIt = std::find(node.connectedTubeIds.begin(),
                                node.connectedTubeIds.end(), id);
        if (nodeIt != node.connectedTubeIds.end()) {
            size_t idx = nodeIt - node.connectedTubeIds.begin();
            node.connectedTubeIds.erase(nodeIt);
            if (idx < node.tubeDirections.size()) {
                node.tubeDirections.erase(node.tubeDirections.begin() + idx);
            }
        }
    }

    emit tubeRemoved(id);
    emit projectModified();

    return true;
}

void RollCageProject::clearAllTubes()
{
    // Nullify OCCT shapes before clearing to prevent CRT mismatch crash
    for (auto& tube : m_tubes) {
        tube.nullifyShapes();
    }
    m_tubes.clear();
    m_nodes.clear();
    m_nextTubeId = 1;

    emit projectModified();
}

int RollCageProject::generateTubeId()
{
    return m_nextTubeId++;
}

// === Node Detection ===

void RollCageProject::detectNodes(double tolerance)
{
    m_nodes.clear();

    if (m_tubes.size() < 2) {
        emit nodesDetected(0);
        return;
    }

    qDebug() << "detectNodes: checking" << m_tubes.size() << "tubes";

    // Compare all pairs of tubes
    for (size_t i = 0; i < m_tubes.size(); ++i) {
        const auto& tube1 = m_tubes[i];
        if (tube1.centerlinePoints.empty()) continue;

        for (size_t j = i + 1; j < m_tubes.size(); ++j) {
            const auto& tube2 = m_tubes[j];
            if (tube2.centerlinePoints.empty()) continue;

            bool foundIntersection = false;
            gp_Pnt intersectionPos;

            // === METHOD 1: Check solid intersection (if both tubes are built) ===
            if (tube1.isBuilt && tube2.isBuilt &&
                !tube1.solidShape.IsNull() && !tube2.solidShape.IsNull()) {

                qDebug() << "detectNodes: checking solid intersection between"
                         << tube1.name << "and" << tube2.name;

                try {
                    BRepAlgoAPI_Common commonOp(tube1.solidShape, tube2.solidShape);
                    commonOp.Build();

                    if (commonOp.IsDone()) {
                        TopoDS_Shape intersection = commonOp.Shape();

                        // Check if intersection has volume
                        GProp_GProps props;
                        BRepGProp::VolumeProperties(intersection, props);
                        double volume = props.Mass();

                        qDebug() << "detectNodes: intersection volume =" << volume;

                        if (volume > 1e-6) {  // Has meaningful volume
                            // Get center of mass as intersection point
                            gp_Pnt centerOfMass = props.CentreOfMass();
                            intersectionPos = centerOfMass;
                            foundIntersection = true;

                            qDebug() << "detectNodes: FOUND solid intersection at"
                                     << centerOfMass.X() << centerOfMass.Y() << centerOfMass.Z();
                        }
                    }
                } catch (...) {
                    qDebug() << "detectNodes: BRepAlgoAPI_Common failed";
                }
            }

            // === METHOD 2: Check endpoint proximity (fallback) ===
            if (!foundIntersection) {
                std::vector<gp_Pnt> ends1 = {
                    tube1.centerlinePoints.front(),
                    tube1.centerlinePoints.back()
                };
                std::vector<gp_Pnt> ends2 = {
                    tube2.centerlinePoints.front(),
                    tube2.centerlinePoints.back()
                };

                for (const auto& p1 : ends1) {
                    for (const auto& p2 : ends2) {
                        double dist = p1.Distance(p2);
                        if (dist < tolerance) {
                            intersectionPos = gp_Pnt(
                                (p1.X() + p2.X()) / 2,
                                (p1.Y() + p2.Y()) / 2,
                                (p1.Z() + p2.Z()) / 2
                            );
                            foundIntersection = true;
                            qDebug() << "detectNodes: found endpoint proximity at dist=" << dist;
                            break;
                        }
                    }
                    if (foundIntersection) break;
                }
            }

            // === Create or update node ===
            if (foundIntersection) {
                bool nodeExists = false;
                for (auto& node : m_nodes) {
                    if (node.position.Distance(intersectionPos) < tolerance) {
                        // Add to existing node
                        if (std::find(node.connectedTubeIds.begin(),
                                      node.connectedTubeIds.end(),
                                      tube1.id) == node.connectedTubeIds.end()) {
                            node.connectedTubeIds.push_back(tube1.id);
                        }
                        if (std::find(node.connectedTubeIds.begin(),
                                      node.connectedTubeIds.end(),
                                      tube2.id) == node.connectedTubeIds.end()) {
                            node.connectedTubeIds.push_back(tube2.id);
                        }
                        nodeExists = true;
                        break;
                    }
                }

                if (!nodeExists) {
                    CageNode node;
                    node.id = static_cast<int>(m_nodes.size()) + 1;
                    node.position = intersectionPos;
                    node.connectedTubeIds.push_back(tube1.id);
                    node.connectedTubeIds.push_back(tube2.id);
                    m_nodes.push_back(std::move(node));
                    qDebug() << "detectNodes: created node" << m_nodes.size()
                             << "connecting tubes" << tube1.id << "and" << tube2.id;
                }
            }
        }
    }

    // Merge nearby nodes
    mergeNearbyNodes(tolerance);

    // Calculate angles and determine gusset requirements
    for (auto& node : m_nodes) {
        calculateNodeAngles(node);
        node.isEndpoint = (node.connectedTubeIds.size() == 1);
        node.requiresGusset = needsGusset(node);
    }

    qDebug() << "detectNodes: total nodes detected =" << m_nodes.size();
    emit nodesDetected(static_cast<int>(m_nodes.size()));
}

void RollCageProject::mergeNearbyNodes(double tolerance)
{
    std::vector<CageNode> merged;

    for (auto& node : m_nodes) {
        bool wasMerged = false;

        for (auto& existing : merged) {
            if (existing.position.Distance(node.position) < tolerance) {
                // Merge into existing
                for (int tubeId : node.connectedTubeIds) {
                    if (std::find(existing.connectedTubeIds.begin(),
                                  existing.connectedTubeIds.end(),
                                  tubeId) == existing.connectedTubeIds.end()) {
                        existing.connectedTubeIds.push_back(tubeId);
                    }
                }
                // Update position to average
                existing.position = gp_Pnt(
                    (existing.position.X() + node.position.X()) / 2,
                    (existing.position.Y() + node.position.Y()) / 2,
                    (existing.position.Z() + node.position.Z()) / 2
                );
                wasMerged = true;
                break;
            }
        }

        if (!wasMerged) {
            merged.push_back(std::move(node));
        }
    }

    m_nodes = std::move(merged);

    // Reassign IDs
    for (size_t i = 0; i < m_nodes.size(); ++i) {
        m_nodes[i].id = static_cast<int>(i) + 1;
    }
}

void RollCageProject::calculateNodeAngles(CageNode& node)
{
    node.tubeDirections.clear();
    node.connectionAngles.clear();

    // Get direction of each tube at this node
    for (int tubeId : node.connectedTubeIds) {
        const TubeMember* tube = getTube(tubeId);
        if (!tube || tube->centerlinePoints.size() < 2) continue;

        // Determine which end connects to this node
        const gp_Pnt& first = tube->centerlinePoints.front();
        const gp_Pnt& last = tube->centerlinePoints.back();

        gp_Dir dir;
        double distFirst = first.Distance(node.position);
        double distLast = last.Distance(node.position);

        if (distFirst < distLast) {
            // Front connects - direction points away from node
            const gp_Pnt& next = tube->centerlinePoints[1];
            gp_Vec vec(first, next);
            if (vec.Magnitude() > 1e-6) {
                dir = gp_Dir(vec);
            }
        } else {
            // Back connects - direction points away from node
            const gp_Pnt& prev = tube->centerlinePoints[tube->centerlinePoints.size() - 2];
            gp_Vec vec(last, prev);
            if (vec.Magnitude() > 1e-6) {
                dir = gp_Dir(vec);
            }
        }

        node.tubeDirections.push_back(dir);
    }

    // Calculate angles between adjacent tubes
    if (node.tubeDirections.size() >= 2) {
        for (size_t i = 0; i < node.tubeDirections.size(); ++i) {
            size_t next = (i + 1) % node.tubeDirections.size();
            double angle = node.tubeDirections[i].Angle(node.tubeDirections[next]);
            node.connectionAngles.push_back(angle * 180.0 / M_PI);  // Convert to degrees
        }
    }
}

bool RollCageProject::needsGusset(const CageNode& node) const
{
    // Gusset required if:
    // 1. 3+ tubes meet at node
    // 2. Any angle is acute (< 60 degrees)

    if (node.connectedTubeIds.size() >= 3) {
        return true;
    }

    for (double angle : node.connectionAngles) {
        if (angle < 60.0) {
            return true;
        }
    }

    return false;
}

// === Build Operations ===

bool RollCageProject::buildTube(int tubeId)
{
    TubeMember* tube = getTube(tubeId);
    if (!tube) {
        m_lastError = QString("Tube ID %1 not found").arg(tubeId);
        emit errorOccurred(m_lastError);
        return false;
    }

    // Configure builder dimensions
    m_tubeBuilder->setOuterDiameter(tube->outerDiameter);
    m_tubeBuilder->setWallThickness(tube->wallThickness);

    // === Option B: Prefer builderSegments for WYSIWYG ===
    if (!tube->builderSegments.empty()) {
        // Use segments directly - WYSIWYG path
        qDebug() << "buildTube: Using WYSIWYG path with" << tube->builderSegments.size() << "segments";

        if (!m_tubeBuilder->buildSolidPipeFromSegments(tube->builderSegments)) {
            m_lastError = QString("Failed to build solid from segments for '%1': %2")
                .arg(tube->name)
                .arg(QString::fromStdString(m_tubeBuilder->lastError()));
            emit errorOccurred(m_lastError);
            return false;
        }

        tube->solidShape = m_tubeBuilder->solidPipe();
    }
    // === Legacy path: Use centerlinePoints + bendRadii ===
    else if (tube->centerlinePoints.size() >= 2) {
        qDebug() << "buildTube: Using legacy path with" << tube->centerlinePoints.size() << "points";

        m_tubeBuilder->clearNodes();

        // Add nodes
        for (size_t i = 0; i < tube->centerlinePoints.size(); ++i) {
            const gp_Pnt& pt = tube->centerlinePoints[i];
            double radius = (i < tube->bendRadii.size()) ? tube->bendRadii[i] : 0;

            // Endpoints have no bend
            if (i == 0 || i == tube->centerlinePoints.size() - 1) {
                radius = 0;
            }

            m_tubeBuilder->addNode(pt.X(), pt.Y(), pt.Z(), radius);
        }

        // Build centerline + solid
        if (!m_tubeBuilder->buildCenterline()) {
            m_lastError = QString("Failed to build centerline for '%1': %2")
                .arg(tube->name)
                .arg(QString::fromStdString(m_tubeBuilder->lastError()));
            emit errorOccurred(m_lastError);
            return false;
        }

        if (!m_tubeBuilder->buildSolidPipe()) {
            m_lastError = QString("Failed to build solid for '%1': %2")
                .arg(tube->name)
                .arg(QString::fromStdString(m_tubeBuilder->lastError()));
            emit errorOccurred(m_lastError);
            return false;
        }

        tube->solidShape = m_tubeBuilder->solidPipe();
    }
    else {
        m_lastError = QString("Tube '%1' has no segments and insufficient centerline points").arg(tube->name);
        emit errorOccurred(m_lastError);
        return false;
    }
    tube->trimmedShape = tube->solidShape;  // Initially same as solid
    tube->isBuilt = true;
    tube->isTrimmed = false;
    tube->state = TubeState::BUILT;  // Update state to BUILT

    // Calculate properties
    GProp_GProps props;
    BRepGProp::VolumeProperties(tube->solidShape, props);
    double volume = props.Mass();  // mm³

    // Weight = volume * density (assuming steel ~7850 kg/m³)
    // Volume in mm³, need to convert to m³
    tube->weight = volume * 1e-9 * 7850.0;  // kg

    // Count bends
    tube->bendCount = 0;
    for (double r : tube->bendRadii) {
        if (r > 0) tube->bendCount++;
    }

    emit tubeBuilt(tubeId, true);
    emit tubeModified(tubeId);

    return true;
}

bool RollCageProject::buildAllTubes()
{
    bool allSuccess = true;

    for (const auto& tube : m_tubes) {
        if (!buildTube(tube.id)) {
            allSuccess = false;
        }
    }

    return allSuccess;
}

bool RollCageProject::trimBranchWithHeader(TubeMember& branch, const TubeMember& header)
{
    if (!branch.isBuilt || !header.isBuilt) {
        return false;
    }

    // Quick bounding box check
    Bnd_Box boxBranch, boxHeader;
    BRepBndLib::Add(branch.trimmedShape, boxBranch);
    BRepBndLib::Add(header.solidShape, boxHeader);

    if (boxBranch.IsOut(boxHeader)) {
        // No intersection
        return true;
    }

    // Calculate fuzzy tolerance
    double minRadius = std::min(branch.outerDiameter / 2, header.outerDiameter / 2);
    double fuzzy = 0.001 * minRadius;

    // Create cutting tool - optionally with weld gap offset
    TopoDS_Shape cuttingTool = header.solidShape;

    if (m_weldGap > 0.0) {
        // Offset the header shape outward by weld gap amount
        // This creates a larger cutting tool, leaving a gap on the branch
        try {
            BRepOffsetAPI_MakeOffsetShape offsetMaker;
            offsetMaker.PerformByJoin(header.solidShape, m_weldGap, fuzzy);

            if (offsetMaker.IsDone()) {
                cuttingTool = offsetMaker.Shape();
            } else {
                // Offset failed, use original shape (no gap)
                qWarning() << "RollCageProject: Offset failed for weld gap, using original shape";
            }
        } catch (...) {
            // Offset exception, use original shape
            qWarning() << "RollCageProject: Offset exception for weld gap";
        }
    }

    // Perform boolean cut with parallel processing
    BRepAlgoAPI_Cut cutter(branch.trimmedShape, cuttingTool);
    cutter.SetFuzzyValue(fuzzy);
    cutter.SetRunParallel(Standard_True);  // Enable multi-threading for better performance
    cutter.Build();

    if (!cutter.IsDone()) {
        m_lastError = QString("Boolean cut failed for '%1' with '%2'")
            .arg(branch.name).arg(header.name);
        return false;
    }

    TopoDS_Shape result = cutter.Shape();

    // Validate result
    BRepCheck_Analyzer analyzer(result);
    if (!analyzer.IsValid()) {
        // Try to fix
        ShapeFix_Shape fixer(result);
        fixer.SetPrecision(0.001);
        fixer.Perform();
        result = fixer.Shape();
    }

    branch.trimmedShape = result;
    branch.isTrimmed = true;
    branch.state = TubeState::TRIMMED;  // Update state to TRIMMED

    return true;
}

bool RollCageProject::trimAllIntersections()
{
    if (m_nodes.empty()) {
        detectNodes();
    }

    // Validate all tubes are built
    for (const auto& tube : m_tubes) {
        if (tube.state < TubeState::BUILT) {
            m_lastError = QString("Tube '%1' must be built before trimming").arg(tube.name);
            emit errorOccurred(m_lastError);
            return false;
        }
    }

    int trimCount = 0;

    for (const auto& node : m_nodes) {
        if (node.connectedTubeIds.size() < 2) continue;

        // Sort tubes by OD (larger = header)
        // For equal diameter: earlier creationOrder = header (first drawn wins)
        std::vector<int> sortedIds = node.connectedTubeIds;
        std::sort(sortedIds.begin(), sortedIds.end(),
            [this](int a, int b) {
                const TubeMember* ta = getTube(a);
                const TubeMember* tb = getTube(b);
                if (!ta || !tb) return false;

                // Primary: larger diameter is header
                if (std::abs(ta->outerDiameter - tb->outerDiameter) > DIAMETER_TOLERANCE) {
                    return ta->outerDiameter > tb->outerDiameter;
                }
                // Secondary: earlier creation order is header
                return ta->creationOrder < tb->creationOrder;
            });

        // First tube is header (not trimmed)
        int headerId = sortedIds[0];
        const TubeMember* header = getTube(headerId);
        if (!header) continue;

        // Trim remaining tubes (branches)
        for (size_t i = 1; i < sortedIds.size(); ++i) {
            TubeMember* branch = getTube(sortedIds[i]);
            if (!branch) continue;

            // Trim with header
            if (trimBranchWithHeader(*branch, *header)) {
                trimCount++;
                emit tubeTrimmed(branch->id, true);
            } else {
                emit tubeTrimmed(branch->id, false);
            }

            // Also trim with previously processed branches (cascading)
            for (size_t j = 1; j < i; ++j) {
                const TubeMember* prevBranch = getTube(sortedIds[j]);
                if (prevBranch && prevBranch->isTrimmed) {
                    TubeMember tempHeader;
                    tempHeader.solidShape = prevBranch->trimmedShape;
                    tempHeader.outerDiameter = prevBranch->outerDiameter;
                    tempHeader.isBuilt = true;
                    trimBranchWithHeader(*branch, tempHeader);
                }
            }
        }
    }

    emit intersectionsTrimmed(trimCount);
    emit allTubesTrimmed(true);
    return true;
}

bool RollCageProject::rebuild()
{
    if (!buildAllTubes()) {
        return false;
    }

    detectNodes();

    if (!trimAllIntersections()) {
        return false;
    }

    return true;
}

// === Mirror Tube ===

int RollCageProject::mirrorTube(int tubeId, int planeId)
{
    const TubeMember* source = getTube(tubeId);
    if (!source) {
        m_lastError = QString("Source tube not found: %1").arg(tubeId);
        emit errorOccurred(m_lastError);
        return -1;
    }

    if (!m_datumManager) {
        m_lastError = "Datum manager not available";
        emit errorOccurred(m_lastError);
        return -1;
    }

    const DatumPlane* plane = m_datumManager->getPlane(planeId);
    if (!plane) {
        m_lastError = QString("Datum plane not found: %1").arg(planeId);
        emit errorOccurred(m_lastError);
        return -1;
    }

    // Create mirrored tube
    TubeMember mirrored;
    mirrored.id = 0;  // Will be auto-assigned
    mirrored.name = source->name + " (Mirror)";
    mirrored.outerDiameter = source->outerDiameter;
    mirrored.wallThickness = source->wallThickness;
    mirrored.materialId = source->materialId;
    mirrored.profileId = source->profileId;

    // Mirror transformation
    gp_Trsf mirrorTrsf;
    // SetMirror requires gp_Ax2, create from plane's position and normal
    gp_Ax2 mirrorAxis(plane->plane.Location(), plane->plane.Axis().Direction());
    mirrorTrsf.SetMirror(mirrorAxis);

    // Mirror centerline points
    mirrored.centerlinePoints.reserve(source->centerlinePoints.size());
    for (const auto& pt : source->centerlinePoints) {
        gp_Pnt mirroredPt = pt;
        mirroredPt.Transform(mirrorTrsf);
        mirrored.centerlinePoints.push_back(mirroredPt);
    }

    // Copy bend radii
    mirrored.bendRadii = source->bendRadii;

    // Mirror builder segments
    mirrored.builderSegments.reserve(source->builderSegments.size());
    for (const auto& seg : source->builderSegments) {
        CenterlineSegment mirroredSeg = seg;
        mirroredSeg.p1.Transform(mirrorTrsf);
        mirroredSeg.p2.Transform(mirrorTrsf);
        if (seg.type == CenterlineSegmentType::Arc) {
            mirroredSeg.p3.Transform(mirrorTrsf);
        }
        mirrored.builderSegments.push_back(mirroredSeg);
    }

    // Set state - needs to be built
    mirrored.state = TubeState::FINISHED;
    mirrored.isBuilt = false;
    mirrored.isTrimmed = false;

    // Add the mirrored tube
    int newId = addTube(mirrored);

    qDebug() << "mirrorTube: Created mirrored tube" << mirrored.name << "id=" << newId
             << "from source" << source->name << "across plane" << plane->name;

    return newId;
}

// === Validation ===

bool RollCageProject::validate(QString& errorMessage) const
{
    if (m_tubes.empty()) {
        errorMessage = "Project has no tubes";
        return false;
    }

    for (const auto& tube : m_tubes) {
        if (tube.centerlinePoints.size() < 2) {
            errorMessage = QString("Tube '%1' has insufficient centerline points").arg(tube.name);
            return false;
        }

        if (!tube.isBuilt) {
            errorMessage = QString("Tube '%1' has not been built").arg(tube.name);
            return false;
        }
    }

    return true;
}

// === Export ===

bool RollCageProject::exportSTEP(const QString& path) const
{
    STEPControl_Writer writer;

    // Add all trimmed tubes
    for (const auto& tube : m_tubes) {
        const TopoDS_Shape& shape = tube.isTrimmed ? tube.trimmedShape : tube.solidShape;
        if (!shape.IsNull()) {
            writer.Transfer(shape, STEPControl_AsIs);
        }
    }

    // Add gusset plates from nodes
    for (const auto& node : m_nodes) {
        if (!node.gussetPlate.IsNull()) {
            writer.Transfer(node.gussetPlate, STEPControl_AsIs);
        }
    }

    IFSelect_ReturnStatus status = writer.Write(path.toStdString().c_str());
    return (status == IFSelect_RetDone);
}

bool RollCageProject::exportBOM(const QString& path) const
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&file);

    // Header
    out << "Item,Part Number,Description,Material,OD (mm),Wall (mm),Cut Length (mm),Bends,Weight (kg)\n";

    // Data rows
    int item = 1;
    for (const auto& tube : m_tubes) {
        out << item++ << ","
            << tube.partNumber << ","
            << tube.name << ","
            << tube.materialId << ","
            << tube.outerDiameter << ","
            << tube.wallThickness << ","
            << tube.cutLength << ","
            << tube.bendCount << ","
            << QString::number(tube.weight, 'f', 2) << "\n";
    }

    // Summary
    double totalWeight = 0;
    for (const auto& tube : m_tubes) {
        totalWeight += tube.weight;
    }

    out << "\n";
    out << "Total Tubes:," << m_tubes.size() << "\n";
    out << "Total Weight (kg):," << QString::number(totalWeight, 'f', 2) << "\n";
    out << "Total Nodes:," << m_nodes.size() << "\n";

    return true;
}

bool RollCageProject::exportSingleTubeSTEP(int tubeId, const QString& path) const
{
    const TubeMember* tube = getTube(tubeId);
    if (!tube) {
        return false;
    }

    const TopoDS_Shape& shape = tube->isTrimmed ? tube->trimmedShape : tube->solidShape;
    if (shape.IsNull()) {
        return false;
    }

    STEPControl_Writer writer;
    writer.Transfer(shape, STEPControl_AsIs);
    IFSelect_ReturnStatus status = writer.Write(path.toStdString().c_str());
    return (status == IFSelect_RetDone);
}

bool RollCageProject::exportSingleTubeSTL(int tubeId, const QString& path) const
{
    const TubeMember* tube = getTube(tubeId);
    if (!tube) {
        return false;
    }

    const TopoDS_Shape& shape = tube->isTrimmed ? tube->trimmedShape : tube->solidShape;
    if (shape.IsNull()) {
        return false;
    }

    // Mesh the shape first (0.1mm deflection for good quality)
    BRepMesh_IncrementalMesh mesh(shape, 0.1);

    StlAPI_Writer writer;
    writer.ASCIIMode() = false;  // Binary STL for smaller file size
    return writer.Write(shape, path.toStdString().c_str());
}

bool RollCageProject::exportSingleTubeIGES(int tubeId, const QString& path) const
{
    const TubeMember* tube = getTube(tubeId);
    if (!tube) {
        return false;
    }

    const TopoDS_Shape& shape = tube->isTrimmed ? tube->trimmedShape : tube->solidShape;
    if (shape.IsNull()) {
        return false;
    }

    IGESControl_Writer writer;
    writer.AddShape(shape);
    writer.ComputeModel();
    return writer.Write(path.toStdString().c_str());
}

bool RollCageProject::exportSTL(const QString& path) const
{
    // Create compound of all tube shapes
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);

    for (const auto& tube : m_tubes) {
        const TopoDS_Shape& shape = tube.isTrimmed ? tube.trimmedShape : tube.solidShape;
        if (!shape.IsNull()) {
            builder.Add(compound, shape);
        }
    }

    // Mesh the compound
    BRepMesh_IncrementalMesh mesh(compound, 0.1);

    StlAPI_Writer writer;
    writer.ASCIIMode() = false;
    return writer.Write(compound, path.toStdString().c_str());
}

bool RollCageProject::exportIGES(const QString& path) const
{
    IGESControl_Writer writer;

    for (const auto& tube : m_tubes) {
        const TopoDS_Shape& shape = tube.isTrimmed ? tube.trimmedShape : tube.solidShape;
        if (!shape.IsNull()) {
            writer.AddShape(shape);
        }
    }

    writer.ComputeModel();
    return writer.Write(path.toStdString().c_str());
}

bool RollCageProject::exportToFolder(const QString& folderPath, const QString& format) const
{
    QDir dir(folderPath);
    if (!dir.exists()) {
        if (!dir.mkpath(folderPath)) {
            return false;
        }
    }

    bool allSuccess = true;
    QString extension;
    if (format == "STEP") extension = ".step";
    else if (format == "STL") extension = ".stl";
    else if (format == "IGES") extension = ".iges";
    else return false;

    // Export each tube individually
    for (const auto& tube : m_tubes) {
        if (!tube.isBuilt) continue;

        // Sanitize tube name for filename
        QString safeName = tube.name;
        safeName.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");
        QString filePath = dir.filePath(safeName + extension);

        bool success = false;
        if (format == "STEP") {
            success = exportSingleTubeSTEP(tube.id, filePath);
        } else if (format == "STL") {
            success = exportSingleTubeSTL(tube.id, filePath);
        } else if (format == "IGES") {
            success = exportSingleTubeIGES(tube.id, filePath);
        }

        if (!success) {
            allSuccess = false;
        }
    }

    // Export assembly file
    QString assemblyPath = dir.filePath("_Assembly" + extension);
    if (format == "STEP") {
        exportSTEP(assemblyPath);
    } else if (format == "STL") {
        exportSTL(assemblyPath);
    } else if (format == "IGES") {
        exportIGES(assemblyPath);
    }

    return allSuccess;
}

bool RollCageProject::saveProject(const QString& path) const
{
    QJsonObject root;

    // Metadata
    root["projectName"] = m_projectName;
    root["author"] = m_author;
    root["vehicleModel"] = m_vehicleModel;
    root["regulation"] = m_regulation;

    // Tubes
    QJsonArray tubesArray;
    for (const auto& tube : m_tubes) {
        QJsonObject tubeObj;
        tubeObj["id"] = tube.id;
        tubeObj["name"] = tube.name;
        tubeObj["partNumber"] = tube.partNumber;
        tubeObj["outerDiameter"] = tube.outerDiameter;
        tubeObj["wallThickness"] = tube.wallThickness;
        tubeObj["materialId"] = tube.materialId;
        tubeObj["profileId"] = tube.profileId;
        tubeObj["creationOrder"] = tube.creationOrder;
        tubeObj["state"] = static_cast<int>(tube.state);

        // Centerline points
        QJsonArray pointsArray;
        for (const auto& pt : tube.centerlinePoints) {
            QJsonArray point;
            point.append(pt.X());
            point.append(pt.Y());
            point.append(pt.Z());
            pointsArray.append(point);
        }
        tubeObj["centerlinePoints"] = pointsArray;

        // Bend radii
        QJsonArray radiiArray;
        for (double r : tube.bendRadii) {
            radiiArray.append(r);
        }
        tubeObj["bendRadii"] = radiiArray;

        // Builder segments (Option B - WYSIWYG)
        if (!tube.builderSegments.empty()) {
            QJsonArray segmentsArray;
            for (const auto& seg : tube.builderSegments) {
                QJsonObject segObj;
                segObj["type"] = (seg.type == CenterlineSegmentType::Arc) ? "ARC" : "LINE";

                // p1
                QJsonArray p1Array;
                p1Array.append(seg.p1.X());
                p1Array.append(seg.p1.Y());
                p1Array.append(seg.p1.Z());
                segObj["p1"] = p1Array;

                // p2
                QJsonArray p2Array;
                p2Array.append(seg.p2.X());
                p2Array.append(seg.p2.Y());
                p2Array.append(seg.p2.Z());
                segObj["p2"] = p2Array;

                // p3 (for arcs)
                if (seg.type == CenterlineSegmentType::Arc) {
                    QJsonArray p3Array;
                    p3Array.append(seg.p3.X());
                    p3Array.append(seg.p3.Y());
                    p3Array.append(seg.p3.Z());
                    segObj["p3"] = p3Array;
                }

                segmentsArray.append(segObj);
            }
            tubeObj["builderSegments"] = segmentsArray;
        }

        tubesArray.append(tubeObj);
    }
    root["tubes"] = tubesArray;

    // Write file
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }

    QJsonDocument doc(root);
    file.write(doc.toJson(QJsonDocument::Indented));

    return true;
}

bool RollCageProject::loadProject(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_lastError = "Cannot open file: " + path;
        return false;
    }

    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);

    if (error.error != QJsonParseError::NoError) {
        m_lastError = "JSON parse error: " + error.errorString();
        return false;
    }

    QJsonObject root = doc.object();

    // Clear existing data
    clearAllTubes();

    // Load metadata
    m_projectName = root["projectName"].toString("Untitled");
    m_author = root["author"].toString();
    m_vehicleModel = root["vehicleModel"].toString();
    m_regulation = root["regulation"].toString("Custom");

    // Load tubes
    QJsonArray tubesArray = root["tubes"].toArray();
    for (const QJsonValue& val : tubesArray) {
        QJsonObject tubeObj = val.toObject();

        TubeMember tube;
        tube.id = tubeObj["id"].toInt();
        tube.name = tubeObj["name"].toString();
        tube.partNumber = tubeObj["partNumber"].toString();
        tube.outerDiameter = tubeObj["outerDiameter"].toDouble(50.8);
        tube.wallThickness = tubeObj["wallThickness"].toDouble(3.0);
        tube.materialId = tubeObj["materialId"].toString();
        tube.profileId = tubeObj["profileId"].toString();
        tube.creationOrder = tubeObj["creationOrder"].toInt(tube.id);
        tube.state = static_cast<TubeState>(tubeObj["state"].toInt(static_cast<int>(TubeState::DRAWING)));

        // Centerline points
        QJsonArray pointsArray = tubeObj["centerlinePoints"].toArray();
        for (const QJsonValue& ptVal : pointsArray) {
            QJsonArray pt = ptVal.toArray();
            if (pt.size() >= 3) {
                tube.centerlinePoints.emplace_back(
                    pt[0].toDouble(),
                    pt[1].toDouble(),
                    pt[2].toDouble()
                );
            }
        }

        // Bend radii
        QJsonArray radiiArray = tubeObj["bendRadii"].toArray();
        for (const QJsonValue& rVal : radiiArray) {
            tube.bendRadii.push_back(rVal.toDouble());
        }

        // Builder segments (Option B - WYSIWYG)
        if (tubeObj.contains("builderSegments")) {
            QJsonArray segmentsArray = tubeObj["builderSegments"].toArray();
            for (const QJsonValue& segVal : segmentsArray) {
                QJsonObject segObj = segVal.toObject();
                CenterlineSegment seg;

                // Type
                QString typeStr = segObj["type"].toString("LINE");
                seg.type = (typeStr == "ARC") ? CenterlineSegmentType::Arc : CenterlineSegmentType::Line;

                // p1
                QJsonArray p1Array = segObj["p1"].toArray();
                if (p1Array.size() >= 3) {
                    seg.p1 = gp_Pnt(p1Array[0].toDouble(), p1Array[1].toDouble(), p1Array[2].toDouble());
                }

                // p2
                QJsonArray p2Array = segObj["p2"].toArray();
                if (p2Array.size() >= 3) {
                    seg.p2 = gp_Pnt(p2Array[0].toDouble(), p2Array[1].toDouble(), p2Array[2].toDouble());
                }

                // p3 (for arcs)
                if (seg.type == CenterlineSegmentType::Arc && segObj.contains("p3")) {
                    QJsonArray p3Array = segObj["p3"].toArray();
                    if (p3Array.size() >= 3) {
                        seg.p3 = gp_Pnt(p3Array[0].toDouble(), p3Array[1].toDouble(), p3Array[2].toDouble());
                    }
                }

                tube.builderSegments.push_back(seg);
            }
        }

        // Update next ID
        if (tube.id >= m_nextTubeId) {
            m_nextTubeId = tube.id + 1;
        }

        m_tubes.push_back(std::move(tube));
    }

    // === AUTO-REBUILD: Rebuild tubes that were in BUILT or TRIMMED state ===
    bool needsTrim = false;
    for (auto& tube : m_tubes) {
        if (tube.state >= TubeState::BUILT) {
            qDebug() << "loadProject: auto-rebuilding tube" << tube.name;

            // Rebuild from builderSegments
            if (!tube.builderSegments.empty()) {
                m_tubeBuilder->setOuterDiameter(tube.outerDiameter);
                m_tubeBuilder->setWallThickness(tube.wallThickness);

                if (m_tubeBuilder->buildSolidPipeFromSegments(tube.builderSegments)) {
                    tube.solidShape = m_tubeBuilder->solidPipe();
                    tube.trimmedShape = tube.solidShape;  // Initialize trimmed shape
                    tube.isBuilt = true;
                    qDebug() << "loadProject: rebuilt tube" << tube.name << "successfully";

                    // Emit signal so MultiTubeManager can create VTK actor
                    emit tubeBuilt(tube.id, true);

                    if (tube.state == TubeState::TRIMMED) {
                        needsTrim = true;
                    }
                } else {
                    qDebug() << "loadProject: failed to rebuild tube" << tube.name;
                    // Reset state since we couldn't rebuild
                    tube.state = TubeState::FINISHED;
                    tube.isBuilt = false;
                    emit tubeBuilt(tube.id, false);
                }
            }
        }
    }

    // Re-trim if any tube was in TRIMMED state
    if (needsTrim) {
        qDebug() << "loadProject: auto-trimming intersections";
        detectNodes();
        trimAllIntersections();
    }

    emit projectModified();
    return true;
}
