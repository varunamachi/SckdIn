#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <functional>

class FollowedChannelsDb;

class EqualizerController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(double preampDb READ preampDb WRITE setPreampDb NOTIFY changed)
    Q_PROPERTY(QString preset READ preset NOTIFY changed)
    Q_PROPERTY(QStringList presetNames READ presetNames NOTIFY changed)
    Q_PROPERTY(QVariantList bands READ bands NOTIFY changed)
    Q_PROPERTY(QVariantList gains READ gains NOTIFY changed)
    Q_PROPERTY(
        QString filterString READ filterString NOTIFY filterStringChanged)

public:
    explicit EqualizerController(QObject* parent = nullptr);

    void setDatabase(FollowedChannelsDb* db);
    void setConfigStore(
        std::function<QString(const QString&, const QString&)> getter,
        std::function<void(const QString&, const QString&)> setter);

    bool enabled() const {
        return m_enabled;
    }
    double preampDb() const {
        return m_preampDb;
    }
    QString preset() const {
        return m_preset;
    }
    QStringList presetNames() const;
    QVariantList bands() const;
    QVariantList gains() const;
    QString filterString() const;

    Q_INVOKABLE double gainAt(int index) const;
    Q_INVOKABLE QString bandLabel(int index) const;
    Q_INVOKABLE bool isCustomPreset(const QString& presetName) const;
    Q_INVOKABLE void setEnabled(bool enabled);
    Q_INVOKABLE void setPreampDb(double db);
    Q_INVOKABLE void setBandGain(int index, double gainDb);
    Q_INVOKABLE void applyPreset(const QString& presetName);
    Q_INVOKABLE bool saveCustomPreset(const QString& presetName);
    Q_INVOKABLE bool deleteCustomPreset(const QString& presetName);
    Q_INVOKABLE void reset();

signals:
    void changed();
    void filterStringChanged(const QString& af);

private:
    void loadConfig();
    void saveConfig() const;
    void notifyFilterChanged();

    QVector<double> presetGains(const QString& presetName) const;
    static QStringList builtInPresetNames();

    FollowedChannelsDb* m_db = nullptr;
    std::function<QString(const QString&, const QString&)> m_configGetter;
    std::function<void(const QString&, const QString&)> m_configSetter;
    bool m_enabled = false;
    double m_preampDb = 0.0;
    QString m_preset = QStringLiteral("Flat");
    QVector<double> m_gains;
    QMap<QString, QVector<double>> m_customPresets;
};
