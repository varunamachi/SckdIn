#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

#include "../src/core/apppaths.h"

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
};

QTEST_MAIN(TestAppPaths)
#include "tst_apppaths.moc"
