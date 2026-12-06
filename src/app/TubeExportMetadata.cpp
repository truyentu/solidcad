#include "TubeExportMetadata.h"

#include <QCryptographicHash>

namespace TubeCAD::App {

QString sourceFingerprint(const QByteArray& sourceBytes)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(sourceBytes, QCryptographicHash::Sha256).toHex());
}

QJsonObject makeExportMetadata(const QString& fingerprint,
                               int sessionRevision,
                               const TubeCAD::Tube::TubeDatum& datum)
{
    QJsonObject storedDatum;
    storedDatum.insert(QStringLiteral("end"),
                       datum.datumEndIndex == 0 ? QStringLiteral("A") : QStringLiteral("B"));
    storedDatum.insert(QStringLiteral("angularZeroSource"), datum.angularZeroSource);
    storedDatum.insert(QStringLiteral("ybcExportable"), datum.ybcExportable);

    QJsonObject metadata;
    metadata.insert(QStringLiteral("sourceFingerprint"), fingerprint);
    metadata.insert(QStringLiteral("sessionRevision"), sessionRevision);
    metadata.insert(QStringLiteral("datum"), storedDatum);
    return metadata;
}

} // namespace TubeCAD::App
