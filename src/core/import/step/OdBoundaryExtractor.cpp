#include "OdBoundaryExtractor.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <algorithm>

namespace TubeCAD::Import {
namespace {

bool containsFaceIndex(const std::vector<int>& indices, int value) {
    return std::find(indices.begin(), indices.end(), value) != indices.end();
}

bool isOdFace(int faceIndex,
              const std::vector<TubePrimitive>& primitives) {
    return std::any_of(
        primitives.begin(), primitives.end(),
        [faceIndex](const TubePrimitive& primitive) {
            return primitive.faceIndex == faceIndex;
        });
}

bool edgeIsNearTubeEnd(const TopoDS_Edge& edge,
                       const TubeCAD::Tube::ReferenceSegment& segment,
                       double toleranceMm) {
    BRepAdaptor_Curve curve(edge);
    const double first = curve.FirstParameter();
    const double last = curve.LastParameter();
    const gp_Pnt firstPoint = curve.Value(first);
    const gp_Pnt lastPoint = curve.Value(last);
    const gp_Vec tangent(segment.startTangent);
    const double firstS = gp_Vec(segment.startPoint, firstPoint).Dot(tangent);
    const double lastS = gp_Vec(segment.startPoint, lastPoint).Dot(tangent);
    return (std::abs(firstS) <= toleranceMm &&
            std::abs(lastS) <= toleranceMm) ||
           (std::abs(firstS - segment.lengthMm) <= toleranceMm &&
            std::abs(lastS - segment.lengthMm) <= toleranceMm);
}

} // namespace

OdBoundaryResult OdBoundaryExtractor::extract(
    const TubeRecognitionResult& recognition,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
    const TubeCAD::Tube::ToleranceProfile& tol) const {
    OdBoundaryResult result;
    if (!recognition.success || recognition.odPrimitives.empty()) {
        result.errorMessage = QStringLiteral(
            "Cannot extract OD boundaries without recognized OD primitives.");
        return result;
    }
    if (segments.empty()) {
        result.errorMessage = QStringLiteral(
            "Cannot extract OD boundaries without a segment chain.");
        return result;
    }

    TopTools_IndexedDataMapOfShapeListOfShape edgeAncestors;
    for (const TubePrimitive& primitive : recognition.odPrimitives) {
        TopExp::MapShapesAndAncestors(
            primitive.face, TopAbs_EDGE, TopAbs_FACE, edgeAncestors);
    }

    int edgeIndex = 0;
    for (const TubePrimitive& primitive : recognition.odPrimitives) {
        for (TopExp_Explorer edgeExplorer(primitive.face, TopAbs_EDGE);
             edgeExplorer.More(); edgeExplorer.Next()) {
            const TopoDS_Edge edge = TopoDS::Edge(edgeExplorer.Current());
            OdEdgeRecord record;
            record.edgeIndex = edgeIndex++;
            record.edge = edge;
            record.sourceFace = primitive.face;
            record.sourceFaceIndex = primitive.faceIndex;

            if (BRep_Tool::IsClosed(edge, primitive.face)) {
                record.role = OdEdgeRole::PeriodicSeam;
                record.reason = QStringLiteral("closedOnPeriodicOdSurface");
            } else if (!edgeAncestors.Contains(edge)) {
                record.role = OdEdgeRole::Unresolved;
                record.reason = QStringLiteral("edgeHasNoFaceAncestors");
            } else {
                const TopTools_ListOfShape& ancestors = edgeAncestors.FindFromKey(edge);
                int odAncestorCount = 0;
                int nonOdAncestorCount = 0;
                for (TopTools_ListIteratorOfListOfShape iterator(ancestors);
                     iterator.More(); iterator.Next()) {
                    const TopoDS_Face ancestor = TopoDS::Face(iterator.Value());
                    int ancestorIndex = -1;
                    int index = 0;
                    for (const TubePrimitive& candidate : recognition.odPrimitives) {
                        if (candidate.face.IsSame(ancestor)) {
                            ancestorIndex = candidate.faceIndex;
                            break;
                        }
                        ++index;
                    }
                    if (ancestorIndex >= 0 && isOdFace(ancestorIndex, recognition.odPrimitives)) {
                        ++odAncestorCount;
                    } else {
                        ++nonOdAncestorCount;
                    }
                }
                if (odAncestorCount >= 2) {
                    record.role = OdEdgeRole::InternalJunction;
                    record.reason = QStringLiteral("sharedByMultipleOdFaces");
                } else if (nonOdAncestorCount > 0 || odAncestorCount == 1) {
                    if (segments.size() == 1 && edgeIsNearTubeEnd(
                            edge, segments.front(), tol.endpointJoinMm)) {
                        record.role = OdEdgeRole::InternalJunction;
                        record.reason = QStringLiteral("tubeEndBoundary");
                    } else {
                        record.role = OdEdgeRole::MaterialBoundary;
                        record.reason = QStringLiteral("boundaryOfOdRegion");
                    }
                } else {
                    record.role = OdEdgeRole::Unresolved;
                    record.reason = QStringLiteral("insufficientTopologyEvidence");
                }
            }

            if (record.role == OdEdgeRole::Unresolved) {
                ++result.unresolvedEdgeCount;
            }
            result.edges.push_back(std::move(record));
        }
    }

    std::vector<int> materialEdgeIndices;
    for (const OdEdgeRecord& edge : result.edges) {
        if (edge.role == OdEdgeRole::MaterialBoundary) {
            materialEdgeIndices.push_back(edge.edgeIndex);
        }
    }

    if (!materialEdgeIndices.empty()) {
        SourceBoundaryFeature feature;
        feature.id = QStringLiteral("od_feature_1");
        feature.edgeIndices = materialEdgeIndices;
        for (const OdEdgeRecord& edge : result.edges) {
            if (edge.role == OdEdgeRole::MaterialBoundary &&
                std::find(feature.sourceFaceIndices.begin(),
                          feature.sourceFaceIndices.end(),
                          edge.sourceFaceIndex) == feature.sourceFaceIndices.end()) {
                feature.sourceFaceIndices.push_back(edge.sourceFaceIndex);
            }
        }
        result.features.push_back(std::move(feature));
    }

    (void)tol;
    result.success = result.unresolvedEdgeCount == 0;
    if (!result.success) {
        result.warnings << QStringLiteral(
            "One or more OD edges remain unresolved; completeness is blocked.");
    }
    return result;
}

} // namespace TubeCAD::Import
