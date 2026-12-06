// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/ShopPackZipWriter.h
// Layer-2 zero-dependency PKZIP archive writer using Qt6::Core DEFLATE + IEEE CRC-32.
#pragma once

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <vector>

namespace TubeCAD::TubeCore {

class ShopPackZipWriter {
public:
    void addEntry(const QString& relativePath, const QByteArray& content);
    bool addFile(const QString& relativePath, const QString& diskFilePath, QString* outError = nullptr);
    void clear();
    int entryCount() const noexcept { return static_cast<int>(m_entries.size()); }

    QByteArray buildZipBytes() const;
    bool writeToFile(const QString& zipFilePath, QString* outError = nullptr) const;

    static std::uint32_t crc32(const char* data, std::size_t size) noexcept;

private:
    struct Entry {
        QByteArray utf8Name;
        QByteArray rawData;
    };

    std::vector<Entry> m_entries;
};

} // namespace TubeCAD::TubeCore
