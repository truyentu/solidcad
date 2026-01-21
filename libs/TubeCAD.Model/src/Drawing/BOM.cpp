// libs/TubeCAD.Model/src/Drawing/BOM.cpp
#include <TubeCAD/Model/Drawing/BOM.h>
#include <TubeCAD/Model/Documents/AssemblyDocument.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>

#include <QFile>
#include <QTextStream>
#include <QMap>

namespace TubeCAD::Model {

std::vector<BOMEntry> BOMGenerator::generateFromAssembly(AssemblyDocument* assembly) {
    std::vector<BOMEntry> bom;
    if (!assembly) return bom;

    // Count component occurrences
    QMap<QString, int> partCounts;
    QMap<QString, const AssemblyComponent*> partRefs;

    for (const auto& comp : assembly->components()) {
        if (comp.isSuppressed) continue;

        QString key = comp.partPath.isEmpty() ? comp.name : comp.partPath;
        partCounts[key]++;
        if (!partRefs.contains(key)) {
            partRefs[key] = &comp;
        }
    }

    int itemNum = 1;
    for (auto it = partCounts.begin(); it != partCounts.end(); ++it) {
        BOMEntry entry;
        entry.itemNumber = itemNum++;
        entry.partNumber = it.key();
        entry.description = partRefs[it.key()]->name;
        entry.quantity = it.value();
        bom.push_back(entry);
    }

    return bom;
}

std::vector<BOMEntry> BOMGenerator::generateFromPart(PartDocument* part) {
    std::vector<BOMEntry> bom;
    if (!part) return bom;

    int itemNum = 1;
    for (auto* tube : part->tubeFeatures()) {
        BOMEntry entry;
        entry.itemNumber = itemNum++;
        entry.partNumber = QString("TUBE-%1").arg(tube->id());
        entry.description = tube->name();
        entry.quantity = 1;
        entry.material = QString("Steel Tube OD%1 x WT%2")
            .arg(tube->outerDiameter(), 0, 'f', 1)
            .arg(tube->wallThickness(), 0, 'f', 1);
        bom.push_back(entry);
    }

    return bom;
}

bool BOMGenerator::exportToCSV(const std::vector<BOMEntry>& bom, const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&file);

    // Header
    out << "Item,Part Number,Description,Qty,Material,Weight (kg),Notes\n";

    // Data
    for (const auto& entry : bom) {
        out << entry.itemNumber << ","
            << "\"" << entry.partNumber << "\","
            << "\"" << entry.description << "\","
            << entry.quantity << ","
            << "\"" << entry.material << "\","
            << entry.weight << ","
            << "\"" << entry.notes << "\"\n";
    }

    file.close();
    return true;
}

bool BOMGenerator::exportToExcel(const std::vector<BOMEntry>& bom, const QString& path) {
    // TODO: Implement Excel export (requires external library like QXlsx)
    // For now, fallback to CSV
    Q_UNUSED(bom);
    Q_UNUSED(path);
    return false;
}

bool BOMGenerator::exportToHTML(const std::vector<BOMEntry>& bom, const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&file);

    out << "<!DOCTYPE html>\n<html>\n<head>\n";
    out << "<title>Bill of Materials</title>\n";
    out << "<style>\n";
    out << "table { border-collapse: collapse; width: 100%; }\n";
    out << "th, td { border: 1px solid black; padding: 8px; text-align: left; }\n";
    out << "th { background-color: #f2f2f2; }\n";
    out << "</style>\n</head>\n<body>\n";
    out << "<h1>Bill of Materials</h1>\n";
    out << "<table>\n";
    out << "<tr><th>Item</th><th>Part Number</th><th>Description</th>";
    out << "<th>Qty</th><th>Material</th><th>Weight (kg)</th><th>Notes</th></tr>\n";

    for (const auto& entry : bom) {
        out << "<tr>"
            << "<td>" << entry.itemNumber << "</td>"
            << "<td>" << entry.partNumber << "</td>"
            << "<td>" << entry.description << "</td>"
            << "<td>" << entry.quantity << "</td>"
            << "<td>" << entry.material << "</td>"
            << "<td>" << entry.weight << "</td>"
            << "<td>" << entry.notes << "</td>"
            << "</tr>\n";
    }

    out << "</table>\n</body>\n</html>\n";

    file.close();
    return true;
}

} // namespace TubeCAD::Model
