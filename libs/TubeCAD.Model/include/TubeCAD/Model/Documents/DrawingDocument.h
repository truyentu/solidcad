// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/DrawingDocument.h
#pragma once

#include "IDocument.h"
#include <TubeCAD/Model/Drawing/DrawingView.h>
#include <TubeCAD/Model/Drawing/Annotation.h>
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class PartDocument;
class AssemblyDocument;

/**
 * @brief Drawing sheet size
 */
enum class SheetSize {
    A4,         // 210 x 297 mm
    A3,         // 297 x 420 mm
    A2,         // 420 x 594 mm
    A1,         // 594 x 841 mm
    A0,         // 841 x 1189 mm
    Custom
};

/**
 * @brief Drawing document - 2D views of parts/assemblies
 */
class DrawingDocument : public IDocument {
    Q_OBJECT

public:
    explicit DrawingDocument(QObject* parent = nullptr);
    ~DrawingDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Drawing; }
    QString typeName() const override { return "Drawing"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override { Q_UNUSED(path); return false; }
    bool exportSTL(const QString& path) const override { Q_UNUSED(path); return false; }

    bool exportPDF(const QString& path) const;
    bool exportDXF(const QString& path) const;
    bool exportSVG(const QString& path) const;

    // === Sheet Settings ===
    SheetSize sheetSize() const { return m_sheetSize; }
    void setSheetSize(SheetSize size);

    double sheetWidth() const { return m_sheetWidth; }
    double sheetHeight() const { return m_sheetHeight; }
    void setCustomSheetSize(double width, double height);

    double scale() const { return m_scale; }
    void setScale(double scale);

    // === Views ===
    DrawingView* addView(IDocument* sourceDocument, ViewType viewType);
    bool removeView(int viewId);
    DrawingView* view(int id);
    const std::vector<std::unique_ptr<DrawingView>>& views() const { return m_views; }

    // === Annotations ===
    int addAnnotation(std::unique_ptr<Annotation> annotation);
    bool removeAnnotation(int annotationId);
    Annotation* annotation(int id);
    const std::vector<std::unique_ptr<Annotation>>& annotations() const { return m_annotations; }

    // === Helper: Add specific annotation types ===
    DimensionAnnotation* addDimension(double startX, double startY,
                                       double endX, double endY,
                                       double value);
    NoteAnnotation* addNote(double x, double y, const QString& text);
    BalloonAnnotation* addBalloon(double x, double y, int itemNumber,
                                   double leaderX, double leaderY);

signals:
    void viewAdded(int viewId);
    void viewRemoved(int viewId);
    void annotationAdded(int annotationId);
    void annotationRemoved(int annotationId);
    void sheetSizeChanged();

private:
    void updateSheetDimensions();

    QString m_name = "Untitled Drawing";
    QString m_filePath;
    bool m_isModified = false;

    SheetSize m_sheetSize = SheetSize::A3;
    double m_sheetWidth = 420.0;   // mm
    double m_sheetHeight = 297.0;  // mm
    double m_scale = 1.0;

    std::vector<std::unique_ptr<DrawingView>> m_views;
    std::vector<std::unique_ptr<Annotation>> m_annotations;

    int m_nextViewId = 1;
    int m_nextAnnotationId = 1;
};

} // namespace TubeCAD::Model
