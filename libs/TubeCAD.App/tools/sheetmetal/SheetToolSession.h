// libs/TubeCAD.App/tools/sheetmetal/SheetToolSession.h
// Layer-4 headless session & Undo/Ghost state for Sheet Metal interactive tools (ZERO QtWidgets/VTK).
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <scan/ScanToolState.h>

#include <Eigen/Core>
#include <QJsonObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

struct SheetDfmMarker3D {
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
    bool isError = true;
    QString code;
    QString message;
};

struct SheetRipEdge3D {
    Eigen::Vector3d start = Eigen::Vector3d::Zero();
    Eigen::Vector3d end = Eigen::Vector3d::Zero();
    bool isRip = true; // true = dashed red Rip, false = solid green Bend
};

struct SheetGhostPreviewData {
    std::vector<TopoDS_Shape> primaryCyanShapes;
    std::vector<TopoDS_Shape> bendAmberShapes;
    std::vector<TopoDS_Shape> warningRedShapes;
    std::vector<std::vector<Eigen::Vector3d>> etchMagentaPolylines;
    std::vector<SheetDfmMarker3D> dfmMarkers;
    std::vector<SheetRipEdge3D> ripOrBendEdges;
};

class ISheetToolMetrics {
public:
    virtual ~ISheetToolMetrics() = default;
    virtual QString liveMetricText() const = 0;
    virtual DiagnosticSeverity liveMetricSeverity() const = 0;
    virtual std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const { return {}; }
    virtual void refreshFromAssembly() {}
    virtual bool buildGhostPreview(SheetGhostPreviewData& out) const { Q_UNUSED(out); return false; }
};

struct SheetToolSession {
    SheetMetalCore::SheetMetalAssembly assembly;
    QPointer<Model::PartDocument> partDocument;
    std::shared_ptr<ScanSessionState> scanState;
    TubeCore::TubeFrameAssembly* tubeAssembly = nullptr;

    int activePartId = -1;
    bool flattenPreviewActive = false;
    bool triViewActive = false;
    bool foldSimActive = false;
    double foldSimProgress01 = 1.0;

    SheetMetalCore::FlatPatternProjection2D lastFlatPattern;
    SheetMetalCore::PressBrakeDfmReport lastDfmReport;
    QString lastStatusSummary;

    std::function<void()> onAssemblyChanged;
    std::function<void()> onPreviewRefreshRequested;
    std::function<QString(const QString& suggestedName, const QString& filter)> requestSavePathCallback;
    std::function<QString(const QString& title, const QString& filter)> requestOpenPathCallback;

    SheetMetalCore::SheetMetalPart* activePart();
    const SheetMetalCore::SheetMetalPart* activePart() const;
    int createPart(const QString& name, const SheetMetalCore::ShopRuleSpec& rule);
    int recordPartOp(SheetMetalCore::SheetMetalPart& part,
                     SheetMetalCore::SheetOpKind kind,
                     const QString& name,
                     const std::optional<SheetMetalCore::BaseFlangeSpec>& base = std::nullopt);

    void refreshMetricsAndDfm();
    void notifyAssemblyChanged();

    QStringList rulePresetLabels() const;
    QString ruleIdAt(int index) const;
    int activeRuleIndex() const;

    QStringList flangeChoiceLabels(const SheetMetalCore::SheetMetalPart* part) const;
    int flangeIdFromChoice(const SheetMetalCore::SheetMetalPart* part, int choiceIdx) const;

    std::unique_ptr<QUndoCommand> makeSnapshotUndoCommand(
        const QString& label,
        const QJsonObject& beforeJson,
        const QJsonObject& afterJson);

    static double parseNumeric(const PropertyValue& value, const QString& unit, bool& ok);
    static int parseChoiceIndex(const PropertyValue& value, const QStringList& options);
    static bool parseBool(const PropertyValue& value, bool fallback) noexcept;
};

} // namespace TubeCAD::App
