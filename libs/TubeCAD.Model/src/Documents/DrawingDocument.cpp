// libs/TubeCAD.Model/src/Documents/DrawingDocument.cpp
#include <TubeCAD/Model/Documents/DrawingDocument.h>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

namespace TubeCAD::Model {

DrawingDocument::DrawingDocument(QObject* parent)
    : IDocument(parent)
{
}

DrawingDocument::~DrawingDocument() = default;

void DrawingDocument::setName(const QString& name) {
    if (m_name != name) {
        m_name = name;
        emit nameChanged(name);
        setModified(true);
    }
}

void DrawingDocument::setModified(bool modified) {
    if (m_isModified != modified) {
        m_isModified = modified;
        if (modified) {
            emit this->modified();
        }
    }
}

bool DrawingDocument::save() {
    if (m_filePath.isEmpty()) {
        return false;
    }
    return saveAs(m_filePath);
}

bool DrawingDocument::saveAs(const QString& path) {
    QJsonObject root;
    root["name"] = m_name;
    root["type"] = "drawing";
    root["sheetSize"] = static_cast<int>(m_sheetSize);
    root["sheetWidth"] = m_sheetWidth;
    root["sheetHeight"] = m_sheetHeight;
    root["scale"] = m_scale;

    // Save views
    QJsonArray viewsArray;
    for (const auto& view : m_views) {
        QJsonObject vObj;
        vObj["id"] = view->id();
        vObj["name"] = view->name();
        vObj["viewType"] = static_cast<int>(view->viewType());
        vObj["posX"] = view->positionX();
        vObj["posY"] = view->positionY();
        vObj["scale"] = view->scale();
        vObj["rotation"] = view->rotation();
        vObj["showHiddenLines"] = view->showHiddenLines();
        viewsArray.append(vObj);
    }
    root["views"] = viewsArray;

    // Save annotations
    QJsonArray annotationsArray;
    for (const auto& ann : m_annotations) {
        QJsonObject aObj;
        aObj["id"] = ann->id();
        aObj["type"] = ann->typeName();
        aObj["x"] = ann->x();
        aObj["y"] = ann->y();

        if (ann->type() == AnnotationType::Dimension) {
            auto* dim = static_cast<DimensionAnnotation*>(ann.get());
            aObj["dimType"] = static_cast<int>(dim->dimensionType());
            aObj["value"] = dim->value();
            aObj["text"] = dim->text();
        } else if (ann->type() == AnnotationType::Note) {
            auto* note = static_cast<NoteAnnotation*>(ann.get());
            aObj["text"] = note->text();
            aObj["fontSize"] = note->fontSize();
        } else if (ann->type() == AnnotationType::BalloonNote) {
            auto* balloon = static_cast<BalloonAnnotation*>(ann.get());
            aObj["itemNumber"] = balloon->itemNumber();
            aObj["leaderX"] = balloon->leaderX();
            aObj["leaderY"] = balloon->leaderY();
        }

        annotationsArray.append(aObj);
    }
    root["annotations"] = annotationsArray;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }

    file.write(QJsonDocument(root).toJson());
    file.close();

    m_filePath = path;
    setModified(false);
    emit saved();
    return true;
}

bool DrawingDocument::load(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!doc.isObject()) {
        return false;
    }

    QJsonObject root = doc.object();
    m_name = root["name"].toString("Untitled Drawing");
    m_sheetSize = static_cast<SheetSize>(root["sheetSize"].toInt());
    m_sheetWidth = root["sheetWidth"].toDouble(420.0);
    m_sheetHeight = root["sheetHeight"].toDouble(297.0);
    m_scale = root["scale"].toDouble(1.0);

    // Load views
    m_views.clear();
    QJsonArray viewsArray = root["views"].toArray();
    for (const auto& vVal : viewsArray) {
        QJsonObject vObj = vVal.toObject();
        auto view = std::make_unique<DrawingView>(
            nullptr, static_cast<ViewType>(vObj["viewType"].toInt()));
        view->setId(vObj["id"].toInt());
        view->setName(vObj["name"].toString());
        view->setPosition(vObj["posX"].toDouble(), vObj["posY"].toDouble());
        view->setScale(vObj["scale"].toDouble(1.0));
        view->setRotation(vObj["rotation"].toDouble());
        view->setShowHiddenLines(vObj["showHiddenLines"].toBool(true));

        if (view->id() >= m_nextViewId) {
            m_nextViewId = view->id() + 1;
        }
        m_views.push_back(std::move(view));
    }

    m_filePath = path;
    setModified(false);
    emit loaded();
    return true;
}

bool DrawingDocument::exportPDF(const QString& path) const {
    // TODO: Implement PDF export using QPdfWriter
    Q_UNUSED(path);
    return false;
}

bool DrawingDocument::exportDXF(const QString& path) const {
    // TODO: Implement DXF export
    Q_UNUSED(path);
    return false;
}

bool DrawingDocument::exportSVG(const QString& path) const {
    // TODO: Implement SVG export using QSvgGenerator
    Q_UNUSED(path);
    return false;
}

void DrawingDocument::setSheetSize(SheetSize size) {
    m_sheetSize = size;
    updateSheetDimensions();
    emit sheetSizeChanged();
    setModified(true);
}

void DrawingDocument::setCustomSheetSize(double width, double height) {
    m_sheetSize = SheetSize::Custom;
    m_sheetWidth = width;
    m_sheetHeight = height;
    emit sheetSizeChanged();
    setModified(true);
}

void DrawingDocument::setScale(double scale) {
    m_scale = scale;
    setModified(true);
}

void DrawingDocument::updateSheetDimensions() {
    switch (m_sheetSize) {
        case SheetSize::A4:
            m_sheetWidth = 297.0; m_sheetHeight = 210.0; break;
        case SheetSize::A3:
            m_sheetWidth = 420.0; m_sheetHeight = 297.0; break;
        case SheetSize::A2:
            m_sheetWidth = 594.0; m_sheetHeight = 420.0; break;
        case SheetSize::A1:
            m_sheetWidth = 841.0; m_sheetHeight = 594.0; break;
        case SheetSize::A0:
            m_sheetWidth = 1189.0; m_sheetHeight = 841.0; break;
        case SheetSize::Custom:
            // Keep existing dimensions
            break;
    }
}

DrawingView* DrawingDocument::addView(IDocument* sourceDocument, ViewType viewType) {
    auto view = std::make_unique<DrawingView>(sourceDocument, viewType);
    view->setId(m_nextViewId++);

    DrawingView* ptr = view.get();
    m_views.push_back(std::move(view));

    setModified(true);
    emit viewAdded(ptr->id());
    return ptr;
}

bool DrawingDocument::removeView(int viewId) {
    for (auto it = m_views.begin(); it != m_views.end(); ++it) {
        if ((*it)->id() == viewId) {
            m_views.erase(it);
            setModified(true);
            emit viewRemoved(viewId);
            return true;
        }
    }
    return false;
}

DrawingView* DrawingDocument::view(int id) {
    for (auto& v : m_views) {
        if (v->id() == id) {
            return v.get();
        }
    }
    return nullptr;
}

int DrawingDocument::addAnnotation(std::unique_ptr<Annotation> annotation) {
    annotation->setId(m_nextAnnotationId++);
    int id = annotation->id();
    m_annotations.push_back(std::move(annotation));
    setModified(true);
    emit annotationAdded(id);
    return id;
}

bool DrawingDocument::removeAnnotation(int annotationId) {
    for (auto it = m_annotations.begin(); it != m_annotations.end(); ++it) {
        if ((*it)->id() == annotationId) {
            m_annotations.erase(it);
            setModified(true);
            emit annotationRemoved(annotationId);
            return true;
        }
    }
    return false;
}

Annotation* DrawingDocument::annotation(int id) {
    for (auto& a : m_annotations) {
        if (a->id() == id) {
            return a.get();
        }
    }
    return nullptr;
}

DimensionAnnotation* DrawingDocument::addDimension(double startX, double startY,
                                                     double endX, double endY,
                                                     double value) {
    auto dim = std::make_unique<DimensionAnnotation>();
    dim->setExtents(startX, startY, endX, endY);
    dim->setValue(value);
    dim->setPosition((startX + endX) / 2, (startY + endY) / 2);

    DimensionAnnotation* ptr = dim.get();
    addAnnotation(std::move(dim));
    return ptr;
}

NoteAnnotation* DrawingDocument::addNote(double x, double y, const QString& text) {
    auto note = std::make_unique<NoteAnnotation>();
    note->setPosition(x, y);
    note->setText(text);

    NoteAnnotation* ptr = note.get();
    addAnnotation(std::move(note));
    return ptr;
}

BalloonAnnotation* DrawingDocument::addBalloon(double x, double y, int itemNumber,
                                                 double leaderX, double leaderY) {
    auto balloon = std::make_unique<BalloonAnnotation>();
    balloon->setPosition(x, y);
    balloon->setItemNumber(itemNumber);
    balloon->setLeaderEnd(leaderX, leaderY);

    BalloonAnnotation* ptr = balloon.get();
    addAnnotation(std::move(balloon));
    return ptr;
}

} // namespace TubeCAD::Model
