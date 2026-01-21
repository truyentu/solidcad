// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/BOM.h
#pragma once

#include <QString>
#include <vector>

namespace TubeCAD::Model {

class AssemblyDocument;
class PartDocument;

/**
 * @brief Bill of Materials entry
 */
struct BOMEntry {
    int itemNumber = 0;
    QString partNumber;
    QString description;
    int quantity = 1;
    QString material;
    double weight = 0.0;      // kg
    QString notes;
};

/**
 * @brief Bill of Materials generator
 */
class BOMGenerator {
public:
    /**
     * @brief Generate BOM from assembly
     */
    static std::vector<BOMEntry> generateFromAssembly(AssemblyDocument* assembly);

    /**
     * @brief Generate BOM from part (tube list)
     */
    static std::vector<BOMEntry> generateFromPart(PartDocument* part);

    /**
     * @brief Export BOM to CSV
     */
    static bool exportToCSV(const std::vector<BOMEntry>& bom, const QString& path);

    /**
     * @brief Export BOM to Excel (XLSX) - placeholder
     */
    static bool exportToExcel(const std::vector<BOMEntry>& bom, const QString& path);

    /**
     * @brief Export BOM to HTML table
     */
    static bool exportToHTML(const std::vector<BOMEntry>& bom, const QString& path);
};

} // namespace TubeCAD::Model
