// libs/TubeCAD.App/tools/sketch/SketchToolState.h
// Shared active-sketch session state and safe snapshot/restore undo helpers (headless Layer-4).
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <scan/ScanToolState.h>

#include <QPointer>
#include <QString>
#include <QUndoCommand>

#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>

#include <functional>
#include <memory>
#include <set>
#include <vector>

namespace TubeCAD::App {

using ISketchToolMetrics = IScanToolMetrics;

struct SketchSnapshot {
    struct PointRec {
        int id = -1;
        double x = 0.0;
        double y = 0.0;
        bool construction = false;
    };
    struct LineRec {
        int id = -1;
        int startId = -1;
        int endId = -1;
        bool construction = false;
    };
    struct CircleRec {
        int id = -1;
        int centerId = -1;
        double radius = 0.0;
        bool construction = false;
    };
    struct ArcRec {
        int id = -1;
        int centerId = -1;
        int startId = -1;
        int endId = -1;
        bool construction = false;
    };

    std::vector<PointRec> points;
    std::vector<LineRec> lines;
    std::vector<CircleRec> circles;
    std::vector<ArcRec> arcs;
    std::vector<Model::SketchConstraintRecord> constraints;
    std::vector<Model::DimensionInfo> dimensions;
    int nextEntityId = 1;
    int nextConstraintId = 1;
    int nextDimensionId = 1;
};

struct ExternalDatumPoint3D {
    QString name;
    Eigen::Vector3d pos = Eigen::Vector3d::Zero();
};

struct ExternalDatumAxis3D {
    QString name;
    Eigen::Vector3d p1 = Eigen::Vector3d::Zero();
    Eigen::Vector3d p2 = Eigen::Vector3d::UnitZ();
};

struct SketchToolState {
    QPointer<Model::PartDocument> partDocument;
    int activeSketchId = -1;
    std::shared_ptr<ScanSessionState> scanState;
    std::set<int> selectedEntityIds;
    std::function<void(int sketchId)> onSketchModified;
    std::function<std::vector<ExternalDatumPoint3D>()> externalPointsProvider;
    std::function<std::vector<ExternalDatumAxis3D>()> externalAxesProvider;
    std::function<std::vector<TopoDS_Shape>()> externalShapesProvider;
    std::vector<TopoDS_Edge> pickedConvertEdges;

    Model::Sketch* activeSketch() const
    {
        return (partDocument && activeSketchId >= 0)
            ? partDocument->sketch(activeSketchId)
            : nullptr;
    }

    void notifySketchModified(int sketchId = -1) const
    {
        if (onSketchModified) {
            onSketchModified(sketchId >= 0 ? sketchId : activeSketchId);
        }
    }
};

SketchSnapshot captureSketchSnapshot(const Model::Sketch& sketch);
void restoreSketchSnapshot(Model::Sketch& sketch, const SketchSnapshot& snapshot);

class SketchEntitiesUndoCommand : public QUndoCommand {
public:
    SketchEntitiesUndoCommand(std::weak_ptr<SketchToolState> state,
                              int expectedSketchId,
                              SketchSnapshot before,
                              SketchSnapshot after,
                              const QString& text,
                              bool alreadyApplied = false);

    void redo() override;
    void undo() override;

private:
    void applySnapshot(const SketchSnapshot& snap);

    std::weak_ptr<SketchToolState> m_state;
    int m_expectedSketchId = -1;
    SketchSnapshot m_before;
    SketchSnapshot m_after;
    bool m_alreadyApplied = false;
};

} // namespace TubeCAD::App
