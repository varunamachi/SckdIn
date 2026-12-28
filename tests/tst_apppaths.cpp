#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

#include "../src/core/apppaths.h"
#include "../src/core/buildinfo.h"

class TestAppPaths : public QObject {
    Q_OBJECT

private slots:
    void flatpakUsesHomeDotConfigSckdIn() {
        QTemporaryDir fakeHome;
        QVERIFY(fakeHome.isValid());
        const QString expected = QDir(fakeHome.path())
                                     .filePath(QStringLiteral(".config/SckdIn/"
                                                              "device.json"));
        const QString actual = SckdPaths::deviceConfigPath(
            true, fakeHome.path(), false);
        QCOMPARE(actual, expected);
    }

    void nativeUsesStandardGenericConfigLocation() {
        const QString actual = SckdPaths::deviceConfigPath(
            false, QString(), false);
        QVERIFY(actual.endsWith(QStringLiteral("/SckdIn/device.json")));
    }

    void flatpakFontNameIsNotoSans() {
        QCOMPARE(QString::fromLatin1(SckdPaths::kFlatpakSystemFontFamily),
                 QStringLiteral("Noto Sans"));
    }

    void buildInfoReportsDebugOrRelease() {
        QCOMPARE(QString::fromLatin1(SckdBuildInfo::buildTypeName(true)),
                 QStringLiteral("Debug"));
        QCOMPARE(QString::fromLatin1(SckdBuildInfo::buildTypeName(false)),
                 QStringLiteral("Release"));
        QCOMPARE(QString::fromLatin1(SckdBuildInfo::windowTitleSuffix(true)),
                 QStringLiteral(" [DEBUG]"));
        QCOMPARE(QString::fromLatin1(SckdBuildInfo::windowTitleSuffix(false)),
                 QStringLiteral(""));
        // Active compile-time helper must return a valid build type
        const QString activeType = QString::fromLatin1(
            SckdBuildInfo::buildTypeName());
        QVERIFY(activeType == QStringLiteral("Debug")
                || activeType == QStringLiteral("Release"));
    }
};

QTEST_MAIN(TestAppPaths)
#include "tst_apppaths.moc"
