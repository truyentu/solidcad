// libs/TubeCAD.Model/src/Parametric/ParamTypes.cpp
// Layer 2 ParamExpression evaluator, ParamValue (IEEE-754 + Expression) & ParamBag JSON codec (ZERO VTK/QtGui).
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include "Persistence/ProjectSerializerV2Codec.h"

#include <QJsonArray>

#include <cmath>
#include <utility>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

class ExprLexer {
public:
    explicit ExprLexer(const QString& text, const QString& defaultUnit)
        : m_src(text), m_defUnit(defaultUnit.trimmed().toLower()) {}

    std::optional<double> parseFull()
    {
        auto v = parseAddSub(0);
        skipWs();
        if (!v.has_value() || m_pos != m_src.size() || !std::isfinite(v->val)) return std::nullopt;
        return v->val;
    }

private:
    struct TermVal {
        double val = 0.0;
        bool hasUnit = false;
    };

    void skipWs()
    {
        while (m_pos < m_src.size() && m_src[m_pos].isSpace()) ++m_pos;
    }

    std::optional<TermVal> parseAddSub(int depth)
    {
        if (depth > 64) return std::nullopt;
        auto lhs = parseMulDiv(depth);
        if (!lhs.has_value()) return std::nullopt;
        while (true) {
            skipWs();
            if (m_pos >= m_src.size()) break;
            const QChar ch = m_src[m_pos];
            if (ch != QLatin1Char('+') && ch != QLatin1Char('-')) break;
            ++m_pos;
            auto rhs = parseMulDiv(depth);
            if (!rhs.has_value()) return std::nullopt;
            lhs->val = (ch == QLatin1Char('+')) ? (lhs->val + rhs->val) : (lhs->val - rhs->val);
            lhs->hasUnit = lhs->hasUnit || rhs->hasUnit;
        }
        return lhs;
    }

    std::optional<TermVal> parseMulDiv(int depth)
    {
        auto lhs = parseUnary(depth, true);
        if (!lhs.has_value()) return std::nullopt;
        while (true) {
            skipWs();
            if (m_pos >= m_src.size()) break;
            const QChar ch = m_src[m_pos];
            if (ch != QLatin1Char('*') && ch != QLatin1Char('/')) break;
            ++m_pos;
            if (ch == QLatin1Char('/')) {
                auto rhs = parseUnary(depth, false);
                if (!rhs.has_value() || rhs->hasUnit || std::abs(rhs->val) <= 1e-15) return std::nullopt;
                lhs->val /= rhs->val;
                auto suffixed = parseOptionalSuffix(*lhs);
                if (!suffixed.has_value()) return std::nullopt;
                lhs = suffixed;
            } else {
                auto rhs = parseUnary(depth, true);
                if (!rhs.has_value() || (lhs->hasUnit && rhs->hasUnit)) return std::nullopt;
                lhs->val *= rhs->val;
                lhs->hasUnit = lhs->hasUnit || rhs->hasUnit;
            }
        }
        return lhs;
    }

    std::optional<TermVal> parseUnary(int depth, bool allowSuffix)
    {
        if (depth > 64) return std::nullopt;
        skipWs();
        if (m_pos >= m_src.size()) return std::nullopt;
        if (m_src[m_pos] == QLatin1Char('+')) { ++m_pos; return parseUnary(depth + 1, allowSuffix); }
        if (m_src[m_pos] == QLatin1Char('-')) {
            ++m_pos;
            auto v = parseUnary(depth + 1, allowSuffix);
            if (!v.has_value()) return std::nullopt;
            v->val = -(v->val);
            return v;
        }
        return parsePrimary(depth, allowSuffix);
    }

    std::optional<double> applyUnitScale(double raw, const QString& unitToken) const
    {
        if (unitToken.isEmpty()) return raw;
        const QString u = unitToken.toLower();
        if (m_defUnit == QLatin1String("deg")) {
            if (u == QLatin1String("deg") || u == QString(QChar(0x00B0))) return raw;
            if (u == QLatin1String("rad")) return raw * (180.0 / kPi);
            return std::nullopt;
        }
        if (m_defUnit == QLatin1String("mm") || m_defUnit.isEmpty()) {
            if (u == QLatin1String("mm")) return raw;
            if (u == QLatin1String("cm")) return raw * 10.0;
            if (u == QLatin1String("m"))  return raw * 1000.0;
            if (u == QLatin1String("um")) return raw * 0.001;
            if (u == QLatin1String("in") || u == QLatin1String("inch") || u == QLatin1String("\"")) return raw * 25.4;
            if (u == QLatin1String("ft")) return raw * 304.8;
            return std::nullopt;
        }
        return std::nullopt;
    }

    std::optional<TermVal> parsePrimary(int depth, bool allowSuffix)
    {
        skipWs();
        if (m_pos >= m_src.size()) return std::nullopt;
        if (m_src[m_pos] == QLatin1Char('(')) {
            ++m_pos;
            auto inner = parseAddSub(depth + 1);
            skipWs();
            if (!inner.has_value() || m_pos >= m_src.size() || m_src[m_pos] != QLatin1Char(')')) return std::nullopt;
            ++m_pos;
            return allowSuffix ? parseOptionalSuffix(*inner) : inner;
        }

        if (m_src[m_pos].isLetter()) {
            const int idStart = m_pos;
            while (m_pos < m_src.size() && (m_src[m_pos].isLetterOrNumber() || m_src[m_pos] == QLatin1Char('_'))) {
                ++m_pos;
            }
            const QString ident = m_src.mid(idStart, m_pos - idStart);
            if (ident.compare(QLatin1String("pi"), Qt::CaseInsensitive) != 0) return std::nullopt;
            TermVal tv{kPi, false};
            return allowSuffix ? parseOptionalSuffix(tv) : std::optional<TermVal>(tv);
        }

        const int start = m_pos;
        bool hasDigit = false;
        while (m_pos < m_src.size() && (m_src[m_pos].isDigit() || m_src[m_pos] == QLatin1Char('.'))) {
            if (m_src[m_pos].isDigit()) hasDigit = true;
            ++m_pos;
        }
        if (hasDigit && m_pos < m_src.size() && (m_src[m_pos] == QLatin1Char('e') || m_src[m_pos] == QLatin1Char('E'))) {
            const int expPos = m_pos;
            ++m_pos;
            if (m_pos < m_src.size() && (m_src[m_pos] == QLatin1Char('+') || m_src[m_pos] == QLatin1Char('-'))) ++m_pos;
            int expDigits = 0;
            while (m_pos < m_src.size() && m_src[m_pos].isDigit()) { ++m_pos; ++expDigits; }
            if (expDigits == 0) m_pos = expPos;
        }
        if (!hasDigit) return std::nullopt;

        bool ok = false;
        const double raw = m_src.mid(start, m_pos - start).toDouble(&ok);
        if (!ok || !std::isfinite(raw)) return std::nullopt;
        TermVal tv{raw, false};
        return allowSuffix ? parseOptionalSuffix(tv) : std::optional<TermVal>(tv);
    }

    std::optional<TermVal> parseOptionalSuffix(TermVal tv)
    {
        skipWs();
        const int uStart = m_pos;
        while (m_pos < m_src.size() && (m_src[m_pos].isLetter() || m_src[m_pos] == QChar(0x00B0) || m_src[m_pos] == QLatin1Char('"'))) {
            ++m_pos;
        }
        if (m_pos == uStart) return tv;
        if (tv.hasUnit) return std::nullopt;
        auto scaled = applyUnitScale(tv.val, m_src.mid(uStart, m_pos - uStart));
        if (!scaled.has_value()) return std::nullopt;
        return TermVal{*scaled, true};
    }

    QString m_src;
    QString m_defUnit;
    int m_pos = 0;
};

} // namespace

std::optional<double> ParamExpression::evaluateInUnit(const QString& expr, const QString& defaultUnit)
{
    const QString trimmed = expr.trimmed();
    if (trimmed.isEmpty()) return std::nullopt;
    ExprLexer lexer(trimmed, defaultUnit);
    return lexer.parseFull();
}

QString paramKindToString(ParamKind kind)
{
    switch (kind) {
        case ParamKind::LengthMm:     return QStringLiteral("LengthMm");
        case ParamKind::AngleDeg:     return QStringLiteral("AngleDeg");
        case ParamKind::Integer:      return QStringLiteral("Integer");
        case ParamKind::Boolean:      return QStringLiteral("Boolean");
        case ParamKind::EnumChoice:   return QStringLiteral("EnumChoice");
        case ParamKind::String:       return QStringLiteral("String");
        case ParamKind::ObjectIdRef:  return QStringLiteral("ObjectIdRef");
        case ParamKind::ObjectIdList: return QStringLiteral("ObjectIdList");
        case ParamKind::TopoRefSlot:  return QStringLiteral("TopoRefSlot");
        case ParamKind::TopoRefList:  return QStringLiteral("TopoRefList");
        case ParamKind::Vec3Mm:       return QStringLiteral("Vec3Mm");
        case ParamKind::Vec3ListMm:   return QStringLiteral("Vec3ListMm");
        case ParamKind::Plane3D:      return QStringLiteral("Plane3D");
    }
    return QStringLiteral("LengthMm");
}

bool paramKindFromString(const QString& str, ParamKind& out)
{
    if (str == QLatin1String("LengthMm"))     { out = ParamKind::LengthMm; return true; }
    if (str == QLatin1String("AngleDeg"))     { out = ParamKind::AngleDeg; return true; }
    if (str == QLatin1String("Integer"))      { out = ParamKind::Integer; return true; }
    if (str == QLatin1String("Boolean"))      { out = ParamKind::Boolean; return true; }
    if (str == QLatin1String("EnumChoice"))   { out = ParamKind::EnumChoice; return true; }
    if (str == QLatin1String("String"))       { out = ParamKind::String; return true; }
    if (str == QLatin1String("ObjectIdRef"))  { out = ParamKind::ObjectIdRef; return true; }
    if (str == QLatin1String("ObjectIdList")) { out = ParamKind::ObjectIdList; return true; }
    if (str == QLatin1String("TopoRefSlot"))  { out = ParamKind::TopoRefSlot; return true; }
    if (str == QLatin1String("TopoRefList"))  { out = ParamKind::TopoRefList; return true; }
    if (str == QLatin1String("Vec3Mm"))       { out = ParamKind::Vec3Mm; return true; }
    if (str == QLatin1String("Vec3ListMm"))   { out = ParamKind::Vec3ListMm; return true; }
    if (str == QLatin1String("Plane3D"))      { out = ParamKind::Plane3D; return true; }
    return false;
}

ParamValue ParamValue::fromLength(double mm, std::optional<QString> expr)
{
    ParamValue v; v.kind = ParamKind::LengthMm; v.numberVal = mm; v.expression = std::move(expr); return v;
}
ParamValue ParamValue::fromAngle(double deg, std::optional<QString> expr)
{
    ParamValue v; v.kind = ParamKind::AngleDeg; v.numberVal = deg; v.expression = std::move(expr); return v;
}
std::optional<ParamValue> ParamValue::fromLengthExpression(const QString& expr)
{
    auto eval = ParamExpression::evaluateInUnit(expr, QStringLiteral("mm"));
    if (!eval.has_value()) return std::nullopt;
    return fromLength(*eval, expr.trimmed());
}
std::optional<ParamValue> ParamValue::fromAngleExpression(const QString& expr)
{
    auto eval = ParamExpression::evaluateInUnit(expr, QStringLiteral("deg"));
    if (!eval.has_value()) return std::nullopt;
    return fromAngle(*eval, expr.trimmed());
}
ParamValue ParamValue::fromInt(int x) { ParamValue v; v.kind = ParamKind::Integer; v.intVal = x; v.numberVal = x; return v; }
ParamValue ParamValue::fromBool(bool b) { ParamValue v; v.kind = ParamKind::Boolean; v.boolVal = b; return v; }
ParamValue ParamValue::fromEnum(const QString& choice, int indexHint)
{
    ParamValue v; v.kind = ParamKind::EnumChoice; v.stringVal = choice; v.intVal = indexHint; return v;
}
ParamValue ParamValue::fromString(const QString& s) { ParamValue v; v.kind = ParamKind::String; v.stringVal = s; return v; }
ParamValue ParamValue::fromObjectRef(int objectId) { ParamValue v; v.kind = ParamKind::ObjectIdRef; v.intVal = objectId; return v; }
ParamValue ParamValue::fromObjectList(std::vector<int> ids) { ParamValue v; v.kind = ParamKind::ObjectIdList; v.intList = std::move(ids); return v; }
ParamValue ParamValue::fromTopoRef(const TopoRef& ref) { ParamValue v; v.kind = ParamKind::TopoRefSlot; v.topoRef = ref; return v; }
ParamValue ParamValue::fromTopoRefList(std::vector<TopoRef> refs) { ParamValue v; v.kind = ParamKind::TopoRefList; v.topoRefList = std::move(refs); return v; }
ParamValue ParamValue::fromTopoHandle(const QString& handle)
{
    ParamValue v;
    v.kind = ParamKind::TopoRefSlot;
    v.stringVal = handle.trimmed();
    return v;
}
ParamValue ParamValue::fromTopoHandleList(const QStringList& handles)
{
    ParamValue v;
    v.kind = ParamKind::TopoRefList;
    for (const QString& h : handles) {
        const QString t = h.trimmed();
        if (!t.isEmpty()) v.stringList.append(t);
    }
    return v;
}
ParamValue ParamValue::fromVec3(const Eigen::Vector3d& vec) { ParamValue v; v.kind = ParamKind::Vec3Mm; v.vec3Val = vec; return v; }
ParamValue ParamValue::fromVec3List(std::vector<Eigen::Vector3d> pts) { ParamValue v; v.kind = ParamKind::Vec3ListMm; v.vec3List = std::move(pts); return v; }
ParamValue ParamValue::fromPlane(const Geometry::Plane& pl) { ParamValue v; v.kind = ParamKind::Plane3D; v.planeVal = pl; return v; }

QJsonObject ParamValue::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("kind")] = paramKindToString(kind);
    if (expression.has_value() && !expression->isEmpty()) o[QStringLiteral("expr")] = *expression;
    switch (kind) {
        case ParamKind::LengthMm:
        case ParamKind::AngleDeg:    o[QStringLiteral("val")] = numberVal; break;
        case ParamKind::Integer:     o[QStringLiteral("val")] = intVal; break;
        case ParamKind::ObjectIdRef:
            if (intVal <= 0 && !stringVal.isEmpty()) o[QStringLiteral("val")] = stringVal;
            else o[QStringLiteral("val")] = intVal;
            break;
        case ParamKind::Boolean:     o[QStringLiteral("val")] = boolVal; break;
        case ParamKind::EnumChoice:  o[QStringLiteral("val")] = stringVal; o[QStringLiteral("idx")] = intVal; break;
        case ParamKind::String:      o[QStringLiteral("val")] = stringVal; break;
        case ParamKind::ObjectIdList: {
            QJsonArray arr;
            if (!stringList.isEmpty() && stringList.size() == static_cast<qsizetype>(intList.size())) {
                for (qsizetype i = 0; i < stringList.size(); ++i) {
                    if (!stringList[i].isEmpty()) arr.append(stringList[i]);
                    else arr.append(intList[static_cast<std::size_t>(i)]);
                }
            } else {
                for (int id : intList) arr.append(id);
                for (const QString& h : stringList) {
                    if (!h.isEmpty()) arr.append(h);
                }
            }
            o[QStringLiteral("val")] = arr;
            break;
        }
        case ParamKind::TopoRefSlot:
            if (!topoRef.isValidRef() && !stringVal.isEmpty()) {
                o[QStringLiteral("val")] = stringVal;
            } else {
                o[QStringLiteral("val")] = detail::topoRefToJson(topoRef);
            }
            break;
        case ParamKind::TopoRefList: {
            QJsonArray arr;
            for (const auto& tr : topoRefList) arr.append(detail::topoRefToJson(tr));
            for (const QString& h : stringList) arr.append(h);
            o[QStringLiteral("val")] = arr;
            break;
        }
        case ParamKind::Vec3Mm:
            o[QStringLiteral("val")] = detail::vec3ToJson(vec3Val.x(), vec3Val.y(), vec3Val.z());
            break;
        case ParamKind::Vec3ListMm: {
            QJsonArray arr;
            for (const auto& p : vec3List) arr.append(detail::vec3ToJson(p.x(), p.y(), p.z()));
            o[QStringLiteral("val")] = arr;
            break;
        }
        case ParamKind::Plane3D:
            o[QStringLiteral("val")] = detail::planeToJson(planeVal);
            break;
    }
    return o;
}

bool ParamValue::fromJson(const QJsonObject& obj, ParamValue& out, QString* errorOut)
{
    ParamKind k = ParamKind::LengthMm;
    if (!paramKindFromString(obj.value(QStringLiteral("kind")).toString(), k)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid ParamValue kind");
        return false;
    }
    out = ParamValue{};
    out.kind = k;
    if (obj.contains(QStringLiteral("expr")) && obj.value(QStringLiteral("expr")).isString()) {
        const QString ex = obj.value(QStringLiteral("expr")).toString();
        if (!ex.isEmpty()) out.expression = ex;
    }
    switch (k) {
        case ParamKind::LengthMm:
        case ParamKind::AngleDeg:
            return detail::readFiniteDouble(obj, QStringLiteral("val"), out.numberVal, true, 0.0, errorOut);
        case ParamKind::Integer:
            if (!detail::readStrictInt(obj, QStringLiteral("val"), out.intVal, true, 0, errorOut)) return false;
            out.numberVal = out.intVal;
            return true;
        case ParamKind::ObjectIdRef: {
            const QJsonValue v = obj.value(QStringLiteral("val"));
            if (v.isString()) {
                out.stringVal = v.toString().trimmed();
                out.intVal = -1;
                return !out.stringVal.isEmpty();
            }
            if (!detail::readStrictInt(obj, QStringLiteral("val"), out.intVal, true, 0, errorOut)) return false;
            out.numberVal = out.intVal;
            return true;
        }
        case ParamKind::Boolean:
            if (!obj.value(QStringLiteral("val")).isBool()) return false;
            out.boolVal = obj.value(QStringLiteral("val")).toBool();
            return true;
        case ParamKind::EnumChoice:
            out.stringVal = obj.value(QStringLiteral("val")).toString();
            out.intVal = obj.value(QStringLiteral("idx")).toInt(0);
            return true;
        case ParamKind::String:
            out.stringVal = obj.value(QStringLiteral("val")).toString();
            return true;
        case ParamKind::ObjectIdList: {
            if (!obj.value(QStringLiteral("val")).isArray()) return false;
            const QJsonArray arr = obj.value(QStringLiteral("val")).toArray();
            bool hasString = false;
            for (const QJsonValue& iv : arr) {
                if (iv.isString()) { hasString = true; break; }
            }
            if (hasString) out.stringList.reserve(arr.size());
            for (const QJsonValue& iv : arr) {
                if (iv.isString()) {
                    const QString h = iv.toString().trimmed();
                    if (h.isEmpty()) return false;
                    out.intList.push_back(0);
                    out.stringList.append(h);
                } else if (iv.isDouble()) {
                    out.intList.push_back(iv.toInt());
                    if (hasString) out.stringList.append(QString());
                } else {
                    return false;
                }
            }
            return true;
        }
        case ParamKind::TopoRefSlot: {
            const QJsonValue v = obj.value(QStringLiteral("val"));
            if (v.isString()) {
                out.stringVal = v.toString().trimmed();
                return !out.stringVal.isEmpty();
            }
            if (v.isObject() && v.toObject().contains(QStringLiteral("handle")) &&
                !v.toObject().contains(QStringLiteral("creatorFeatureId"))) {
                out.stringVal = v.toObject().value(QStringLiteral("handle")).toString().trimmed();
                return !out.stringVal.isEmpty();
            }
            return detail::jsonToTopoRef(v.toObject(), out.topoRef, errorOut);
        }
        case ParamKind::TopoRefList: {
            if (!obj.value(QStringLiteral("val")).isArray()) return false;
            for (const QJsonValue& tv : obj.value(QStringLiteral("val")).toArray()) {
                if (tv.isString()) {
                    const QString h = tv.toString().trimmed();
                    if (h.isEmpty()) return false;
                    out.stringList.append(h);
                    continue;
                }
                if (tv.isObject() && tv.toObject().contains(QStringLiteral("handle")) &&
                    !tv.toObject().contains(QStringLiteral("creatorFeatureId"))) {
                    const QString h = tv.toObject().value(QStringLiteral("handle")).toString().trimmed();
                    if (h.isEmpty()) return false;
                    out.stringList.append(h);
                    continue;
                }
                TopoRef tr;
                if (!tv.isObject() || !detail::jsonToTopoRef(tv.toObject(), tr, errorOut)) return false;
                out.topoRefList.push_back(tr);
            }
            return true;
        }
        case ParamKind::Vec3Mm: {
            double x = 0, y = 0, z = 0;
            if (!detail::jsonToVec3(obj.value(QStringLiteral("val")), x, y, z)) return false;
            out.vec3Val = Eigen::Vector3d(x, y, z);
            return true;
        }
        case ParamKind::Vec3ListMm: {
            if (!obj.value(QStringLiteral("val")).isArray()) return false;
            for (const QJsonValue& pv : obj.value(QStringLiteral("val")).toArray()) {
                double x = 0, y = 0, z = 0;
                if (!detail::jsonToVec3(pv, x, y, z)) return false;
                out.vec3List.emplace_back(x, y, z);
            }
            return true;
        }
        case ParamKind::Plane3D:
            return detail::jsonToPlane(obj.value(QStringLiteral("val")).toObject(), out.planeVal);
    }
    return false;
}

// === ParamBag ===

bool ParamBag::contains(const QString& key) const { return m_values.find(key) != m_values.end(); }
void ParamBag::set(const QString& key, ParamValue val) { m_values[key] = std::move(val); }
const ParamValue* ParamBag::find(const QString& key) const
{
    auto it = m_values.find(key);
    return (it != m_values.end()) ? &it->second : nullptr;
}

void ParamBag::setLength(const QString& key, double mm, std::optional<QString> expr) { set(key, ParamValue::fromLength(mm, std::move(expr))); }
void ParamBag::setAngle(const QString& key, double deg, std::optional<QString> expr) { set(key, ParamValue::fromAngle(deg, std::move(expr))); }
void ParamBag::setInt(const QString& key, int v) { set(key, ParamValue::fromInt(v)); }
void ParamBag::setBool(const QString& key, bool v) { set(key, ParamValue::fromBool(v)); }
void ParamBag::setEnum(const QString& key, const QString& choice, int idx) { set(key, ParamValue::fromEnum(choice, idx)); }
void ParamBag::setString(const QString& key, const QString& s) { set(key, ParamValue::fromString(s)); }
void ParamBag::setObjectRef(const QString& key, int id) { set(key, ParamValue::fromObjectRef(id)); }
void ParamBag::setObjectList(const QString& key, std::vector<int> ids) { set(key, ParamValue::fromObjectList(std::move(ids))); }
void ParamBag::setTopoRef(const QString& key, const TopoRef& ref) { set(key, ParamValue::fromTopoRef(ref)); }
void ParamBag::setTopoRefList(const QString& key, std::vector<TopoRef> refs) { set(key, ParamValue::fromTopoRefList(std::move(refs))); }
void ParamBag::setVec3(const QString& key, const Eigen::Vector3d& v) { set(key, ParamValue::fromVec3(v)); }
void ParamBag::setVec3List(const QString& key, std::vector<Eigen::Vector3d> pts) { set(key, ParamValue::fromVec3List(std::move(pts))); }
void ParamBag::setPlane(const QString& key, const Geometry::Plane& pl) { set(key, ParamValue::fromPlane(pl)); }

double ParamBag::lengthOr(const QString& key, double fb) const { auto* p = find(key); return p ? p->numberVal : fb; }
double ParamBag::angleOr(const QString& key, double fb) const { auto* p = find(key); return p ? p->numberVal : fb; }
int ParamBag::intOr(const QString& key, int fb) const { auto* p = find(key); return p ? p->intVal : fb; }
bool ParamBag::boolOr(const QString& key, bool fb) const { auto* p = find(key); return p ? p->boolVal : fb; }
QString ParamBag::stringOr(const QString& key, const QString& fb) const { auto* p = find(key); return p ? p->stringVal : fb; }
int ParamBag::objectRefOr(const QString& key, int fb) const { auto* p = find(key); return p ? p->intVal : fb; }
std::vector<int> ParamBag::objectListOr(const QString& key) const { auto* p = find(key); return p ? p->intList : std::vector<int>{}; }
TopoRef ParamBag::topoRefOr(const QString& key) const { auto* p = find(key); return p ? p->topoRef : TopoRef{}; }
std::vector<TopoRef> ParamBag::topoRefListOr(const QString& key) const { auto* p = find(key); return p ? p->topoRefList : std::vector<TopoRef>{}; }
Eigen::Vector3d ParamBag::vec3Or(const QString& key, const Eigen::Vector3d& fb) const { auto* p = find(key); return p ? p->vec3Val : fb; }
std::vector<Eigen::Vector3d> ParamBag::vec3ListOr(const QString& key) const { auto* p = find(key); return p ? p->vec3List : std::vector<Eigen::Vector3d>{}; }
Geometry::Plane ParamBag::planeOr(const QString& key, const Geometry::Plane& fb) const { auto* p = find(key); return p ? p->planeVal : fb; }
std::optional<QString> ParamBag::expressionOf(const QString& key) const { auto* p = find(key); return p ? p->expression : std::nullopt; }

QJsonObject ParamBag::toJson() const
{
    QJsonObject o;
    for (const auto& [k, v] : m_values) o[k] = v.toJson();
    return o;
}

bool ParamBag::fromJson(const QJsonObject& obj, ParamBag& out, QString* errorOut)
{
    out.clear();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (!it.value().isObject()) {
            if (errorOut) *errorOut = QStringLiteral("ParamBag entry '%1' must be an object.").arg(it.key());
            return false;
        }
        ParamValue pv;
        if (!ParamValue::fromJson(it.value().toObject(), pv, errorOut)) return false;
        out.set(it.key(), std::move(pv));
    }
    return true;
}

} // namespace TubeCAD::Model
