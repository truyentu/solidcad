// libs/TubeCAD.SubDCore/src/SubDCage.cpp
// Layer 1 pure C++17 + Eigen3 mutable Catmull-Clark control cage implementation.

#include <TubeCAD/SubDCore/SubDCage.h>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace TubeCAD::SubDCore {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

int SubDCage::addVertex(const Eigen::Vector3d& p)
{
    m_vertices.push_back(p);
    return static_cast<int>(m_vertices.size()) - 1;
}

int SubDCage::addFace(const std::vector<int>& vertexIndices, int boundaryGroupTag)
{
    m_faces.push_back(vertexIndices);
    m_faceBoundaryGroups.push_back(boundaryGroupTag);
    return static_cast<int>(m_faces.size()) - 1;
}

void SubDCage::setEdgeCrease(int v0, int v1, double sharpness)
{
    if (v0 == v1 || v0 < 0 || v1 < 0) return;
    const double clamped = std::clamp(sharpness, 0.0, kHardCreaseSharpness);
    const uint64_t key = makeEdgeKey(v0, v1);
    if (clamped <= 0.0) {
        m_edgeCreases.erase(key);
    } else {
        m_edgeCreases[key] = clamped;
    }
}

double SubDCage::edgeCrease(int v0, int v1) const noexcept
{
    const auto it = m_edgeCreases.find(makeEdgeKey(v0, v1));
    return (it != m_edgeCreases.end()) ? it->second : 0.0;
}

void SubDCage::clearEdgeCrease(int v0, int v1)
{
    m_edgeCreases.erase(makeEdgeKey(v0, v1));
}

void SubDCage::setFaceBoundaryGroup(int faceIdx, int groupTag)
{
    if (faceIdx < 0 || faceIdx >= static_cast<int>(m_faces.size())) return;
    if (m_faceBoundaryGroups.size() < m_faces.size()) {
        m_faceBoundaryGroups.resize(m_faces.size(), 0);
    }
    m_faceBoundaryGroups[static_cast<size_t>(faceIdx)] = groupTag;
}

int SubDCage::faceBoundaryGroup(int faceIdx) const noexcept
{
    if (faceIdx < 0 || faceIdx >= static_cast<int>(m_faceBoundaryGroups.size())) return 0;
    return m_faceBoundaryGroups[static_cast<size_t>(faceIdx)];
}

void SubDCage::setEdgeBoundaryTag(int v0, int v1, int tag)
{
    if (v0 == v1 || v0 < 0 || v1 < 0) return;
    const uint64_t key = makeEdgeKey(v0, v1);
    if (tag == 0) {
        m_edgeBoundaryTags.erase(key);
    } else {
        m_edgeBoundaryTags[key] = tag;
    }
}

int SubDCage::edgeBoundaryTag(int v0, int v1) const noexcept
{
    const auto it = m_edgeBoundaryTags.find(makeEdgeKey(v0, v1));
    return (it != m_edgeBoundaryTags.end()) ? it->second : 0;
}

void SubDCage::setVertexPinned(int vertIdx, bool pinned)
{
    if (vertIdx < 0 || vertIdx >= static_cast<int>(m_vertices.size())) return;
    if (pinned) {
        m_freePullVertices.erase(vertIdx);
        m_pinnedVertices.insert(vertIdx);
    } else {
        m_pinnedVertices.erase(vertIdx);
    }
}

bool SubDCage::isVertexPinned(int vertIdx) const noexcept
{
    return m_pinnedVertices.find(vertIdx) != m_pinnedVertices.end();
}

void SubDCage::setVertexFreePull(int vertIdx, bool freePull)
{
    if (vertIdx < 0 || vertIdx >= static_cast<int>(m_vertices.size())) return;
    if (freePull) {
        m_pinnedVertices.erase(vertIdx);
        m_freePullVertices.insert(vertIdx);
    } else {
        m_freePullVertices.erase(vertIdx);
    }
}

bool SubDCage::isVertexFreePull(int vertIdx) const noexcept
{
    return m_freePullVertices.find(vertIdx) != m_freePullVertices.end();
}

void SubDCage::clearVertexZones()
{
    m_pinnedVertices.clear();
    m_freePullVertices.clear();
}

std::unordered_map<uint64_t, CageEdgeIncidence> SubDCage::buildEdgeMap() const
{
    std::unordered_map<uint64_t, CageEdgeIncidence> edges;
    edges.reserve(m_faces.size() * 2ULL + 16ULL);
    for (int f = 0; f < static_cast<int>(m_faces.size()); ++f) {
        const auto& fv = m_faces[static_cast<size_t>(f)];
        const size_t n = fv.size();
        for (size_t i = 0; i < n; ++i) {
            const int a = fv[i];
            const int b = fv[(i + 1) % n];
            const uint64_t key = makeEdgeKey(a, b);
            auto& inc = edges[key];
            if (inc.v0 < 0) {
                inc.v0 = std::min(a, b);
                inc.v1 = std::max(a, b);
            }
            inc.incidentFaces.push_back(f);
        }
    }
    return edges;
}

std::vector<int> SubDCage::computeVertexValences() const
{
    std::vector<int> valences(m_vertices.size(), 0);
    const auto edges = buildEdgeMap();
    for (const auto& kv : edges) {
        const auto& inc = kv.second;
        if (inc.v0 >= 0 && inc.v0 < static_cast<int>(valences.size())) {
            valences[static_cast<size_t>(inc.v0)]++;
        }
        if (inc.v1 >= 0 && inc.v1 < static_cast<int>(valences.size())) {
            valences[static_cast<size_t>(inc.v1)]++;
        }
    }
    return valences;
}

std::vector<bool> SubDCage::computeBoundaryVertexMask() const
{
    std::vector<bool> isBdy(m_vertices.size(), false);
    const auto edges = buildEdgeMap();
    for (const auto& kv : edges) {
        if (kv.second.incidentFaces.size() == 1ULL) {
            if (kv.second.v0 >= 0 && kv.second.v0 < static_cast<int>(isBdy.size())) {
                isBdy[static_cast<size_t>(kv.second.v0)] = true;
            }
            if (kv.second.v1 >= 0 && kv.second.v1 < static_cast<int>(isBdy.size())) {
                isBdy[static_cast<size_t>(kv.second.v1)] = true;
            }
        }
    }
    return isBdy;
}

bool SubDCage::validate(CageTopologyStats& outStats, std::string* errorOut) const
{
    outStats = CageTopologyStats{};
    if (m_vertices.empty() || m_faces.empty()) {
        if (errorOut) *errorOut = "SubDCage is empty (requires at least one vertex and one face).";
        return false;
    }

    const int nVerts = static_cast<int>(m_vertices.size());
    for (int i = 0; i < nVerts; ++i) {
        if (!m_vertices[static_cast<size_t>(i)].allFinite()) {
            if (errorOut) *errorOut = "SubDCage vertex " + std::to_string(i) + " contains non-finite coordinates.";
            return false;
        }
    }

    for (size_t f = 0; f < m_faces.size(); ++f) {
        const auto& fv = m_faces[f];
        if (fv.size() < 3ULL) {
            if (errorOut) *errorOut = "SubDCage face " + std::to_string(f) + " has fewer than 3 vertices.";
            return false;
        }
        std::unordered_set<int> seen;
        for (int v : fv) {
            if (v < 0 || v >= nVerts) {
                if (errorOut) *errorOut = "SubDCage face " + std::to_string(f) + " references out-of-range vertex.";
                return false;
            }
            if (!seen.insert(v).second) {
                if (errorOut) *errorOut = "SubDCage face " + std::to_string(f) + " contains duplicate vertex.";
                return false;
            }
        }
        if (fv.size() == 4ULL) {
            outStats.quadFaceCount++;
        }
    }

    const auto edges = buildEdgeMap();
    std::vector<int> valences(m_vertices.size(), 0);
    std::vector<bool> isBdy(m_vertices.size(), false);
    for (const auto& kv : edges) {
        const auto& inc = kv.second;
        valences[static_cast<size_t>(inc.v0)]++;
        valences[static_cast<size_t>(inc.v1)]++;
        if (inc.incidentFaces.size() == 1ULL) {
            outStats.openEdgeCount++;
            isBdy[static_cast<size_t>(inc.v0)] = true;
            isBdy[static_cast<size_t>(inc.v1)] = true;
        } else if (inc.incidentFaces.size() > 2ULL) {
            outStats.nonManifoldEdgeCount++;
        }
        const auto cit = m_edgeCreases.find(kv.first);
        if (cit != m_edgeCreases.end() && cit->second > 0.0) {
            outStats.creaseEdgeCount++;
            if (cit->second >= kHardCreaseSharpness - 1e-6) {
                outStats.hardCreaseEdgeCount++;
            }
        }
    }

    for (size_t i = 0; i < valences.size(); ++i) {
        if (isBdy[i]) continue;
        if (valences[i] == 3) outStats.valence3Count++;
        else if (valences[i] == 4) outStats.valence4Count++;
        else if (valences[i] >= 5) outStats.valence5PlusCount++;
    }

    outStats.vertexCount = m_vertices.size();
    outStats.faceCount = m_faces.size();
    outStats.edgeCount = edges.size();
    outStats.quadRatio = static_cast<double>(outStats.quadFaceCount) / static_cast<double>(outStats.faceCount);
    outStats.isClosedManifold = (outStats.nonManifoldEdgeCount == 0 && outStats.openEdgeCount == 0);
    outStats.isOpenManifold = (outStats.nonManifoldEdgeCount == 0 && outStats.openEdgeCount > 0);

    for (int pv : m_pinnedVertices) {
        if (pv < 0 || pv >= nVerts) {
            if (errorOut) *errorOut = "SubDCage pinnedVertices contains out-of-range vertex index.";
            return false;
        }
    }
    for (int fv : m_freePullVertices) {
        if (fv < 0 || fv >= nVerts) {
            if (errorOut) *errorOut = "SubDCage freePullVertices contains out-of-range vertex index.";
            return false;
        }
    }

    if (outStats.nonManifoldEdgeCount > 0) {
        if (errorOut) {
            *errorOut = "SubDCage contains " + std::to_string(outStats.nonManifoldEdgeCount) + " non-manifold edges.";
        }
        return false;
    }
    return true;
}

void SubDCage::clear()
{
    m_vertices.clear();
    m_faces.clear();
    m_faceBoundaryGroups.clear();
    m_edgeCreases.clear();
    m_edgeBoundaryTags.clear();
    m_pinnedVertices.clear();
    m_freePullVertices.clear();
}

SubDCage SubDCage::makePlaneGrid(double sx, double sy, int nx, int ny)
{
    SubDCage cage;
    nx = std::max(1, nx);
    ny = std::max(1, ny);
    for (int j = 0; j <= ny; ++j) {
        const double v = static_cast<double>(j) / static_cast<double>(ny);
        const double y = (v - 0.5) * sy;
        for (int i = 0; i <= nx; ++i) {
            const double u = static_cast<double>(i) / static_cast<double>(nx);
            const double x = (u - 0.5) * sx;
            cage.addVertex({x, y, 0.0});
        }
    }
    const int stride = nx + 1;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const int v0 = j * stride + i;
            const int v1 = v0 + 1;
            const int v2 = v1 + stride;
            const int v3 = v0 + stride;
            cage.addFace({v0, v1, v2, v3});
        }
    }
    return cage;
}

SubDCage SubDCage::makeCurvedOpenPatch(double sx, double sy, int nx, int ny, double bulgeMm)
{
    SubDCage cage = makePlaneGrid(sx, sy, nx, ny);
    for (auto& p : cage.vertices()) {
        const double ux = p.x() / (0.5 * std::max(sx, 1e-6));
        const double uy = p.y() / (0.5 * std::max(sy, 1e-6));
        p.z() = bulgeMm * std::cos(0.5 * kPi * ux * 0.85) * std::cos(0.5 * kPi * uy * 0.85)
              + 0.15 * bulgeMm * ux * uy;
    }
    return cage;
}

SubDCage SubDCage::makeBox(double sx, double sy, double sz, int nx, int ny, int nz)
{
    SubDCage cage;
    nx = std::max(1, nx);
    ny = std::max(1, ny);
    nz = std::max(1, nz);

    // Create boundary grid vertices uniquely via (i, j, k) map
    std::unordered_map<uint64_t, int> gridToVert;
    auto key3 = [](int i, int j, int k) -> uint64_t {
        return (static_cast<uint64_t>(i) << 40ULL) |
               (static_cast<uint64_t>(j) << 20ULL) |
               static_cast<uint64_t>(k);
    };
    auto getVert = [&](int i, int j, int k) -> int {
        const uint64_t key = key3(i, j, k);
        const auto it = gridToVert.find(key);
        if (it != gridToVert.end()) return it->second;
        const double x = (static_cast<double>(i) / nx - 0.5) * sx;
        const double y = (static_cast<double>(j) / ny - 0.5) * sy;
        const double z = (static_cast<double>(k) / nz) * sz;
        const int id = cage.addVertex({x, y, z});
        gridToVert[key] = id;
        return id;
    };

    // -Z bottom (normal -Z, CCW looking from outside -Z)
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
            cage.addFace({getVert(i, j, 0), getVert(i, j + 1, 0), getVert(i + 1, j + 1, 0), getVert(i + 1, j, 0)}, 1);

    // +Z top (normal +Z)
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
            cage.addFace({getVert(i, j, nz), getVert(i + 1, j, nz), getVert(i + 1, j + 1, nz), getVert(i, j + 1, nz)}, 2);

    // -Y front (normal -Y)
    for (int k = 0; k < nz; ++k)
        for (int i = 0; i < nx; ++i)
            cage.addFace({getVert(i, 0, k), getVert(i + 1, 0, k), getVert(i + 1, 0, k + 1), getVert(i, 0, k + 1)}, 3);

    // +Y back (normal +Y)
    for (int k = 0; k < nz; ++k)
        for (int i = 0; i < nx; ++i)
            cage.addFace({getVert(i + 1, ny, k), getVert(i, ny, k), getVert(i, ny, k + 1), getVert(i + 1, ny, k + 1)}, 4);

    // -X left (normal -X)
    for (int k = 0; k < nz; ++k)
        for (int j = 0; j < ny; ++j)
            cage.addFace({getVert(0, j + 1, k), getVert(0, j, k), getVert(0, j, k + 1), getVert(0, j + 1, k + 1)}, 5);

    // +X right (normal +X)
    for (int k = 0; k < nz; ++k)
        for (int j = 0; j < ny; ++j)
            cage.addFace({getVert(nx, j, k), getVert(nx, j + 1, k), getVert(nx, j + 1, k + 1), getVert(nx, j, k + 1)}, 6);

    return cage;
}

SubDCage SubDCage::makeCurvedBoxWithEVs(double sx, double sy, double sz,
                                        double domeHeightMm, bool creaseBottomRim)
{
    // Build a 3x3x2 box: 8 outer corners have valence 3.
    SubDCage cage = makeBox(sx, sy, sz, 3, 3, 2);

    // Find the top-center face (all vertices at z == sz, centroid near (0,0)) and inset-extrude it.
    // Connecting the 4 base corners to the 4 raised inset vertices turns those 4 base corners into valence-5 EVs!
    int centerTopFace = -1;
    double bestDist2 = 1e30;
    for (int f = 0; f < static_cast<int>(cage.faceCount()); ++f) {
        const auto& fv = cage.faces()[static_cast<size_t>(f)];
        bool allTop = true;
        Eigen::Vector3d c = Eigen::Vector3d::Zero();
        for (int vi : fv) {
            const auto& p = cage.vertices()[static_cast<size_t>(vi)];
            if (std::abs(p.z() - sz) > 1e-6) allTop = false;
            c += p;
        }
        if (!allTop) continue;
        c /= static_cast<double>(fv.size());
        const double d2 = c.x() * c.x() + c.y() * c.y();
        if (d2 < bestDist2) {
            bestDist2 = d2;
            centerTopFace = f;
        }
    }

    if (centerTopFace >= 0) {
        const std::vector<int> baseLoop = cage.faces()[static_cast<size_t>(centerTopFace)];
        std::vector<int> insetLoop(4);
        for (int k = 0; k < 4; ++k) {
            const Eigen::Vector3d& p = cage.vertices()[static_cast<size_t>(baseLoop[static_cast<size_t>(k)])];
            Eigen::Vector3d q(p.x() * 0.62, p.y() * 0.62, p.z() + domeHeightMm);
            insetLoop[static_cast<size_t>(k)] = cage.addVertex(q);
        }
        // Replace centerTopFace with the raised top quad
        cage.faces()[static_cast<size_t>(centerTopFace)] = insetLoop;
        // Add 4 transition side quads (CCW outward)
        for (int k = 0; k < 4; ++k) {
            const int kn = (k + 1) % 4;
            cage.addFace({baseLoop[static_cast<size_t>(k)],
                          baseLoop[static_cast<size_t>(kn)],
                          insetLoop[static_cast<size_t>(kn)],
                          insetLoop[static_cast<size_t>(k)]}, 2);
        }
    }

    // Apply gentle organic dome curvature to upper vertices (leaving z == 0 strictly planar!)
    for (auto& p : cage.vertices()) {
        if (p.z() > 1e-6) {
            const double rx = p.x() / (0.5 * std::max(sx, 1e-6));
            const double ry = p.y() / (0.5 * std::max(sy, 1e-6));
            const double bulge = 0.25 * domeHeightMm * std::max(0.0, 1.0 - 0.35 * (rx * rx + ry * ry));
            p.z() += bulge * (p.z() / std::max(sz, 1e-6));
        }
    }

    // Crease the bottom perimeter edges (z == 0 and on outer boundary of bottom face) to 100% (10.0)
    if (creaseBottomRim) {
        const auto edges = cage.buildEdgeMap();
        for (const auto& kv : edges) {
            const auto& inc = kv.second;
            if (inc.incidentFaces.size() != 2ULL) continue;
            const int g0 = cage.faceBoundaryGroup(inc.incidentFaces[0]);
            const int g1 = cage.faceBoundaryGroup(inc.incidentFaces[1]);
            // Bottom group is 1; side walls are 3,4,5,6
            if ((g0 == 1 && g1 != 1) || (g1 == 1 && g0 != 1)) {
                cage.setEdgeCrease(inc.v0, inc.v1, kHardCreaseSharpness);
                cage.setEdgeBoundaryTag(inc.v0, inc.v1, 1);
            }
        }
    }

    // Reset non-bottom groups to 0 so top/sides can pack seamlessly across regular regions
    for (int f = 0; f < static_cast<int>(cage.faceCount()); ++f) {
        if (cage.faceBoundaryGroup(f) != 1) {
            cage.setFaceBoundaryGroup(f, 0);
        }
    }
    return cage;
}

SubDCage SubDCage::makeCylinder(double radius, double height, int radialSegs, int heightSegs, bool capped)
{
    SubDCage cage;
    radialSegs = std::max(4, radialSegs);
    heightSegs = std::max(1, heightSegs);

    for (int j = 0; j <= heightSegs; ++j) {
        const double z = (static_cast<double>(j) / heightSegs) * height;
        for (int i = 0; i < radialSegs; ++i) {
            const double ang = 2.0 * kPi * static_cast<double>(i) / radialSegs;
            cage.addVertex({radius * std::cos(ang), radius * std::sin(ang), z});
        }
    }

    for (int j = 0; j < heightSegs; ++j) {
        for (int i = 0; i < radialSegs; ++i) {
            const int in = (i + 1) % radialSegs;
            const int v0 = j * radialSegs + i;
            const int v1 = j * radialSegs + in;
            const int v2 = (j + 1) * radialSegs + in;
            const int v3 = (j + 1) * radialSegs + i;
            cage.addFace({v0, v1, v2, v3}, 0);
        }
    }

    if (capped) {
        std::vector<int> bottomFace(radialSegs);
        std::vector<int> topFace(radialSegs);
        for (int i = 0; i < radialSegs; ++i) {
            bottomFace[static_cast<size_t>(i)] = radialSegs - 1 - i;
            topFace[static_cast<size_t>(i)] = heightSegs * radialSegs + i;
        }
        cage.addFace(bottomFace, 1);
        cage.addFace(topFace, 2);
    }
    return cage;
}

} // namespace TubeCAD::SubDCore
