// libs/TubeCAD.TubeCore/src/TubeDieCatalog.cpp
#include <TubeCAD/TubeCore/TubeDieCatalog.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::TubeCore {

bool BendingDieSpec::isValid() const noexcept
{
    if (id.trimmed().isEmpty()) {
        return false;
    }
    if (!std::isfinite(outerDiameterMm) || !std::isfinite(wallThicknessMm) ||
        !std::isfinite(clrMm) || !std::isfinite(minClampLengthMm) ||
        !std::isfinite(maxBendAngleDeg) || !std::isfinite(springbackDeg)) {
        return false;
    }
    if (outerDiameterMm <= 0.0 || wallThicknessMm <= 0.0) {
        return false;
    }
    if (2.0 * wallThicknessMm >= outerDiameterMm - 1e-6) {
        return false;
    }
    if (clrMm <= 0.5 * outerDiameterMm) {
        return false;
    }
    if (minClampLengthMm < 0.0 || maxBendAngleDeg <= 0.0 || maxBendAngleDeg > 360.0) {
        return false;
    }
    return true;
}

TubeDieCatalog::TubeDieCatalog()
{
    resetDefaults();
}

void TubeDieCatalog::resetDefaults()
{
    m_dies.clear();
    m_dies.reserve(6);

    m_dies.push_back(BendingDieSpec{
        QStringLiteral("die_25x2"),
        QStringLiteral("OD 25.4 x 2.0 mm (CLR 76 / 3D)"),
        25.4,
        2.0,
        76.0,
        50.0,
        180.0,
        0.0
    });

    m_dies.push_back(BendingDieSpec{
        QStringLiteral("die_31_75x2"),
        QStringLiteral("OD 31.75 x 2.0 mm (CLR 95 / 3D)"),
        31.75,
        2.0,
        95.0,
        55.0,
        180.0,
        0.0
    });

    m_dies.push_back(BendingDieSpec{
        QStringLiteral("die_38x2_5"),
        QStringLiteral("OD 38.1 x 2.5 mm (CLR 114 / 3D)"),
        38.1,
        2.5,
        114.0,
        65.0,
        180.0,
        0.0
    });

    m_dies.push_back(BendingDieSpec{
        QStringLiteral("die_44_45x2_5"),
        QStringLiteral("OD 44.45 x 2.5 mm (CLR 127 / 2.86D)"),
        44.45,
        2.5,
        127.0,
        70.0,
        180.0,
        0.0
    });

    m_dies.push_back(BendingDieSpec{
        QStringLiteral("die_48_3x3"),
        QStringLiteral("OD 48.3 x 3.0 mm (CLR 145 / 3D)"),
        48.3,
        3.0,
        145.0,
        75.0,
        180.0,
        0.0
    });

    m_dies.push_back(BendingDieSpec{
        QStringLiteral("die_50_8x3"),
        QStringLiteral("OD 50.8 x 3.0 mm (CLR 152 / 3D)"),
        50.8,
        3.0,
        152.0,
        80.0,
        180.0,
        0.0
    });
}

bool TubeDieCatalog::addOrUpdateDie(const BendingDieSpec& spec)
{
    if (!spec.isValid()) {
        return false;
    }

    const auto it = std::find_if(m_dies.begin(), m_dies.end(), [&](const BendingDieSpec& existing) {
        return existing.id.compare(spec.id, Qt::CaseInsensitive) == 0;
    });
    if (it != m_dies.end()) {
        *it = spec;
    } else {
        m_dies.push_back(spec);
    }
    return true;
}

bool TubeDieCatalog::removeDie(const QString& id)
{
    const auto it = std::remove_if(m_dies.begin(), m_dies.end(), [&](const BendingDieSpec& existing) {
        return existing.id.compare(id, Qt::CaseInsensitive) == 0;
    });
    if (it == m_dies.end()) {
        return false;
    }
    m_dies.erase(it, m_dies.end());
    return true;
}

std::optional<BendingDieSpec> TubeDieCatalog::findById(const QString& id) const
{
    const auto it = std::find_if(m_dies.begin(), m_dies.end(), [&](const BendingDieSpec& existing) {
        return existing.id.compare(id, Qt::CaseInsensitive) == 0;
    });
    if (it == m_dies.end()) {
        return std::nullopt;
    }
    return *it;
}

std::optional<BendingDieSpec> TubeDieCatalog::findMatching(
    double outerDiameterMm,
    double wallThicknessMm,
    double toleranceMm) const
{
    if (!std::isfinite(outerDiameterMm) || !std::isfinite(wallThicknessMm) ||
        !std::isfinite(toleranceMm) || toleranceMm < 0.0) {
        return std::nullopt;
    }

    const BendingDieSpec* best = nullptr;
    double bestScore = std::numeric_limits<double>::infinity();
    for (const BendingDieSpec& die : m_dies) {
        const double dOd = std::abs(die.outerDiameterMm - outerDiameterMm);
        const double dWall = std::abs(die.wallThicknessMm - wallThicknessMm);
        if (dOd <= toleranceMm && dWall <= toleranceMm) {
            const double score = dOd + dWall;
            if (score < bestScore) {
                bestScore = score;
                best = &die;
            }
        }
    }

    if (!best) {
        return std::nullopt;
    }
    return *best;
}

} // namespace TubeCAD::TubeCore
