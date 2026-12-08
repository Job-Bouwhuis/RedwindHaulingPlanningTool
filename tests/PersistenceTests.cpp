#include "Core/Persistence/FleetProfileStore.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace pyro::core;

class PersistenceTests final : public QObject
{
    Q_OBJECT

private slots:
    void savesAndLoadsVersionedProfilesWithFreeformNames()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        const Fleet expected{
            "fleet-\xCE\xB1", "\xC3\x89quipe / Main Fleet",
            {{"ship-1", "Twin / One", 4}, {"ship-2", "Twin / One", 6}},
        };
        std::string error;
        const FleetProfileStore writer(directory.path());
        QVERIFY2(writer.save(expected, &error), error.c_str());

        const FleetProfileStore reader(directory.path());
        const auto loaded = reader.load(expected.id, &error);
        QVERIFY2(loaded.has_value(), error.c_str());
        QCOMPARE(loaded->id, expected.id);
        QCOMPARE(loaded->name, expected.name);
        QCOMPARE(loaded->ships.size(), std::size_t{2});
        QCOMPARE(loaded->ships[0].name, expected.ships[0].name);
        QCOMPARE(loaded->ships[0].containerCapacity, 4);
        QCOMPARE(loaded->ships[1].containerCapacity, 6);
    }

    void listsAndDeletesProfilesByInternalId()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const FleetProfileStore store(directory.path());
        QVERIFY(store.save(Fleet{"fleet-a", "Same name", {{"ship-a", "Ship", 2}}}));
        QVERIFY(store.save(Fleet{"fleet-b", "Same name", {{"ship-b", "Ship", 3}}}));

        std::vector<std::string> warnings;
        std::string error;
        const auto profiles = store.list(&warnings, &error);
        QVERIFY2(error.empty(), error.c_str());
        QVERIFY(warnings.empty());
        QCOMPARE(profiles.size(), std::size_t{2});
        QCOMPARE(profiles[0].name, std::string{"Same name"});
        QCOMPARE(profiles[1].name, std::string{"Same name"});

        QVERIFY2(store.remove("fleet-a", &error), error.c_str());
        QVERIFY(!store.load("fleet-a").has_value());
        QCOMPARE(store.list().size(), std::size_t{1});
    }

    void rejectsInvalidFleetDataBeforeSaving()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const FleetProfileStore store(directory.path());
        std::string error;

        QVERIFY(!store.save(Fleet{"fleet-invalid", "Fleet", {{"ship", "Invalid", 0}}}, &error));
        QVERIFY(!error.empty());
        QVERIFY(store.list().empty());
    }

    void skipsCorruptAndUnsupportedProfilesWithoutCrashing()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        QFile corrupt(QDir(directory.path()).filePath(QStringLiteral("profile-62726f6b656e.json")));
        QVERIFY(corrupt.open(QIODevice::WriteOnly));
        QCOMPARE(corrupt.write("{broken"), qint64{7});
        corrupt.close();

        const QByteArray unsupportedJson =
            R"({"profileVersion":99,"id":"future","name":"Future","ships":[]})";
        QFile unsupported(QDir(directory.path()).filePath(QStringLiteral("profile-667574757265.json")));
        QVERIFY(unsupported.open(QIODevice::WriteOnly));
        QCOMPARE(unsupported.write(unsupportedJson), static_cast<qint64>(unsupportedJson.size()));
        unsupported.close();

        const FleetProfileStore store(directory.path());
        std::string error;
        QVERIFY(!store.load("broken", &error).has_value());
        QVERIFY(!error.empty());
        QVERIFY(!store.load("future", &error).has_value());
        QVERIFY(error.find("version") != std::string::npos);

        std::vector<std::string> warnings;
        QVERIFY(store.list(&warnings).empty());
        QCOMPARE(warnings.size(), std::size_t{2});
    }
};

QTEST_APPLESS_MAIN(PersistenceTests)
#include "PersistenceTests.moc"
