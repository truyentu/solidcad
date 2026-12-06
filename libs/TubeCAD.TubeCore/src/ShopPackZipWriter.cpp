// libs/TubeCAD.TubeCore/src/ShopPackZipWriter.cpp
#include <TubeCAD/TubeCore/ShopPackZipWriter.h>

#include <QFile>
#include <QSaveFile>

#include <array>

namespace TubeCAD::TubeCore {

namespace {

const std::array<std::uint32_t, 256>& crc32Table()
{
    static const std::array<std::uint32_t, 256> kTable = []() {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1U) ? (0xEDB88320U ^ (c >> 1U)) : (c >> 1U);
            }
            t[i] = c;
        }
        return t;
    }();
    return kTable;
}

void appendU16(QByteArray& buf, std::uint16_t v)
{
    buf.append(static_cast<char>(v & 0xFFU));
    buf.append(static_cast<char>((v >> 8U) & 0xFFU));
}

void appendU32(QByteArray& buf, std::uint32_t v)
{
    buf.append(static_cast<char>(v & 0xFFU));
    buf.append(static_cast<char>((v >> 8U) & 0xFFU));
    buf.append(static_cast<char>((v >> 16U) & 0xFFU));
    buf.append(static_cast<char>((v >> 24U) & 0xFFU));
}

QByteArray normalizeZipPath(const QString& relativePath)
{
    QString clean = relativePath.trimmed();
    clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (clean.startsWith(QLatin1Char('/'))) clean.remove(0, 1);
    return clean.toUtf8();
}

// Converts Qt qCompress (4-byte big-endian length + 2-byte zlib header + raw deflate + 4-byte adler32)
// into a pure RFC 1951 raw DEFLATE stream for PKZIP method 8.
bool tryDeflateRaw(const QByteArray& raw, QByteArray& outDeflated)
{
    if (raw.isEmpty()) return false;
    const QByteArray z = qCompress(raw, 6);
    // qCompress payload layout: [0..3]=uncompressedLenBE, [4..5]=zlib CMF/FLG, [6..N-5]=raw deflate, [N-4..N-1]=adler32
    if (z.size() <= 10) return false;
    const unsigned char cmf = static_cast<unsigned char>(z[4]);
    const unsigned char flg = static_cast<unsigned char>(z[5]);
    if ((cmf & 0x0FU) != 8U || (flg & 0x20U) != 0U) return false; // require deflate without preset dict
    const qsizetype rawLen = z.size() - 10;
    if (rawLen <= 0 || rawLen >= raw.size()) return false;
    outDeflated = z.mid(6, rawLen);
    return true;
}

} // namespace

std::uint32_t ShopPackZipWriter::crc32(const char* data, std::size_t size) noexcept
{
    const auto& table = crc32Table();
    std::uint32_t crc = 0xFFFFFFFFU;
    const auto* bytes = reinterpret_cast<const unsigned char*>(data);
    for (std::size_t i = 0; i < size; ++i) {
        crc = table[(crc ^ bytes[i]) & 0xFFU] ^ (crc >> 8U);
    }
    return crc ^ 0xFFFFFFFFU;
}

void ShopPackZipWriter::addEntry(const QString& relativePath, const QByteArray& content)
{
    const QByteArray name = normalizeZipPath(relativePath);
    if (name.isEmpty()) return;
    m_entries.push_back({name, content});
}

bool ShopPackZipWriter::addFile(const QString& relativePath, const QString& diskFilePath, QString* outError)
{
    QFile f(diskFilePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (outError) *outError = QStringLiteral("Cannot read file '%1': %2").arg(diskFilePath, f.errorString());
        return false;
    }
    addEntry(relativePath, f.readAll());
    return true;
}

void ShopPackZipWriter::clear()
{
    m_entries.clear();
}

QByteArray ShopPackZipWriter::buildZipBytes() const
{
    struct CentralRecord {
        QByteArray utf8Name;
        std::uint16_t method = 0;
        std::uint32_t crc = 0;
        std::uint32_t compSize = 0;
        std::uint32_t rawSize = 0;
        std::uint32_t localOffset = 0;
    };

    QByteArray out;
    std::vector<CentralRecord> records;
    records.reserve(m_entries.size());

    // DOS timestamp: 2026-01-01 00:00:00 (deterministic, valid in Windows Explorer)
    constexpr std::uint16_t kDosTime = 0x0000U;
    constexpr std::uint16_t kDosDate = 0x5C21U;
    constexpr std::uint16_t kUtf8Flag = 0x0800U;

    for (const auto& entry : m_entries) {
        const std::uint32_t crc = crc32(entry.rawData.constData(), static_cast<std::size_t>(entry.rawData.size()));
        QByteArray payload;
        std::uint16_t method = 0; // STORE
        if (tryDeflateRaw(entry.rawData, payload)) {
            method = 8; // DEFLATE
        } else {
            payload = entry.rawData;
        }

        const std::uint32_t localOffset = static_cast<std::uint32_t>(out.size());
        const std::uint32_t compSize = static_cast<std::uint32_t>(payload.size());
        const std::uint32_t rawSize = static_cast<std::uint32_t>(entry.rawData.size());
        const std::uint16_t nameLen = static_cast<std::uint16_t>(entry.utf8Name.size());

        // Local File Header (30 bytes + filename + payload)
        appendU32(out, 0x04034B50U);
        appendU16(out, 20U);       // version needed to extract (2.0)
        appendU16(out, kUtf8Flag); // UTF-8 filename flag
        appendU16(out, method);
        appendU16(out, kDosTime);
        appendU16(out, kDosDate);
        appendU32(out, crc);
        appendU32(out, compSize);
        appendU32(out, rawSize);
        appendU16(out, nameLen);
        appendU16(out, 0U);        // extra field length
        out.append(entry.utf8Name);
        out.append(payload);

        records.push_back({entry.utf8Name, method, crc, compSize, rawSize, localOffset});
    }

    const std::uint32_t cdOffset = static_cast<std::uint32_t>(out.size());
    for (const auto& rec : records) {
        const std::uint16_t nameLen = static_cast<std::uint16_t>(rec.utf8Name.size());
        // Central Directory File Header (46 bytes + filename)
        appendU32(out, 0x02014B50U);
        appendU16(out, 20U);       // version made by
        appendU16(out, 20U);       // version needed
        appendU16(out, kUtf8Flag);
        appendU16(out, rec.method);
        appendU16(out, kDosTime);
        appendU16(out, kDosDate);
        appendU32(out, rec.crc);
        appendU32(out, rec.compSize);
        appendU32(out, rec.rawSize);
        appendU16(out, nameLen);
        appendU16(out, 0U);        // extra
        appendU16(out, 0U);        // comment
        appendU16(out, 0U);        // disk start
        appendU16(out, 0U);        // internal attr
        appendU32(out, 0U);        // external attr
        appendU32(out, rec.localOffset);
        out.append(rec.utf8Name);
    }

    const std::uint32_t cdSize = static_cast<std::uint32_t>(out.size()) - cdOffset;
    const std::uint16_t count = static_cast<std::uint16_t>(records.size());
    // End of Central Directory Record (22 bytes)
    appendU32(out, 0x06054B50U);
    appendU16(out, 0U);
    appendU16(out, 0U);
    appendU16(out, count);
    appendU16(out, count);
    appendU32(out, cdSize);
    appendU32(out, cdOffset);
    appendU16(out, 0U);
    return out;
}

bool ShopPackZipWriter::writeToFile(const QString& zipFilePath, QString* outError) const
{
    const QByteArray zipBytes = buildZipBytes();
    QSaveFile file(zipFilePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outError) *outError = QStringLiteral("Cannot open ZIP '%1': %2").arg(zipFilePath, file.errorString());
        return false;
    }
    if (file.write(zipBytes) != zipBytes.size()) {
        file.cancelWriting();
        if (outError) *outError = QStringLiteral("Failed to write complete ZIP archive '%1'.").arg(zipFilePath);
        return false;
    }
    if (!file.commit()) {
        if (outError) *outError = QStringLiteral("Failed to commit ZIP archive '%1': %2").arg(zipFilePath, file.errorString());
        return false;
    }
    return true;
}

} // namespace TubeCAD::TubeCore
