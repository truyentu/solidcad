#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Ax2.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <vector>

using Point = std::array<double, 3>;

static void require(bool condition, const QString& message) {
    if (!condition) throw std::runtime_error(message.toStdString());
}

static double number(const QJsonObject& object, const QString& key) {
    const auto value = object.value(key);
    require(value.isDouble() && std::isfinite(value.toDouble()), "Invalid number: " + key);
    return value.toDouble();
}

static std::vector<double> numbers(const QJsonValue& value, int count) {
    const auto array = value.toArray();
    require(value.isArray() && array.size() == count, "Invalid vector size");
    std::vector<double> result;
    for (const auto& item : array) {
        require(item.isDouble() && std::isfinite(item.toDouble()), "Invalid vector component");
        result.push_back(item.toDouble());
    }
    return result;
}

static void expectNear(double actual, double expected, double tolerance, const QString& label) {
    require(std::isfinite(actual) && std::abs(actual - expected) <= tolerance,
            QStringLiteral("%1: actual=%2 expected=%3 tolerance=%4")
                .arg(label).arg(actual, 0, 'g', 17).arg(expected, 0, 'g', 17).arg(tolerance));
}

static QByteArray readFile(const QString& path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Cannot read fixture: " + path);
    return file.readAll();
}

static QJsonObject jsonObject(const QByteArray& bytes) {
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    require(error.error == QJsonParseError::NoError && document.isObject(), "Invalid fixture JSON");
    return document.object();
}

static void checkBounds(const std::array<double, 6>& actual, const QJsonObject& expected, double tolerance) {
    const auto golden = numbers(expected.value("boundsMm"), 6);
    for (int i = 0; i < 6; ++i) expectNear(actual[i], golden[i], tolerance, "boundsMm");
}

static void checkPoints(const QByteArray& bytes, const QJsonObject& fixture) {
    std::vector<Point> points;
    for (const auto& raw : QString::fromLatin1(bytes).split('\n', Qt::SkipEmptyParts)) {
        const auto fields = raw.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        require(fields.size() == 3, "Point needs exactly three coordinates");
        Point point;
        for (int axis = 0; axis < 3; ++axis) {
            bool ok = false;
            point[axis] = fields[axis].toDouble(&ok);
            require(ok && std::isfinite(point[axis]), "Non-finite/invalid point");
        }
        points.push_back(point);
    }
    const auto expected = fixture.value("expected").toObject();
    require(!points.empty() && static_cast<int>(points.size()) == number(expected, "pointCount"), "pointCount mismatch");
    const double tolerance = number(fixture, "lengthToleranceMm");
    std::array<double, 6> bounds = {std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
        std::numeric_limits<double>::max(), -std::numeric_limits<double>::max(),
        -std::numeric_limits<double>::max(), -std::numeric_limits<double>::max()};
    Point centroid = {0, 0, 0};
    const bool plane = fixture.value("kind").toString() == "plane-points";
    const auto normal = numbers(expected.value(plane ? "normal" : "axis"), 3);
    double normalNorm = 0;
    for (double component : normal) normalNorm += component * component;
    expectNear(normalNorm, 1.0, 1e-12, "unit normal/axis");
    const auto center = plane ? std::vector<double>{0, 0, 0} : numbers(expected.value("centerMm"), 3);
    for (const auto& point : points) {
        double projection = 0;
        double squaredRadius = 0;
        for (int axis = 0; axis < 3; ++axis) {
            centroid[axis] += point[axis] / points.size();
            bounds[axis] = std::min(bounds[axis], point[axis]);
            bounds[axis + 3] = std::max(bounds[axis + 3], point[axis]);
            projection += (point[axis] - center[axis]) * normal[axis];
            squaredRadius += (point[axis] - center[axis]) * (point[axis] - center[axis]);
        }
        if (plane) {
            expectNear(projection, number(expected, "planeOffsetMm"), tolerance, "plane residual");
        } else {
            expectNear(projection, 0, tolerance, "circle plane residual");
            expectNear(std::sqrt(squaredRadius), number(expected, "radiusMm"), tolerance, "circle radius");
        }
    }
    const auto goldenCentroid = numbers(expected.value("centroidMm"), 3);
    for (int axis = 0; axis < 3; ++axis) expectNear(centroid[axis], goldenCentroid[axis], tolerance, "centroidMm");
    checkBounds(bounds, expected, tolerance);
}

static void checkCad(const QByteArray& bytes, const QJsonObject& fixture) {
    const auto recipe = jsonObject(bytes);
    const QString kind = fixture.value("kind").toString();
    require(recipe.value("kind").toString() == kind, "Recipe kind mismatch");
    TopoDS_Shape base, cutter;
    if (kind == "bracket-through-hole") {
        const auto size = numbers(recipe.value("baseSizeMm"), 3);
        const auto center = numbers(recipe.value("holeCenterXYMm"), 2);
        require(size[0] > 0 && size[1] > 0 && size[2] > 0 && number(recipe, "holeRadiusMm") > 0, "Invalid bracket dimensions");
        base = BRepPrimAPI_MakeBox(size[0], size[1], size[2]).Shape();
        cutter = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(center[0], center[1], -1), gp_Dir(0, 0, 1)),
                                          number(recipe, "holeRadiusMm"), size[2] + 2).Shape();
    } else {
        require(kind == "straight-annular-tube", "Unsupported CAD fixture");
        const double outer = number(recipe, "outerRadiusMm"), inner = number(recipe, "innerRadiusMm");
        const double length = number(recipe, "lengthMm");
        const auto axis = numbers(recipe.value("axis"), 3);
        require(axis == std::vector<double>({1, 0, 0}), "Tube recipe axis must be X");
        require(outer > inner && inner > 0 && length > 0, "Invalid tube dimensions");
        base = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), outer, length).Shape();
        cutter = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-1, 0, 0), gp_Dir(1, 0, 0)), inner, length + 2).Shape();
    }
    BRepAlgoAPI_Cut cut(base, cutter);
    require(cut.IsDone(), "CAD fixture Boolean failed");
    const auto shape = cut.Shape();
    require(!shape.IsNull() && BRepCheck_Analyzer(shape).IsValid(), "Invalid CAD fixture shape");
    int solids = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_SOLID); explorer.More(); explorer.Next()) ++solids;
    const auto expected = fixture.value("expected").toObject();
    require(solids == number(expected, "solidCount"), "solidCount mismatch");
    const double volumeTolerance = number(fixture, "volumeToleranceMm3");
    require(volumeTolerance > 0, "Volume tolerance must be positive");
    GProp_GProps properties;
    BRepGProp::VolumeProperties(shape, properties);
    expectNear(properties.Mass(), number(expected, "volumeMm3"), volumeTolerance, "volumeMm3");
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    std::array<double, 6> bounds;
    box.Get(bounds[0], bounds[1], bounds[2], bounds[3], bounds[4], bounds[5]);
    checkBounds(bounds, expected, number(fixture, "lengthToleranceMm"));
}

int main(int argc, char** argv) {
    try {
        QString root = QStringLiteral(SCAN_CAD_FIXTURE_ROOT);
        if (argc == 3 && QString::fromLocal8Bit(argv[1]) == "--root") root = QString::fromLocal8Bit(argv[2]);
        else require(argc == 1, "Usage: test_scan_cad_fixtures [--root directory]");
        const auto manifest = jsonObject(readFile(QDir(root).filePath("manifest.json")));
        require(number(manifest, "schemaVersion") == 1, "Unsupported manifest schema");
        const auto fixtures = manifest.value("fixtures").toArray();
        require(fixtures.size() == 4, "Expected four synthetic fixtures");
        std::set<QString> ids;
        for (const auto& value : fixtures) {
            require(value.isObject(), "Invalid fixture entry");
            const auto fixture = value.toObject();
            const QString id = fixture.value("id").toString();
            require(!id.isEmpty() && ids.insert(id).second, "Empty/duplicate fixture ID");
            require(fixture.value("units").toString() == "mm", "Fixture units must be mm");
            require(fixture.value("frame").toString() == "RH_WORLD_XYZ", "Invalid fixture frame");
            require(fixture.value("sourceKind").toString() == "synthetic", "Do not relabel synthetic fixture as real");
            require(!fixture.value("coverage").toString().isEmpty() && !fixture.value("purpose").toString().isEmpty(), "Missing coverage/purpose");
            const auto provenance = fixture.value("provenance").toObject();
            require(!provenance.value("origin").toString().isEmpty() && !provenance.value("revision").toString().isEmpty() &&
                    !provenance.value("expectedBasis").toString().isEmpty(), "Missing provenance/expected basis");
            require(number(fixture, "lengthToleranceMm") > 0, "Length tolerance must be positive");
            const QString file = fixture.value("file").toString();
            require(!file.isEmpty() && QFileInfo(file).fileName() == file && file != "." && file != "..", "Fixture path must be a local filename");
            const auto bytes = readFile(QDir(root).filePath(file));
            const auto hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
            require(QString::fromLatin1(hash) == fixture.value("sha256").toString(), "SHA256 mismatch: " + id);
            const QString kind = fixture.value("kind").toString();
            if (kind == "plane-points" || kind == "circle-points") checkPoints(bytes, fixture);
            else checkCad(bytes, fixture);
            std::cout << "PASS fixture " << id.toStdString() << std::endl;
        }
        require(ids == std::set<QString>({"plane-grid", "hole-perimeter", "bracket-hole", "straight-tube"}), "Required fixture IDs missing");
        require(manifest.value("realScan").toObject().value("status").toString() == "pending-user-input", "Real-scan intake requires separate verification");
        std::cout << "test_scan_cad_fixtures OK:4 synthetic; real scan PENDING user input" << std::endl;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL ScanCadFixtureTest: " << error.what() << std::endl;
        return 1;
    }
}
