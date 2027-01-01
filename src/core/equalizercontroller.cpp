#include "equalizercontroller.h"
#include "../services/youtube/followedchannelsdb.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QVariantMap>
#include <QtGlobal>

namespace {
constexpr const char* kEqConfigKey = "audio_equalizer_json";

const QVector<int>
    kBandFrequencies = {31, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};

const QStringList kBandLabels = {QStringLiteral("31"),
                                 QStringLiteral("63"),
                                 QStringLiteral("125"),
                                 QStringLiteral("250"),
                                 QStringLiteral("500"),
                                 QStringLiteral("1k"),
                                 QStringLiteral("2k"),
                                 QStringLiteral("4k"),
                                 QStringLiteral("8k"),
                                 QStringLiteral("16k")};
} // namespace

EqualizerController::EqualizerController(QObject* parent)
    : QObject(parent)
    , m_gains(kBandFrequencies.size(), 0.0) {
}

void EqualizerController::setDatabase(FollowedChannelsDb* db) {
    m_db = db;
    if (m_db == nullptr) {
        return;
    }
    const QVariantList dbPresets = m_db->loadEqPresets();
    if (!dbPresets.isEmpty()) {
        m_customPresets.clear();
        for (const QVariant& v : dbPresets) {
            const QVariantMap pm = v.toMap();
            const QString
                name = pm.value(QStringLiteral("name")).toString().trimmed();
            const QJsonDocument doc = QJsonDocument::fromJson(
                pm.value(QStringLiteral("gainsJson")).toString().toUtf8());
            if (name.isEmpty() || !doc.isArray()) {
                continue;
            }
            const QJsonArray arr = doc.array();
            QVector<double> pGains(kBandFrequencies.size(), 0.0);
            for (int i = 0; i < qMin(arr.size(), pGains.size()); ++i) {
                pGains[i] = qBound(-12.0, arr.at(i).toDouble(0.0), 12.0);
            }
            m_customPresets.insert(name, pGains);
        }
    } else if (!m_customPresets.isEmpty()) {
        // One-time migration from legacy app_config JSON into eq_presets table
        for (auto it = m_customPresets.constBegin();
             it != m_customPresets.constEnd();
             ++it) {
            QJsonArray arr;
            for (double g : it.value()) {
                arr.append(g);
            }
            m_db->upsertEqPreset(it.key(),
                                 QString::fromUtf8(QJsonDocument(arr).toJson(
                                     QJsonDocument::Compact)),
                                 0.0);
        }
    }
    emit changed();
}

void EqualizerController::setConfigStore(
    std::function<QString(const QString&, const QString&)> getter,
    std::function<void(const QString&, const QString&)> setter) {
    m_configGetter = std::move(getter);
    m_configSetter = std::move(setter);
    loadConfig();
    emit changed();
    emit filterStringChanged(filterString());
}

QStringList EqualizerController::builtInPresetNames() {
    return {QStringLiteral("Flat"),
            QStringLiteral("Bass Boost"),
            QStringLiteral("Vocal"),
            QStringLiteral("Electronic"),
            QStringLiteral("Jazz"),
            QStringLiteral("Classical"),
            QStringLiteral("Rock")};
}

QStringList EqualizerController::presetNames() const {
    QStringList names = builtInPresetNames();
    for (auto it = m_customPresets.constBegin();
         it != m_customPresets.constEnd();
         ++it) {
        if (!names.contains(it.key())) {
            names.append(it.key());
        }
    }
    return names;
}

bool EqualizerController::isCustomPreset(const QString& presetName) const {
    return m_customPresets.contains(presetName.trimmed());
}

QVector<double> EqualizerController::presetGains(
    const QString& presetName) const {
    if (m_customPresets.contains(presetName)) {
        return m_customPresets.value(presetName);
    }
    if (presetName == QStringLiteral("Bass Boost")) {
        return {6.0, 5.0, 4.0, 2.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    }
    if (presetName == QStringLiteral("Vocal")) {
        return {-2.0, -1.5, 0.0, 2.0, 4.0, 4.0, 3.0, 1.5, 0.0, -1.0};
    }
    if (presetName == QStringLiteral("Electronic")) {
        return {4.5, 3.5, 1.5, 0.0, -1.5, 1.0, 0.5, 2.0, 3.5, 4.0};
    }
    if (presetName == QStringLiteral("Jazz")) {
        return {3.0, 2.5, 1.0, 2.0, -1.5, -1.5, 0.0, 1.5, 3.0, 3.5};
    }
    if (presetName == QStringLiteral("Classical")) {
        return {3.5, 2.5, 1.5, 0.0, -1.0, -1.0, 0.0, 2.0, 3.0, 3.5};
    }
    if (presetName == QStringLiteral("Rock")) {
        return {4.5, 3.5, 2.0, 0.5, -1.0, -0.5, 1.5, 3.0, 3.5, 4.0};
    }
    return QVector<double>(kBandFrequencies.size(), 0.0);
}

QVariantList EqualizerController::gains() const {
    QVariantList list;
    list.reserve(m_gains.size());
    for (double g : m_gains) {
        list.append(g);
    }
    return list;
}

double EqualizerController::gainAt(int index) const {
    if (index < 0 || index >= m_gains.size()) {
        return 0.0;
    }
    return m_gains.at(index);
}

QString EqualizerController::bandLabel(int index) const {
    if (index < 0 || index >= kBandLabels.size()) {
        return {};
    }
    return kBandLabels.at(index);
}

QVariantList EqualizerController::bands() const {
    QVariantList list;
    list.reserve(kBandFrequencies.size());
    for (int i = 0; i < kBandFrequencies.size(); ++i) {
        QVariantMap bm;
        bm.insert(QStringLiteral("index"), i);
        bm.insert(QStringLiteral("freq"), kBandFrequencies.at(i));
        bm.insert(QStringLiteral("label"), kBandLabels.at(i));
        bm.insert(QStringLiteral("gain"), m_gains.at(i));
        list.append(bm);
    }
    return list;
}

QString EqualizerController::filterString() const {
    if (!m_enabled) {
        return {};
    }
    QStringList filters;
    if (!qFuzzyIsNull(m_preampDb)) {
        filters << QStringLiteral("volume=%1dB")
                       .arg(QString::number(m_preampDb, 'f', 1));
    }
    for (int i = 0; i < kBandFrequencies.size(); ++i) {
        const double g = m_gains.at(i);
        if (qFuzzyIsNull(g)) {
            continue;
        }
        filters << QStringLiteral("equalizer=f=%1:t=o:w=1:g=%2")
                       .arg(kBandFrequencies.at(i))
                       .arg(QString::number(g, 'f', 1));
    }
    if (filters.isEmpty()) {
        return {};
    }
    return QStringLiteral("lavfi=[%1]").arg(filters.join(QLatin1Char(',')));
}

void EqualizerController::setEnabled(bool enabled) {
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    saveConfig();
    notifyFilterChanged();
}

void EqualizerController::setPreampDb(double db) {
    const double clamped = qBound(-12.0, db, 12.0);
    if (qFuzzyCompare(m_preampDb + 100.0, clamped + 100.0)) {
        return;
    }
    m_preampDb = clamped;
    saveConfig();
    notifyFilterChanged();
}

void EqualizerController::setBandGain(int index, double gainDb) {
    if (index < 0 || index >= m_gains.size()) {
        return;
    }
    const double clamped = qBound(-12.0, gainDb, 12.0);
    if (qFuzzyCompare(m_gains.at(index) + 100.0, clamped + 100.0)) {
        return;
    }
    m_gains[index] = clamped;
    m_preset = QStringLiteral("Custom");
    saveConfig();
    notifyFilterChanged();
}

void EqualizerController::applyPreset(const QString& presetName) {
    m_gains = presetGains(presetName);
    m_preset = presetNames().contains(presetName) ? presetName
                                                  : QStringLiteral("Flat");
    if (m_preset != QStringLiteral("Flat") && !m_enabled) {
        m_enabled = true;
    }
    saveConfig();
    notifyFilterChanged();
}

bool EqualizerController::saveCustomPreset(const QString& presetName) {
    const QString name = presetName.trimmed();
    if (name.isEmpty() || builtInPresetNames().contains(name)
        || name == QStringLiteral("Custom")) {
        return false;
    }
    m_customPresets.insert(name, m_gains);
    m_preset = name;
    if (m_db != nullptr) {
        QJsonArray arr;
        for (double g : m_gains) {
            arr.append(g);
        }
        m_db->upsertEqPreset(name,
                             QString::fromUtf8(QJsonDocument(arr).toJson(
                                 QJsonDocument::Compact)),
                             m_preampDb);
    }
    saveConfig();
    notifyFilterChanged();
    return true;
}

bool EqualizerController::deleteCustomPreset(const QString& presetName) {
    const QString name = presetName.trimmed();
    if (!m_customPresets.contains(name)) {
        return false;
    }
    m_customPresets.remove(name);
    if (m_db != nullptr) {
        m_db->deleteEqPreset(name);
    }
    if (m_preset == name) {
        m_preset = QStringLiteral("Custom");
    }
    saveConfig();
    notifyFilterChanged();
    return true;
}

void EqualizerController::reset() {
    m_gains.fill(0.0);
    m_preampDb = 0.0;
    m_preset = QStringLiteral("Flat");
    saveConfig();
    notifyFilterChanged();
}

void EqualizerController::notifyFilterChanged() {
    emit changed();
    emit filterStringChanged(filterString());
}

void EqualizerController::loadConfig() {
    if (!m_configGetter) {
        return;
    }
    const QString raw = m_configGetter(QString::fromLatin1(kEqConfigKey),
                                       QString());
    if (raw.isEmpty()) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8());
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    m_enabled = obj.value(QStringLiteral("enabled")).toBool(false);
    m_preampDb = qBound(
        -12.0, obj.value(QStringLiteral("preampDb")).toDouble(0.0), 12.0);
    const QString p = obj.value(QStringLiteral("preset"))
                          .toString(QStringLiteral("Flat"));
    if (!p.isEmpty()) {
        m_preset = p;
    }
    const QJsonArray arr = obj.value(QStringLiteral("gains")).toArray();
    for (int i = 0; i < qMin(arr.size(), m_gains.size()); ++i) {
        m_gains[i] = qBound(-12.0, arr.at(i).toDouble(0.0), 12.0);
    }
    m_customPresets.clear();
    const QJsonObject customObj = obj.value(QStringLiteral("customPresets"))
                                      .toObject();
    for (auto it = customObj.constBegin(); it != customObj.constEnd(); ++it) {
        const QString name = it.key().trimmed();
        const QJsonArray pArr = it.value().toArray();
        if (name.isEmpty() || pArr.isEmpty()) {
            continue;
        }
        QVector<double> pGains(kBandFrequencies.size(), 0.0);
        for (int i = 0; i < qMin(pArr.size(), pGains.size()); ++i) {
            pGains[i] = qBound(-12.0, pArr.at(i).toDouble(0.0), 12.0);
        }
        m_customPresets.insert(name, pGains);
    }
}

void EqualizerController::saveConfig() const {
    if (!m_configSetter) {
        return;
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("enabled"), m_enabled);
    obj.insert(QStringLiteral("preampDb"), m_preampDb);
    obj.insert(QStringLiteral("preset"), m_preset);
    QJsonArray arr;
    for (double g : m_gains) {
        arr.append(g);
    }
    obj.insert(QStringLiteral("gains"), arr);
    QJsonObject customObj;
    for (auto it = m_customPresets.constBegin();
         it != m_customPresets.constEnd();
         ++it) {
        QJsonArray pArr;
        for (double g : it.value()) {
            pArr.append(g);
        }
        customObj.insert(it.key(), pArr);
    }
    obj.insert(QStringLiteral("customPresets"), customObj);
    m_configSetter(
        QString::fromLatin1(kEqConfigKey),
        QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
}
