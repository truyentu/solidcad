#include <core/tube/YbcBaselineComparison.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using TubeCAD::Tube::YbcComparisonStatus;
using TubeCAD::Tube::compareYbcToBaseline;

static QJsonObject row(double y, double b, double c, double larc, double radius) {
    QJsonObject r;
    r.insert(QStringLiteral("Y"), y);
    r.insert(QStringLiteral("B"), b);
    r.insert(QStringLiteral("C"), c);
    r.insert(QStringLiteral("Larc"), larc);
    r.insert(QStringLiteral("Radius"), radius);
    return r;
}

static QJsonObject ybcDoc(const QJsonArray& rows, double lsum) {
    QJsonObject tube;
    tube.insert(QStringLiteral("name"), QStringLiteral("Tube_0"));
    tube.insert(QStringLiteral("Lsum"), lsum);
    tube.insert(QStringLiteral("YBC"), rows);
    QJsonArray tubes;
    tubes.append(tube);
    QJsonObject doc;
    doc.insert(QStringLiteral("tube_count"), 1);
    doc.insert(QStringLiteral("tubes"), tubes);
    return doc;
}

static QJsonObject sample() {
    return ybcDoc({row(100.0, 90.0, 45.0, 157.08, 100.0),
                   row(50.0, 0.0, 0.0, 0.0, 0.0)}, 307.08);
}

static int testAbsentGoldenIsNotComparable() {
    const auto result = compareYbcToBaseline(sample(), std::nullopt);
    EXPECT_TRUE(result.status == YbcComparisonStatus::NotComparable);
    return 0;
}

static int testIdenticalIsMatch() {
    const auto result = compareYbcToBaseline(sample(), sample());
    EXPECT_TRUE(result.status == YbcComparisonStatus::Match);
    EXPECT_TRUE(result.differences.isEmpty());
    return 0;
}

static int testSignFlipOfCIsMismatchWithFieldDiff() {
    const QJsonObject golden = ybcDoc({row(100.0, 90.0, -45.0, 157.08, 100.0),
                                       row(50.0, 0.0, 0.0, 0.0, 0.0)}, 307.08);
    const auto result = compareYbcToBaseline(sample(), golden);
    EXPECT_TRUE(result.status == YbcComparisonStatus::Mismatch);
    EXPECT_TRUE(result.differences.join(QStringLiteral("\n")).contains(QStringLiteral("row 0 C")));
    return 0;
}

static int testRowCountAndLsumMismatch() {
    const QJsonObject golden = ybcDoc({row(100.0, 90.0, 45.0, 157.08, 100.0)}, 257.08);
    const auto result = compareYbcToBaseline(sample(), golden);
    EXPECT_TRUE(result.status == YbcComparisonStatus::Mismatch);
    const QString all = result.differences.join(QStringLiteral("\n"));
    EXPECT_TRUE(all.contains(QStringLiteral("row count")));
    EXPECT_TRUE(all.contains(QStringLiteral("Lsum")));
    return 0;
}

static int testHashAndPathFieldsAreIgnored() {
    QJsonObject withMeta = sample();
    QJsonObject meta;
    meta.insert(QStringLiteral("sourceFingerprint"), QStringLiteral("abc"));
    withMeta.insert(QStringLiteral("exportMetadata"), meta);
    const auto result = compareYbcToBaseline(withMeta, sample());
    EXPECT_TRUE(result.status == YbcComparisonStatus::Match);
    return 0;
}

// Fixtures without a golden file must report NotComparable, never Match.
static int testManifestFixturesWithoutGoldenAreNotComparable() {
    const QDir root(QStringLiteral(FIXTURE_ROOT));
    QFile manifestFile(root.filePath(QStringLiteral("manifest.json")));
    EXPECT_TRUE(manifestFile.open(QIODevice::ReadOnly));
    const QJsonArray fixtures = QJsonDocument::fromJson(manifestFile.readAll())
        .object().value(QStringLiteral("fixtures")).toArray();
    EXPECT_TRUE(!fixtures.isEmpty());
    for (const QJsonValue& value : fixtures) {
        const QString name = value.toObject().value(QStringLiteral("name")).toString();
        const auto golden = TubeCAD::Tube::loadGoldenYbc(
            root.filePath(QStringLiteral("golden-ybc/%1.json").arg(name)));
        if (!golden) {
            EXPECT_TRUE(compareYbcToBaseline(sample(), golden).status ==
                        YbcComparisonStatus::NotComparable);
        }
    }
    return 0;
}

int main() {
    if (int r = testAbsentGoldenIsNotComparable()) return r;
    if (int r = testIdenticalIsMatch()) return r;
    if (int r = testSignFlipOfCIsMismatchWithFieldDiff()) return r;
    if (int r = testRowCountAndLsumMismatch()) return r;
    if (int r = testHashAndPathFieldsAreIgnored()) return r;
    if (int r = testManifestFixturesWithoutGoldenAreNotComparable()) return r;
    std::cout << "test_ybc_baseline_comparison OK" << std::endl;
    return 0;
}
