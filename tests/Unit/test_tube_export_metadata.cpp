#include <app/TubeExportMetadata.h>

#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_EQ(a, b) \
    if (!((a) == (b))) { std::cerr << "FAIL " << __LINE__ << ": " #a " != " #b << std::endl; return 1; }

static int testMetadataPairsFingerprintRevisionAndDatum() {
    TubeCAD::Tube::TubeDatum datum;
    datum.datumEndIndex = 0;
    datum.angularZeroSource = QStringLiteral("firstBendExtrados");
    datum.ybcExportable = true;

    const QString fingerprint = TubeCAD::App::sourceFingerprint(QByteArray("source-step-bytes"));
    const QJsonObject metadata = TubeCAD::App::makeExportMetadata(fingerprint, 7, datum);

    EXPECT_EQ(fingerprint.size(), 64);
    EXPECT_EQ(metadata.value(QStringLiteral("sourceFingerprint")).toString(), fingerprint);
    EXPECT_EQ(metadata.value(QStringLiteral("sessionRevision")).toInt(), 7);
    const QJsonObject storedDatum = metadata.value(QStringLiteral("datum")).toObject();
    EXPECT_EQ(storedDatum.value(QStringLiteral("end")).toString(), QStringLiteral("A"));
    EXPECT_EQ(storedDatum.value(QStringLiteral("angularZeroSource")).toString(),
              QStringLiteral("firstBendExtrados"));
    EXPECT_TRUE(storedDatum.value(QStringLiteral("ybcExportable")).toBool());
    return 0;
}

int main() {
    if (int result = testMetadataPairsFingerprintRevisionAndDatum()) return result;
    std::cout << "test_tube_export_metadata OK" << std::endl;
    return 0;
}
