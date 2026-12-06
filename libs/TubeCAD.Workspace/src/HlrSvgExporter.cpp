// libs/TubeCAD.Workspace/src/HlrSvgExporter.cpp
// Layer 2 Exact OCCT TKHLR 2x2 Orthographic Visible + Hidden-Line SVG Exporter (AD-04, ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/Workspace/HlrSvgExporter.h>
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Core/ViewOrientationMath.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepLib.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Geom2d_Curve.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_Shape.hxx>
#include <Geom_Surface.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <HLRAlgo_Projector.hxx>
#include <HLRBRep_Algo.hxx>
#include <HLRBRep_HLRToShape.hxx>
#include <HLRBRep_PolyAlgo.hxx>
#include <HLRBRep_PolyHLRToShape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace TubeCAD::Workspace {

namespace {

struct Polyline2D {
    std::vector<std::pair<double, double>> pts;
};

void collectProjectedPolylines(const TopoDS_Shape& compound,
                               int curveSampleCount,
                               std::vector<Polyline2D>& outPolylines,
                               double& minX, double& maxX,
                               double& minY, double& maxY)
{
    if (compound.IsNull()) return;
    try {
        BRepLib::BuildCurves3d(compound, 1e-5, GeomAbs_C1, 14, 10000);
    } catch (const Standard_Failure&) {
    }

    for (TopExp_Explorer exp(compound, TopAbs_EDGE); exp.More(); exp.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(exp.Current());
        if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
        bool extracted3d = false;
        try {
            Standard_Real cf = 0.0, cl = 0.0;
            if (!BRep_Tool::Curve(edge, cf, cl).IsNull()) {
                BRepAdaptor_Curve crv(edge);
                const double u0 = crv.FirstParameter();
                const double u1 = crv.LastParameter();
                if (std::isfinite(u0) && std::isfinite(u1) && std::abs(u1 - u0) > 1e-7) {
                    const int steps = (crv.GetType() == GeomAbs_Line) ? 1 : std::max(8, curveSampleCount);
                    Polyline2D pl;
                    pl.pts.reserve(static_cast<std::size_t>(steps + 1));
                    for (int k = 0; k <= steps; ++k) {
                        const gp_Pnt p = crv.Value(u0 + (u1 - u0) * (static_cast<double>(k) / steps));
                        if (!std::isfinite(p.X()) || !std::isfinite(p.Y())) continue;
                        minX = std::min(minX, p.X()); maxX = std::max(maxX, p.X());
                        minY = std::min(minY, p.Y()); maxY = std::max(maxY, p.Y());
                        pl.pts.emplace_back(p.X(), p.Y());
                    }
                    if (pl.pts.size() >= 2) {
                        outPolylines.push_back(std::move(pl));
                        extracted3d = true;
                    }
                }
            }
        } catch (const Standard_Failure&) {
        }
        if (extracted3d) continue;

        try {
            Handle(Geom2d_Curve) c2d;
            Handle(Geom_Surface) surf;
            TopLoc_Location loc;
            Standard_Real f2 = 0.0, l2 = 0.0;
            BRep_Tool::CurveOnSurface(edge, c2d, surf, loc, f2, l2);
            if (!c2d.IsNull() && std::isfinite(f2) && std::isfinite(l2) && std::abs(l2 - f2) > 1e-7) {
                const int steps = std::max(8, curveSampleCount);
                Polyline2D pl;
                pl.pts.reserve(static_cast<std::size_t>(steps + 1));
                for (int k = 0; k <= steps; ++k) {
                    const gp_Pnt2d p2 = c2d->Value(f2 + (l2 - f2) * (static_cast<double>(k) / steps));
                    if (!std::isfinite(p2.X()) || !std::isfinite(p2.Y())) continue;
                    minX = std::min(minX, p2.X()); maxX = std::max(maxX, p2.X());
                    minY = std::min(minY, p2.Y()); maxY = std::max(maxY, p2.Y());
                    pl.pts.emplace_back(p2.X(), p2.Y());
                }
                if (pl.pts.size() >= 2) outPolylines.push_back(std::move(pl));
            }
        } catch (const Standard_Failure&) {
        }
    }
}

TopoDS_Shape collectWorkspaceCompound(const CadWorkspaceDocument& ws, gp_Pnt& outCenter)
{
    TopoDS_Compound comp;
    BRep_Builder builder;
    builder.MakeCompound(comp);
    int added = 0;

    for (const auto& b : ws.partDocument().bodyRegistry().activeBodies()) {
        if (!b.shape.IsNull()) { builder.Add(comp, b.shape); ++added; }
    }
    const auto& hiddenIds = ws.hiddenTubeMemberIds();
    for (const auto& tm : ws.tubeAssembly().members()) {
        if (std::find(hiddenIds.begin(), hiddenIds.end(), tm.id) != hiddenIds.end()) continue;
        if (!tm.activeShape().IsNull()) { builder.Add(comp, tm.activeShape()); ++added; }
    }
    for (const auto& sp : ws.sheetMetalAssembly().parts()) {
        if (!sp.foldedShape.IsNull()) { builder.Add(comp, sp.foldedShape); ++added; }
    }
    if (added == 0) return TopoDS_Shape();

    outCenter = gp_Pnt(0.0, 0.0, 0.0);
    try {
        Bnd_Box box;
        BRepBndLib::Add(comp, box);
        if (!box.IsVoid()) {
            double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
            box.Get(x0, y0, z0, x1, y1, z1);
            outCenter = gp_Pnt(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
        }
    } catch (const Standard_Failure&) {
    }
    return comp;
}

} // namespace

HlrSvgExportReport HlrSvgExporter::exportQuadSheetSvg(
    const CadWorkspaceDocument& ws,
    const QString& outputSvgPath,
    const HlrSvgExportOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    HlrSvgExportReport rep;

    const int sizePx = std::clamp(opts.canvasSizePx, 256, 4096);
    const int half = sizePx / 2;

    gp_Pnt sceneCenter(0.0, 0.0, 0.0);
    TopoDS_Shape allShape = collectWorkspaceCompound(ws, sceneCenter);
    const bool useFastPolyHlr = !ws.tubeAssembly().members().empty() ||
                                !ws.sheetMetalAssembly().empty() ||
                                detail::hasSurfaceDomainFeatures(ws);
    if (useFastPolyHlr && !allShape.IsNull()) {
        try {
            BRepBuilderAPI_Copy copyOp(allShape, Standard_True);
            if (copyOp.IsDone() && !copyOp.Shape().IsNull()) {
                allShape = copyOp.Shape();
            }
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
            constexpr Standard_Boolean kMeshParallel = Standard_False;
#else
            constexpr Standard_Boolean kMeshParallel = Standard_True;
#endif
            BRepMesh_IncrementalMesh mesher(allShape, 0.6, Standard_False, 0.35, kMeshParallel);
            (void)mesher;
        } catch (const Standard_Failure&) {
        }
    }

    QString svg;
    QTextStream s(&svg);
    s.setRealNumberNotation(QTextStream::FixedNotation);
    s.setRealNumberPrecision(2);

    s << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << sizePx
      << "\" height=\"" << sizePx << "\" viewBox=\"0 0 " << sizePx << " " << sizePx << "\">\n"
      << "  <rect width=\"100%\" height=\"100%\" fill=\"#F8FAFC\"/>\n"
      << "  <line x1=\"" << half << "\" y1=\"0\" x2=\"" << half << "\" y2=\"" << sizePx
      << "\" stroke=\"#CBD5E1\" stroke-width=\"1\"/>\n"
      << "  <line x1=\"0\" y1=\"" << half << "\" x2=\"" << sizePx << "\" y2=\"" << half
      << "\" stroke=\"#CBD5E1\" stroke-width=\"1\"/>\n";

    struct TileSpec { QString id; QString title; int x0; int y0; };
    const TileSpec tiles[4] = {
        {QStringLiteral("front"), QStringLiteral("FRONT"),     0,    0},
        {QStringLiteral("top"),   QStringLiteral("TOP"),       half, 0},
        {QStringLiteral("right"), QStringLiteral("RIGHT"),     0,    half},
        {QStringLiteral("iso"),   QStringLiteral("ISO-ORTHO"), half, half}
    };

    for (const TileSpec& tile : tiles) {
        s << "  <text x=\"" << (tile.x0 + 12) << "\" y=\"" << (tile.y0 + 20)
          << "\" font-family=\"monospace\" font-size=\"12\" fill=\"#475569\">" << tile.title << "</text>\n";

        if (allShape.IsNull()) continue;

        try {
            const auto viewSpec = Model::ViewOrientationMath::findStandardView(tile.id);
            const gp_Dir eyeDir(viewSpec.eyeDirection.x(), viewSpec.eyeDirection.y(), viewSpec.eyeDirection.z());
            const auto rightVec = viewSpec.viewUp.cross(viewSpec.eyeDirection).normalized();
            const gp_Dir rightDir(rightVec.x(), rightVec.y(), rightVec.z());
            const HLRAlgo_Projector projector(gp_Ax2(sceneCenter, eyeDir, rightDir));

            std::vector<Polyline2D> visPolys, hidPolys;
            double minX = 1e18, maxX = -1e18, minY = 1e18, maxY = -1e18;

            if (useFastPolyHlr) {
                Handle(HLRBRep_PolyAlgo) phlr = new HLRBRep_PolyAlgo();
                phlr->Load(allShape);
                phlr->Projector(projector);
                phlr->Update();
                HLRBRep_PolyHLRToShape toPoly;
                toPoly.Update(phlr);
                collectProjectedPolylines(toPoly.VCompound(), opts.curveSampleCount, visPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toPoly.OutLineVCompound(), opts.curveSampleCount, visPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toPoly.Rg1LineVCompound(), opts.curveSampleCount, visPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toPoly.HCompound(), opts.curveSampleCount, hidPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toPoly.OutLineHCompound(), opts.curveSampleCount, hidPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toPoly.Rg1LineHCompound(), opts.curveSampleCount, hidPolys, minX, maxX, minY, maxY);
            } else {
                Handle(HLRBRep_Algo) hlr = new HLRBRep_Algo();
                hlr->Add(allShape, 0);
                hlr->Projector(projector);
                hlr->Update();
                hlr->Hide();

                HLRBRep_HLRToShape toShape(hlr);
                collectProjectedPolylines(toShape.VCompound(), opts.curveSampleCount, visPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toShape.OutLineVCompound(), opts.curveSampleCount, visPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toShape.Rg1LineVCompound(), opts.curveSampleCount, visPolys, minX, maxX, minY, maxY);

                collectProjectedPolylines(toShape.HCompound(), opts.curveSampleCount, hidPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toShape.OutLineHCompound(), opts.curveSampleCount, hidPolys, minX, maxX, minY, maxY);
                collectProjectedPolylines(toShape.Rg1LineHCompound(), opts.curveSampleCount, hidPolys, minX, maxX, minY, maxY);
            }

            if (visPolys.empty() && hidPolys.empty()) continue;

            const double span = std::max({1e-3, maxX - minX, maxY - minY});
            const double midX = 0.5 * (minX + maxX);
            const double midY = 0.5 * (minY + maxY);
            const double scale = (static_cast<double>(half) * 0.76) / span;
            const double cx = tile.x0 + 0.5 * half;
            const double cy = tile.y0 + 0.5 * half;

            auto writeGroup = [&](const std::vector<Polyline2D>& polys, bool hidden) {
                if (polys.empty()) return;
                if (hidden) {
                    s << "  <g class=\"hlr-hidden\" data-view=\"" << tile.id
                      << "\" fill=\"none\" stroke=\"#64748B\" stroke-width=\"0.95\" stroke-dasharray=\"5,3\">\n";
                } else {
                    s << "  <g class=\"hlr-visible\" data-view=\"" << tile.id
                      << "\" fill=\"none\" stroke=\"#0F172A\" stroke-width=\"1.45\">\n";
                }
                for (const auto& pl : polys) {
                    s << "    <polyline points=\"";
                    for (std::size_t i = 0; i < pl.pts.size(); ++i) {
                        if (i > 0) s << ' ';
                        const double sx = cx + (pl.pts[i].first - midX) * scale;
                        const double sy = cy - (pl.pts[i].second - midY) * scale;
                        s << sx << ',' << sy;
                    }
                    s << "\"/>\n";
                    if (hidden) rep.hiddenSegmentCount += static_cast<int>(pl.pts.size() - 1);
                    else rep.visibleSegmentCount += static_cast<int>(pl.pts.size() - 1);
                }
                s << "  </g>\n";
            };

            // Render dashed hidden lines first, then crisp visible lines on top!
            writeGroup(hidPolys, true);
            writeGroup(visPolys, false);
        } catch (const Standard_Failure& ex) {
            rep.errorMessage = QStringLiteral("OCCT TKHLR failure: %1").arg(QLatin1String(ex.GetMessageString()));
            return rep;
        }
    }

    s << "</svg>\n";
    s.flush();
    rep.svgContent = svg;

    if (!outputSvgPath.trimmed().isEmpty()) {
        QFileInfo(outputSvgPath).dir().mkpath(QStringLiteral("."));
        const QByteArray utf8 = svg.toUtf8();
        QSaveFile f(outputSvgPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            f.write(utf8) != utf8.size() || !f.commit()) {
            rep.errorMessage = QStringLiteral("Failed to write HLR SVG to '%1'.").arg(outputSvgPath);
            return rep;
        }
        rep.outputPath = outputSvgPath;
    }

    rep.success = true;
    rep.exportTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return rep;
}

} // namespace TubeCAD::Workspace
