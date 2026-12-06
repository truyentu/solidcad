// libs/TubeCAD.SubDCore/src/OpenSubdivRefinerHelpers.cpp
// Private Layer 1 OpenSubdiv TopologyRefiner builder and uniform-subdivision helper.

#include "OpenSubdivRefinerHelpers.h"

#include <opensubdiv/far/primvarRefiner.h>
#include <opensubdiv/far/topologyDescriptor.h>
#include <opensubdiv/far/topologyRefinerFactory.h>

#include <algorithm>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

namespace {

struct OsdVec3d {
    double coords[3] = {0.0, 0.0, 0.0};
    void Clear(void* = nullptr) { coords[0] = coords[1] = coords[2] = 0.0; }
    void AddWithWeight(const OsdVec3d& src, double w)
    {
        coords[0] += w * src.coords[0];
        coords[1] += w * src.coords[1];
        coords[2] += w * src.coords[2];
    }
};

using RefinerFactory = OpenSubdiv::Far::TopologyRefinerFactory<OpenSubdiv::Far::TopologyDescriptor>;

} // namespace

std::unique_ptr<OpenSubdiv::Far::TopologyRefiner> buildTopologyRefiner(
    const SubDCage& cage,
    BoundaryInterpolation boundaryMode,
    std::string* errorOut)
{
    OpenSubdiv::Sdc::SchemeType scheme = OpenSubdiv::Sdc::SCHEME_CATMARK;
    OpenSubdiv::Sdc::Options sdcOpts;
    sdcOpts.SetVtxBoundaryInterpolation(
        boundaryMode == BoundaryInterpolation::EdgeAndCorner
            ? OpenSubdiv::Sdc::Options::VTX_BOUNDARY_EDGE_AND_CORNER
            : OpenSubdiv::Sdc::Options::VTX_BOUNDARY_EDGE_ONLY);
    sdcOpts.SetCreasingMethod(OpenSubdiv::Sdc::Options::CREASE_UNIFORM);

    std::vector<int> vertsPerFace;
    std::vector<int> faceVertIndices;
    vertsPerFace.reserve(cage.faceCount());
    faceVertIndices.reserve(cage.faceCount() * 4ULL);
    for (const auto& f : cage.faces()) {
        vertsPerFace.push_back(static_cast<int>(f.size()));
        for (int vi : f) faceVertIndices.push_back(vi);
    }

    std::vector<int> creasePairs;
    std::vector<float> creaseWeights;
    const auto edgeMap = cage.buildEdgeMap();
    for (const auto& kv : cage.edgeCreases()) {
        if (kv.second <= 0.0) continue;
        if (edgeMap.find(kv.first) == edgeMap.end()) continue;
        const auto pr = SubDCage::unpackEdgeKey(kv.first);
        creasePairs.push_back(pr.first);
        creasePairs.push_back(pr.second);
        creaseWeights.push_back(static_cast<float>(std::min(kv.second, SubDCage::kHardCreaseSharpness)));
    }

    OpenSubdiv::Far::TopologyDescriptor desc;
    desc.numVertices = static_cast<int>(cage.vertexCount());
    desc.numFaces = static_cast<int>(cage.faceCount());
    desc.numVertsPerFace = vertsPerFace.data();
    desc.vertIndicesPerFace = faceVertIndices.data();
    if (!creaseWeights.empty()) {
        desc.numCreases = static_cast<int>(creaseWeights.size());
        desc.creaseVertexIndexPairs = creasePairs.data();
        desc.creaseWeights = creaseWeights.data();
    }

    RefinerFactory::Options factoryOpts(scheme, sdcOpts);
    factoryOpts.validateFullTopology = true;
    std::unique_ptr<OpenSubdiv::Far::TopologyRefiner> refiner(
        RefinerFactory::Create(desc, factoryOpts));
    if (!refiner && errorOut) {
        *errorOut = "OpenSubdiv TopologyRefinerFactory::Create failed (invalid cage topology).";
    }
    return refiner;
}

bool subdivideUniformOnceImpl(const SubDCage& cage,
                              BoundaryInterpolation boundaryMode,
                              SubDCage& outSubdivided,
                              std::string* errorOut)
{
    outSubdivided.clear();
    auto uniRefiner = buildTopologyRefiner(cage, boundaryMode, errorOut);
    if (!uniRefiner) return false;

    OpenSubdiv::Far::TopologyRefiner::UniformOptions uOpts(1);
    uOpts.fullTopologyInLastLevel = true;
    uniRefiner->RefineUniform(uOpts);

    const int n0 = uniRefiner->GetLevel(0).GetNumVertices();
    const int n1 = uniRefiner->GetLevel(1).GetNumVertices();
    std::vector<OsdVec3d> buf(static_cast<size_t>(n0 + n1));
    for (int i = 0; i < n0; ++i) {
        const auto& p = cage.vertices()[static_cast<size_t>(i)];
        buf[static_cast<size_t>(i)] = {p.x(), p.y(), p.z()};
    }
    OpenSubdiv::Far::PrimvarRefinerReal<double> pr(*uniRefiner);
    OsdVec3d* dst = buf.data() + n0;
    pr.Interpolate(1, buf.data(), dst);

    for (int i = 0; i < n1; ++i) {
        const auto& p = buf[static_cast<size_t>(n0 + i)];
        outSubdivided.addVertex({p.coords[0], p.coords[1], p.coords[2]});
    }

    const auto& lvl1 = uniRefiner->GetLevel(1);
    const int nFaces1 = lvl1.GetNumFaces();
    for (int f = 0; f < nFaces1; ++f) {
        const auto fv = lvl1.GetFaceVertices(f);
        std::vector<int> verts(fv.begin(), fv.end());
        const int parentFace = lvl1.GetFaceParentFace(f);
        const int grp = (parentFace >= 0) ? cage.faceBoundaryGroup(parentFace) : 0;
        outSubdivided.addFace(verts, grp);
    }

    const int nEdges1 = lvl1.GetNumEdges();
    for (int e = 0; e < nEdges1; ++e) {
        const float sharp = lvl1.GetEdgeSharpness(e);
        if (sharp > 0.0f) {
            const auto ev = lvl1.GetEdgeVertices(e);
            outSubdivided.setEdgeCrease(ev[0], ev[1], static_cast<double>(sharp));
        }
    }

    if (!cage.edgeBoundaryTags().empty()) {
        const auto& lvl0 = uniRefiner->GetLevel(0);
        for (const auto& kv : cage.edgeBoundaryTags()) {
            const auto [va, vb] = SubDCage::unpackEdgeKey(kv.first);
            const OpenSubdiv::Far::Index e0 = lvl0.FindEdge(va, vb);
            if (!OpenSubdiv::Far::IndexIsValid(e0)) continue;
            for (OpenSubdiv::Far::Index ce : lvl0.GetEdgeChildEdges(e0)) {
                const auto cev = lvl1.GetEdgeVertices(ce);
                outSubdivided.setEdgeBoundaryTag(cev[0], cev[1], kv.second);
            }
        }
    }

    if (!cage.pinnedVertices().empty() || !cage.freePullVertices().empty()) {
        const auto& lvl0 = uniRefiner->GetLevel(0);
        for (int v0 = 0; v0 < n0; ++v0) {
            const int cv = lvl0.GetVertexChildVertex(v0);
            if (cv < 0) continue;
            if (cage.isVertexPinned(v0)) outSubdivided.setVertexPinned(cv, true);
            else if (cage.isVertexFreePull(v0)) outSubdivided.setVertexFreePull(cv, true);
        }
        const int nEdges0 = lvl0.GetNumEdges();
        for (int e0 = 0; e0 < nEdges0; ++e0) {
            const int cv = lvl0.GetEdgeChildVertex(e0);
            if (cv < 0) continue;
            const auto ev = lvl0.GetEdgeVertices(e0);
            if (cage.isVertexPinned(ev[0]) && cage.isVertexPinned(ev[1])) {
                outSubdivided.setVertexPinned(cv, true);
            } else if (cage.isVertexFreePull(ev[0]) && cage.isVertexFreePull(ev[1])) {
                outSubdivided.setVertexFreePull(cv, true);
            }
        }
        const int nFaces0 = lvl0.GetNumFaces();
        for (int f0 = 0; f0 < nFaces0; ++f0) {
            const int cv = lvl0.GetFaceChildVertex(f0);
            if (cv < 0) continue;
            const auto fv = lvl0.GetFaceVertices(f0);
            bool allPin = !fv.empty(), allFree = !fv.empty();
            for (int v : fv) {
                if (!cage.isVertexPinned(v)) allPin = false;
                if (!cage.isVertexFreePull(v)) allFree = false;
            }
            if (allPin) outSubdivided.setVertexPinned(cv, true);
            else if (allFree) outSubdivided.setVertexFreePull(cv, true);
        }
    }
    return true;
}

} // namespace TubeCAD::SubDCore::Detail
