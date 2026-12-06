// libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/ParamTypes.h
// Layer 2 canonical parameter specification, IEEE-754 + expression value & bag (ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace TubeCAD::Model {

enum class ParamKind {
    LengthMm,
    AngleDeg,
    Integer,
    Boolean,
    EnumChoice,
    String,
    ObjectIdRef,
    ObjectIdList,
    TopoRefSlot,
    TopoRefList,
    Vec3Mm,
    Vec3ListMm,
    Plane3D
};

namespace TopoPickMask {
constexpr std::uint32_t None        = 0u;
constexpr std::uint32_t Sketch      = 1u << 0;
constexpr std::uint32_t SolidBody   = 1u << 1;
constexpr std::uint32_t PlanarFace  = 1u << 2;
constexpr std::uint32_t AnyFace     = 1u << 3;
constexpr std::uint32_t SolidEdge   = 1u << 4;
constexpr std::uint32_t DatumPlane  = 1u << 5;
constexpr std::uint32_t TubeMember  = 1u << 6;
} // namespace TopoPickMask

class ParamExpression {
public:
    // Evaluates arithmetic expressions (+, -, *, /, parentheses) with unit suffixes ("mm", "cm", "m", "in", "inch", "deg", "rad").
    static std::optional<double> evaluateInUnit(const QString& expr, const QString& defaultUnit);
};

struct ParamValue {
    ParamKind kind = ParamKind::LengthMm;
    double numberVal = 0.0;                 // Canonical IEEE-754 double in mm or deg
    int intVal = 0;
    bool boolVal = false;
    QString stringVal;
    QStringList stringList;                 // Optional unresolved TopoRef handles (e.g. ["B1.E5", "B1.E8"])
    std::optional<QString> expression;      // Preserved parametric formula (e.g. "48.3 / 2 + 1.5")
    std::vector<int> intList;
    TopoRef topoRef;
    std::vector<TopoRef> topoRefList;
    Eigen::Vector3d vec3Val = Eigen::Vector3d::Zero();
    std::vector<Eigen::Vector3d> vec3List;
    Geometry::Plane planeVal = Geometry::Plane::XY();

    static ParamValue fromLength(double mm, std::optional<QString> expr = std::nullopt);
    static ParamValue fromAngle(double deg, std::optional<QString> expr = std::nullopt);
    static std::optional<ParamValue> fromLengthExpression(const QString& expr);
    static std::optional<ParamValue> fromAngleExpression(const QString& expr);
    static ParamValue fromInt(int v);
    static ParamValue fromBool(bool v);
    static ParamValue fromEnum(const QString& choice, int indexHint = 0);
    static ParamValue fromString(const QString& s);
    static ParamValue fromObjectRef(int objectId);
    static ParamValue fromObjectList(std::vector<int> ids);
    static ParamValue fromTopoRef(const TopoRef& ref);
    static ParamValue fromTopoRefList(std::vector<TopoRef> refs);
    static ParamValue fromTopoHandle(const QString& handle);
    static ParamValue fromTopoHandleList(const QStringList& handles);
    static ParamValue fromVec3(const Eigen::Vector3d& v);
    static ParamValue fromVec3List(std::vector<Eigen::Vector3d> pts);
    static ParamValue fromPlane(const Geometry::Plane& pl);

    double numberValue() const noexcept { return numberVal; }
    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject& obj, ParamValue& out, QString* errorOut = nullptr);
};

class ParamBag {
public:
    ParamBag() = default;

    bool contains(const QString& key) const;
    bool empty() const noexcept { return m_values.empty(); }
    std::size_t size() const noexcept { return m_values.size(); }
    void clear() noexcept { m_values.clear(); }

    void set(const QString& key, ParamValue val);
    const ParamValue* find(const QString& key) const;
    const std::map<QString, ParamValue>& entries() const noexcept { return m_values; }

    void setLength(const QString& key, double mm, std::optional<QString> expr = std::nullopt);
    void setAngle(const QString& key, double deg, std::optional<QString> expr = std::nullopt);
    void setInt(const QString& key, int v);
    void setBool(const QString& key, bool v);
    void setEnum(const QString& key, const QString& choice, int indexHint = 0);
    void setString(const QString& key, const QString& s);
    void setObjectRef(const QString& key, int objectId);
    void setObjectList(const QString& key, std::vector<int> ids);
    void setTopoRef(const QString& key, const TopoRef& ref);
    void setTopoRefList(const QString& key, std::vector<TopoRef> refs);
    void setVec3(const QString& key, const Eigen::Vector3d& v);
    void setVec3List(const QString& key, std::vector<Eigen::Vector3d> pts);
    void setPlane(const QString& key, const Geometry::Plane& pl);

    double lengthOr(const QString& key, double fallback) const;
    double angleOr(const QString& key, double fallback) const;
    int intOr(const QString& key, int fallback) const;
    bool boolOr(const QString& key, bool fallback) const;
    QString stringOr(const QString& key, const QString& fallback = QString()) const;
    int objectRefOr(const QString& key, int fallback = -1) const;
    std::vector<int> objectListOr(const QString& key) const;
    TopoRef topoRefOr(const QString& key) const;
    std::vector<TopoRef> topoRefListOr(const QString& key) const;
    Eigen::Vector3d vec3Or(const QString& key, const Eigen::Vector3d& fallback) const;
    std::vector<Eigen::Vector3d> vec3ListOr(const QString& key) const;
    Geometry::Plane planeOr(const QString& key, const Geometry::Plane& fallback) const;
    std::optional<QString> expressionOf(const QString& key) const;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject& obj, ParamBag& out, QString* errorOut = nullptr);

private:
    std::map<QString, ParamValue> m_values;
};

struct ParamSpec {
    QString key;
    QString displayLabel;
    ParamKind kind = ParamKind::LengthMm;
    ParamValue defaultValue;
    double minVal = -1e9;
    double maxVal = +1e9;
    double stepVal = 1.0;
    QStringList enumOptions;
    std::uint32_t topoMask = TopoPickMask::None;
    int minPickCount = 0;
    int maxPickCount = 1;
    bool editableInCard = true;
};

struct ParamValidation {
    bool ok = true;
    QString errorCode;
    QString message;

    static ParamValidation pass() { return {true, {}, {}}; }
    static ParamValidation fail(const QString& code, const QString& msg) { return {false, code, msg}; }
};

QString paramKindToString(ParamKind kind);
bool paramKindFromString(const QString& str, ParamKind& out);

} // namespace TubeCAD::Model
