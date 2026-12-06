// libs/TubeCAD.SubDCore/thirdparty/instant-meshes-core/src/bvh.h
// Zero-tbb::task adapter wrapping TubeCAD::Scan::ScanBvh (replaces legacy instant-meshes bvh.cpp).
#pragma once

#include "aabb.h"
#include "common.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <limits>
#include <memory>
#include <utility>
#include <vector>

class BVH {
public:
    BVH(const MatrixXu* F, const MatrixXf* V, const MatrixXf* N, const AABB& aabb)
        : m_F(F), m_V(V), m_N(N), m_aabb(aabb) {}

    void setData(const MatrixXu* F, const MatrixXf* V, const MatrixXf* N)
    {
        m_F = F;
        m_V = V;
        m_N = N;
    }

    void setExternalScanBvh(std::shared_ptr<const TubeCAD::Scan::ScanBvh> bvh)
    {
        m_scanBvh = std::move(bvh);
    }

    void build(const ProgressCallback& = ProgressCallback())
    {
        if (m_scanBvh || !m_F || !m_V || m_F->cols() == 0) return;
        const size_t nTris = static_cast<size_t>(m_F->cols());
        std::vector<float> verts;
        std::vector<float> normals;
        verts.reserve(nTris * 9ULL);
        normals.reserve(nTris * 3ULL);
        for (size_t f = 0; f < nTris; ++f) {
            const Vector3f p0 = m_V->col((*m_F)(0, f));
            const Vector3f p1 = m_V->col((*m_F)(1, f));
            const Vector3f p2 = m_V->col((*m_F)(2, f));
            Vector3f n = (p1 - p0).cross(p2 - p0);
            const float nl = n.norm();
            if (nl > 1e-12f) n /= nl;
            else n = Vector3f(0.0f, 0.0f, 1.0f);
            for (const auto& p : {p0, p1, p2}) {
                verts.push_back(static_cast<float>(p.x()));
                verts.push_back(static_cast<float>(p.y()));
                verts.push_back(static_cast<float>(p.z()));
            }
            normals.push_back(static_cast<float>(n.x()));
            normals.push_back(static_cast<float>(n.y()));
            normals.push_back(static_cast<float>(n.z()));
        }
        auto raw = TubeCAD::Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
        TubeCAD::Scan::ScanBvhBuildOptions opts;
#ifdef __EMSCRIPTEN__
        opts.forceSingleThread = true;
#endif
        m_scanBvh = TubeCAD::Scan::ScanBvh::build(raw, opts);
    }

    bool rayIntersect(const Ray& ray, uint32_t& idx, Float& t, Vector2f* uv = nullptr) const
    {
        t = std::numeric_limits<Float>::infinity();
        if (!m_scanBvh || m_scanBvh->empty()) return false;
        TubeCAD::Scan::RayHit hit;
        const Eigen::Vector3d orig(ray.o.x(), ray.o.y(), ray.o.z());
        const Eigen::Vector3d dir(ray.d.x(), ray.d.y(), ray.d.z());
        if (!m_scanBvh->raycast(orig, dir, hit)) return false;
        if (hit.t < static_cast<double>(ray.mint) || hit.t > static_cast<double>(ray.maxt)) {
            return false;
        }
        idx = hit.triangleIndex;
        t = static_cast<Float>(hit.t);
        if (uv) *uv = Vector2f(static_cast<Float>(hit.u), static_cast<Float>(hit.v));
        return true;
    }

    bool closestPoint(const Vector3f& query, Vector3f& outPos, Vector3f& outNormal, Float& outDist) const
    {
        if (!m_scanBvh || m_scanBvh->empty()) return false;
        TubeCAD::Scan::ClosestPointHit hit;
        if (!m_scanBvh->closestPoint(Eigen::Vector3d(query.x(), query.y(), query.z()), hit)) {
            return false;
        }
        outPos = Vector3f(static_cast<Float>(hit.position.x()),
                          static_cast<Float>(hit.position.y()),
                          static_cast<Float>(hit.position.z()));
        outNormal = Vector3f(static_cast<Float>(hit.normal.x()),
                             static_cast<Float>(hit.normal.y()),
                             static_cast<Float>(hit.normal.z()));
        outDist = static_cast<Float>(hit.distance);
        return true;
    }

    Float diskRadius() const { return 1.0f; }
    void findKNearest(const Vector3f&, const Vector3f&, uint32_t, Float&,
                      std::vector<std::pair<Float, uint32_t>>& result) const
    {
        result.clear();
    }

    const MatrixXu* F() const { return m_F; }
    const MatrixXf* V() const { return m_V; }
    const MatrixXf* N() const { return m_N; }
    const AABB& aabb() const { return m_aabb; }

private:
    const MatrixXu* m_F = nullptr;
    const MatrixXf* m_V = nullptr;
    const MatrixXf* m_N = nullptr;
    AABB m_aabb;
    std::shared_ptr<const TubeCAD::Scan::ScanBvh> m_scanBvh;
};
