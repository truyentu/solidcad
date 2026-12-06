// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeDieCatalog.h
#pragma once

#include <QString>

#include <cstddef>
#include <optional>
#include <vector>

namespace TubeCAD::TubeCore {

struct BendingDieSpec {
    QString id;
    QString name;
    double outerDiameterMm = 48.3;
    double wallThicknessMm = 3.0;
    double clrMm = 145.0;
    double minClampLengthMm = 75.0;
    double maxBendAngleDeg = 180.0;
    double springbackDeg = 0.0;

    bool isValid() const noexcept;
};

class TubeDieCatalog {
public:
    TubeDieCatalog();

    void resetDefaults();
    bool addOrUpdateDie(const BendingDieSpec& spec);
    bool removeDie(const QString& id);

    std::optional<BendingDieSpec> findById(const QString& id) const;
    std::optional<BendingDieSpec> findMatching(
        double outerDiameterMm,
        double wallThicknessMm,
        double toleranceMm = 0.35) const;

    const std::vector<BendingDieSpec>& allDies() const noexcept { return m_dies; }
    std::size_t count() const noexcept { return m_dies.size(); }

private:
    std::vector<BendingDieSpec> m_dies;
};

} // namespace TubeCAD::TubeCore
