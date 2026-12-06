#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_EQ(a, b) \
    if (!((a) == (b))) { std::cerr << "FAIL " << __LINE__ << ": " #a " != " #b << std::endl; return 1; }

static QString fixtureRoot() {
    return QStringLiteral(FIXTURE_ROOT);
}

int main() {
    const QString root = fixtureRoot();
    const QString manifestPath = root + QStringLiteral("/manifest.json");
    QFile manifestFile(manifestPath);
    EXPECT_TRUE(manifestFile.open(QIODevice::ReadOnly));
    const QJsonDocument manifest = QJsonDocument::fromJson(manifestFile.readAll());
    EXPECT_TRUE(manifest.isObject());
    const QJsonArray fixtures = manifest.object().value(QStringLiteral("fixtures")).toArray();
    EXPECT_EQ(fixtures.size(), 5);

    for (const QJsonValue& value : fixtures) {
        const QJsonObject fixture = value.toObject();
        const QString path = root + QLatin1Char('/') + fixture.value(QStringLiteral("file")).toString();
        QFile file(path);
        EXPECT_TRUE(file.open(QIODevice::ReadOnly));
        const QByteArray bytes = file.readAll();
        EXPECT_TRUE(!bytes.isEmpty());
        const QString hash = QString::fromLatin1(
            QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        EXPECT_EQ(hash, fixture.value(QStringLiteral("sha256")).toString());
        EXPECT_EQ(fixture.value(QStringLiteral("expectedStatus")).toString(),
                  QStringLiteral("not-comparable"));
        EXPECT_TRUE(fixture.value(QStringLiteral("sourcePath")).toString().startsWith(
            QStringLiteral("C:/Users/brand/source/repos/readstep/Documentation/")));
    }

    std::cout << "test_fixture_manifest OK" << std::endl;
    return 0;
}
