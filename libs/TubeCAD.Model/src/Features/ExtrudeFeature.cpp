// libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include "ExtrudeFairingBossOps.h"
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <BRep_Builder.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <cmath>

namespace TubeCAD::Model {

namespace {

bool hasValidSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) {
        return false;
    }
    TopExp_Explorer solidExp(shape, TopAbs_SOLID);
    if (!solidExp.More()) {
        return false;
    }
    return BRepCheck_Analyzer(shape).IsValid() == Standard_True;
}

} // namespace

ExtrudeFeature::ExtrudeFeature(int id)
    : SketchBasedFeature(id)
    , m_customDirection(0, 0, 1)
{
    m_name = QString("Extrude%1").arg(id);
}

ExtrudeFeature::~ExtrudeFeature() = default;

bool ExtrudeFeature::recompute()
{
    clearError();
    m_warningCode.clear();
    m_diagnosticCode.clear();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();

    if (!m_sketch) {
        setError("No sketch assigned");
        m_isDirty = false;
        return false;
    }

    if (m_directionMode != ExtrudeDirection::UpToStl &&
        m_directionMode != ExtrudeDirection::UpToBody) {
        if (!std::isfinite(m_depth) || m_depth <= 1e-6) {
            setError("Extrusion depth must be a finite value greater than 1e-6 mm");
            m_isDirty = false;
            return false;
        }
    }

    if (m_directionMode == ExtrudeDirection::TwoSides ||
        m_directionMode == ExtrudeDirection::Symmetric) {
        if (!std::isfinite(m_depth2) || m_depth2 < 0.0) {
            setError("Second extrusion depth must be finite and non-negative");
            m_isDirty = false;
            return false;
        }
        if (m_directionMode == ExtrudeDirection::TwoSides && (m_depth + m_depth2) <= 1e-6) {
            setError("Combined two-side extrusion depth must exceed 1e-6 mm");
            m_isDirty = false;
            return false;
        }
    }

    if (m_sketch->isDirty()) {
        if (!m_sketch->recompute()) {
            setError("Sketch recompute failed: " + m_sketch->errorMessage());
            m_isDirty = false;
            return false;
        }
    }
    if (m_sketch->hostSupportState() != TopoRefState::Valid) {
        setError(m_sketch->errorMessage().isEmpty()
                     ? QStringLiteral("WARN_MISSING_TOPOREF: Sketch host face is invalid")
                     : m_sketch->errorMessage());
        m_isDirty = false;
        return false;
    }

    if (!m_thinSpec.enabled && !m_sketch->isClosed()) {
        setError("Sketch profile is not closed");
        m_isDirty = false;
        return false;
    }

    std::vector<BuiltProfileFace> builtProfiles;
    TopoDS_Shape profileShape;
    if (m_thinSpec.enabled) {
        QString thinErr;
        const auto thinFaces = ExtrudeDraftAndThinOps::buildThinProfileFaces(*m_sketch, m_thinSpec, &thinErr);
        if (thinFaces.empty()) {
            setError(thinErr.isEmpty() ? QStringLiteral("Thin Feature failed to build wall ribbon") : thinErr);
            m_isDirty = false;
            return false;
        }
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        for (size_t i = 0; i < thinFaces.size(); ++i) {
            BuiltProfileFace bpf;
            bpf.profileIndex = static_cast<int>(i);
            bpf.face = thinFaces[i];
            builtProfiles.push_back(bpf);
            builder.Add(comp, thinFaces[i]);
        }
        profileShape = (thinFaces.size() == 1ULL) ? TopoDS_Shape(thinFaces.front()) : TopoDS_Shape(comp);
    } else if (!m_selectedProfileIndices.empty()) {
        const auto allProfiles = ClosedProfileFinder::findProfiles(*m_sketch);
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        for (int pidx : m_selectedProfileIndices) {
            if (pidx < 0 || static_cast<size_t>(pidx) >= allProfiles.size()) continue;
            BuiltProfileFace bpf = SketchWireBuilder::buildFaceWithProvenance(
                m_sketch->plane(), allProfiles[static_cast<size_t>(pidx)]);
            if (!bpf.face.IsNull()) {
                builder.Add(comp, bpf.face);
                builtProfiles.push_back(std::move(bpf));
            }
        }
        if (builtProfiles.empty()) {
            setError("Selected contour indices produced no valid sketch faces");
            m_isDirty = false;
            return false;
        }
        profileShape = comp;
    } else {
        builtProfiles = SketchWireBuilder::buildAllFacesWithProvenance(*m_sketch);
        if (builtProfiles.empty()) {
            setError("Failed to create face from sketch");
            m_isDirty = false;
            return false;
        }
        if (builtProfiles.size() == 1) {
            profileShape = builtProfiles.front().face;
        } else {
            BRep_Builder builder;
            TopoDS_Compound comp;
            builder.MakeCompound(comp);
            for (const auto& bpf : builtProfiles) builder.Add(comp, bpf.face);
            profileShape = comp;
        }
    }

    if (m_directionMode == ExtrudeDirection::UpToStl) {
        const auto extNorm = m_flipDirection ? (m_sketch->plane().normal() * -1.0) : m_sketch->plane().normal();
        if (builtProfiles.size() == 1) {
            const UpToStlResult res = buildExtrudeUpToStl(
                builtProfiles.front().face, m_sketch->plane(), m_flipDirection, m_weldOffsetGapMm, m_stlTarget);
            m_warningCode = res.warningCode;
            if (!res.success) {
                setError(res.errorCode.isEmpty() ? QStringLiteral("ERR_UP_TO_STL_FAILED") : res.errorCode);
                m_isDirty = false;
                return false;
            }
            m_shapeHistory.recordUpToStlProvenance(
                m_id, builtProfiles.front().profileIndex, res.solid, extNorm, builtProfiles.front().edgeSketchIds, builtProfiles.front().outerAnchorEntityId);
            m_shape = res.solid;
            m_isDirty = false;
            return true;
        }
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        for (const auto& bpf : builtProfiles) {
            const UpToStlResult res = buildExtrudeUpToStl(
                bpf.face, m_sketch->plane(), m_flipDirection, m_weldOffsetGapMm, m_stlTarget);
            if (m_warningCode.isEmpty() && !res.warningCode.isEmpty()) {
                m_warningCode = res.warningCode;
            }
            if (!res.success) {
                setError(res.errorCode.isEmpty() ? QStringLiteral("ERR_UP_TO_STL_FAILED") : res.errorCode);
                m_isDirty = false;
                return false;
            }
            m_shapeHistory.recordUpToStlProvenance(
                m_id, bpf.profileIndex, res.solid, extNorm, bpf.edgeSketchIds, bpf.outerAnchorEntityId);
            builder.Add(comp, res.solid);
        }
        m_shape = comp;
        m_isDirty = false;
        return true;
    }

    const auto& plane = m_sketch->plane();
    gp_Vec unitDir;
    if (m_directionMode == ExtrudeDirection::Custom) {
        unitDir = m_customDirection;
    } else {
        unitDir = gp_Vec(plane.normal().x(), plane.normal().y(), plane.normal().z());
    }

    const double mag = unitDir.Magnitude();
    if (!std::isfinite(mag) || mag <= 1e-9) {
        setError("Extrusion direction vector is degenerate");
        m_isDirty = false;
        return false;
    }
    unitDir.Normalize();
    if (m_flipDirection &&
        (m_directionMode == ExtrudeDirection::Normal ||
         m_directionMode == ExtrudeDirection::UpToBody ||
         m_directionMode == ExtrudeDirection::TwoSides)) {
        unitDir.Reverse();
    }

    try {
        TopoDS_Shape startFace = profileShape;
        double totalDepth = m_depth;
        double backShift = -m_fromOffsetMm;

        if (m_directionMode == ExtrudeDirection::UpToBody) {
            ExtrudeFairingBossOps::UpToBodyExecInput in{
                m_id, &plane, &profileShape, &builtProfiles, unitDir,
                m_fromOffsetMm, m_draftAngle, m_draftOutward, m_weldOffsetGapMm,
                m_upToBodyEmbedMm, m_enforceOuterSkinUntouched, m_mergeResult,
                m_mergeTargetFeature, &m_upToBodyShape
            };
            auto res = ExtrudeFairingBossOps::executeUpToBody(in);
            if (!res.ok) {
                m_diagnosticCode = res.diagnosticCode;
                setError(res.errorMessage);
                m_isDirty = false;
                return false;
            }
            m_shapeHistory = std::move(res.shapeHistory);
            m_shape = res.shape;
            m_isDirty = false;
            return true;
        }

        if (m_directionMode == ExtrudeDirection::Symmetric) {
            if (m_depth2 <= 0.0) {
                backShift = m_depth * 0.5 - m_fromOffsetMm;
                totalDepth = m_depth;
            } else {
                backShift = m_depth2 - m_fromOffsetMm;
                totalDepth = m_depth + m_depth2;
            }
        } else if (m_directionMode == ExtrudeDirection::TwoSides) {
            backShift = m_depth2 - m_fromOffsetMm;
            totalDepth = m_depth + m_depth2;
        }

        std::vector<BuiltProfileFace> startProfiles = builtProfiles;
        if (std::abs(backShift) > 1e-9) {
            gp_Trsf shift;
            shift.SetTranslation(unitDir * (-backShift));
            BRepBuilderAPI_Transform xform(profileShape, shift, Standard_True);
            if (!xform.IsDone()) {
                setError("Failed to translate sketch profile for extrude");
                m_isDirty = false;
                return false;
            }
            startFace = xform.Shape();
            for (auto& sp : startProfiles) {
                try {
                    sp.face = TopoDS::Face(xform.ModifiedShape(sp.face));
                    for (auto& [ed, eid] : sp.edgeSketchIds) {
                        (void)eid;
                        ed = TopoDS::Edge(xform.ModifiedShape(ed));
                    }
                } catch (const Standard_Failure&) {
                }
            }
        }

        BRepPrimAPI_MakePrism prism(startFace, unitDir * totalDepth, Standard_False);
        if (!prism.IsDone()) {
            setError("Failed to create prism");
            m_isDirty = false;
            return false;
        }

        FeatureShapeHistory prismHistory;
        for (const auto& sp : startProfiles) {
            prismHistory.recordPrismProvenance(
                m_id, sp.profileIndex, sp.face, sp.edgeSketchIds, prism, sp.outerAnchorEntityId);
        }

        TopoDS_Shape candidate = prism.Shape();
        if (std::abs(m_draftAngle) > 1e-6) {
            const auto o = plane.origin();
            const Geometry::Plane neutralPl(
                Geometry::Point3(o.x() - unitDir.X() * backShift, o.y() - unitDir.Y() * backShift, o.z() - unitDir.Z() * backShift),
                Geometry::Vector3(unitDir.X(), unitDir.Y(), unitDir.Z()));
            QString draftErr;
            TopoDS_Shape drafted = ExtrudeDraftAndThinOps::applyDraftAngle(
                candidate, neutralPl, unitDir, totalDepth, m_draftAngle, m_draftOutward, &draftErr);
            if (drafted.IsNull()) {
                setError(draftErr.isEmpty() ? QStringLiteral("ERR_DRAFT_FAILED") : draftErr);
                m_isDirty = false;
                return false;
            }
            candidate = drafted;
        }
        bool fusedWithTarget = false;
        if (m_mergeResult && m_mergeTargetFeature && !m_mergeTargetFeature->isSuppressed() && m_mergeTargetFeature->hasShape()) {
            BRepAlgoAPI_Fuse fuse;
            TopTools_ListOfShape a1, a2;
            a1.Append(m_mergeTargetFeature->shape());
            a2.Append(candidate);
            fuse.SetArguments(a1);
            fuse.SetTools(a2);
            fuse.SetFuzzyValue(1e-4);
            fuse.SetNonDestructive(Standard_True);
            fuse.Build();
            if (fuse.IsDone() && hasValidSolid(fuse.Shape())) {
                const TopoDS_Shape fused = fuse.Shape();
                m_shapeHistory.propagateFromParent(
                    m_mergeTargetFeature->shape(), m_mergeTargetFeature->shapeHistory(), fuse.History(), fused);
                m_shapeHistory.mergeToolProvenance(candidate, prismHistory, fuse.History(), fused);
                candidate = fused;
                fusedWithTarget = true;
            }
        }
        if (!fusedWithTarget) {
            m_shapeHistory = std::move(prismHistory);
        }
        if (!hasValidSolid(candidate)) {
            setError("Extrude produced an invalid or empty B-Rep solid");
            m_isDirty = false;
            return false;
        }

        m_shape = candidate;
    } catch (const Standard_Failure& e) {
        m_shape = TopoDS_Shape();
        setError(QString("OCCT error: %1").arg(e.GetMessageString()));
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

void ExtrudeFeature::setDepth(double depth)
{
    if (m_depth != depth) {
        m_depth = depth;
        m_isDirty = true;
    }
}

void ExtrudeFeature::setDepth2(double depth)
{
    if (m_depth2 != depth) {
        m_depth2 = depth;
        m_isDirty = true;
    }
}

void ExtrudeFeature::setDirectionMode(ExtrudeDirection mode)
{
    if (m_directionMode != mode) {
        m_directionMode = mode;
        m_isDirty = true;
    }
}

void ExtrudeFeature::setCustomDirection(double x, double y, double z)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        m_customDirection = gp_Vec(0.0, 0.0, 0.0);
        m_isDirty = true;
        return;
    }
    m_customDirection = gp_Vec(x, y, z);
    const double mag = m_customDirection.Magnitude();
    if (std::isfinite(mag) && mag > 1e-6) {
        m_customDirection.Normalize();
    }
    m_isDirty = true;
}

std::vector<int> ExtrudeFeature::dependencies() const
{
    auto deps = SketchBasedFeature::dependencies();
    if (m_mergeTargetFeature) deps.push_back(m_mergeTargetFeature->id());
    return deps;
}

} // namespace TubeCAD::Model
