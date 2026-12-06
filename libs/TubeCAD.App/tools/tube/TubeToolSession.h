// libs/TubeCAD.App/tools/tube/TubeToolSession.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/TubeCore/TubeDieCatalog.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <scan/ScanToolState.h>

#include <Eigen/Core>
#include <QPointer>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

struct TubeHighlightSegment {
    Eigen::Vector3d start = Eigen::Vector3d::Zero();
    Eigen::Vector3d end = Eigen::Vector3d::Zero();
    double radiusMm = 20.0;
    bool isError = true;
    QString label;
};

struct TubeDfmMarker {
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
    int severity = 0; // 0=Safe(Green), 1=Tight(Amber), 2=Collision/Blocked(Red)
    bool isTigPoint = false;
};

struct TubeGhostPreviewData {
    std::vector<TopoDS_Shape> primaryCyanShapes;
    std::vector<TopoDS_Shape> secondaryGreenShapes;
    std::vector<TopoDS_Shape> removedRedShapes;
    std::vector<std::vector<Eigen::Vector3d>> centerlinePolylines;
};

class ITubeToolMetrics {
public:
    virtual ~ITubeToolMetrics() = default;
    virtual QString liveMetricText() const = 0;
    virtual DiagnosticSeverity liveMetricSeverity() const = 0;
    virtual std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const { return {}; }
    virtual void refreshFromAssembly() {}
    virtual bool buildGhostPreview(TubeGhostPreviewData& out) const { Q_UNUSED(out); return false; }
};

struct TubeToolSession {
    TubeCore::TubeFrameAssembly assembly;
    TubeCore::TubeDieCatalog dieCatalog;
    std::vector<TubeHighlightSegment> violationHighlights;
    std::vector<TubeDfmMarker> dfmMarkers;
    TopoDS_Shape weldingJigPreviewShape;
    std::shared_ptr<ScanSessionState> scanState;
    QPointer<Model::PartDocument> partDocument;
    QString lastAutoNotchSummary;
    QString lastFabSummary;
    QString lastDfmStatusText;
    DiagnosticSeverity lastDfmSeverity = DiagnosticSeverity::Info;

    std::function<void()> onAssemblyChanged;
    std::function<void()> onHighlightsChanged;
    std::function<void()> onDfmVisualsChanged;
    std::function<QString(const QString& suggestedName)> requestSaveStlPathCallback;

    void notifyAssemblyChanged() const;
    void setViolationHighlights(std::vector<TubeHighlightSegment> highlights);
    void clearViolationHighlights();
    void notifyDfmVisualsChanged() const;
    void setDfmMarkers(std::vector<TubeDfmMarker> markers);
    void clearDfmMarkers();
    void setWeldingJigPreview(const TopoDS_Shape& shape);
    void clearWeldingJigPreview();

    QString formatMemberChoiceLabel(const TubeCore::TubeFrameMember& member) const;
    int resolveMemberIdFromChoice(
        const PropertyValue& value,
        const std::vector<int>& listedIds) const;

    static double parseNumeric(
        const PropertyValue& value,
        const QString& unit,
        bool& ok);
    static int parseChoiceIndex(
        const PropertyValue& value,
        const QStringList& options);
    static bool parseBool(const PropertyValue& value, bool fallback) noexcept;
    static TubeCore::TubeRole roleFromIndex(int index) noexcept;
    static int indexFromRole(TubeCore::TubeRole role) noexcept;
};

} // namespace TubeCAD::App
