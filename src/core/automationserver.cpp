#include "automationserver.h"
#include "debuglog.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QEventLoop>
#include <QHostAddress>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaMethod>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTcpSocket>
#include <QTimer>
#include <QVariant>

AutomationServer::AutomationServer(QObject* parent)
    : QObject(parent) {
    connect(&m_server,
            &QTcpServer::newConnection,
            this,
            &AutomationServer::onNewConnection);
}

AutomationServer::~AutomationServer() {
    stop();
}

void AutomationServer::setRootObject(QObject* root) {
    m_root = root;
}

bool AutomationServer::start(quint16 port) {
    if (m_server.isListening()) {
        return true;
    }
    if (!m_server.listen(QHostAddress::LocalHost, port)) {
        SCKD_LOG_WARN() << "[Automation] Failed to listen on 127.0.0.1:" << port
                        << ":" << m_server.errorString();
        return false;
    }
    SCKD_LOG_INFO() << "[Automation] Listening on 127.0.0.1:"
                    << m_server.serverPort();
    return true;
}

void AutomationServer::stop() {
    if (m_server.isListening()) {
        SCKD_LOG_INFO() << "[Automation] Stopping server";
        m_server.close();
    }
}

bool AutomationServer::isListening() const {
    return m_server.isListening();
}

quint16 AutomationServer::port() const {
    return m_server.serverPort();
}

void AutomationServer::onNewConnection() {
    QTcpSocket* sock = nullptr;
    while ((sock = m_server.nextPendingConnection()) != nullptr) {
        connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
            while (sock->canReadLine()) {
                const QByteArray line = sock->readLine().trimmed();
                if (line.isEmpty()) {
                    continue;
                }
                QJsonParseError parseErr;
                const QJsonDocument doc = QJsonDocument::fromJson(line,
                                                                  &parseErr);
                QJsonObject resp;
                if (parseErr.error != QJsonParseError::NoError
                    || !doc.isObject()) {
                    resp = errorResponse(QStringLiteral("Invalid JSON: %1")
                                             .arg(parseErr.errorString()));
                } else {
                    resp = handleCommand(doc.object());
                }
                sock->write(QJsonDocument(resp).toJson(QJsonDocument::Compact)
                            + '\n');
                sock->flush();
            }
        });
    }
}

QJsonObject AutomationServer::okResponse(const QJsonObject& result) const {
    return QJsonObject{
        {QStringLiteral("ok"), true},
        {QStringLiteral("result"), result},
    };
}

QJsonObject AutomationServer::errorResponse(const QString& message) const {
    return QJsonObject{
        {QStringLiteral("ok"), false},
        {QStringLiteral("error"), message},
    };
}

void AutomationServer::collectNamedObjects(QObject* node,
                                           const QString& prefix,
                                           bool onlyVisible,
                                           QJsonArray& out) const {
    if (node == nullptr) {
        return;
    }
    const QString name = node->objectName();
    if (!name.isEmpty() && (prefix.isEmpty() || name.startsWith(prefix))) {
        auto* item = qobject_cast<QQuickItem*>(node);
        const bool vis = (item != nullptr) ? item->isVisible() : true;
        if (!onlyVisible || vis) {
            QJsonObject entry{
                {QStringLiteral("objectName"), name},
                {QStringLiteral("className"),
                 QString::fromLatin1(node->metaObject()->className())},
                {QStringLiteral("visible"), vis},
            };
            if (item != nullptr) {
                const QPointF scenePos = item->mapToScene(QPointF(0, 0));
                entry.insert(QStringLiteral("enabled"), item->isEnabled());
                entry.insert(QStringLiteral("x"), scenePos.x());
                entry.insert(QStringLiteral("y"), scenePos.y());
                entry.insert(QStringLiteral("width"), item->width());
                entry.insert(QStringLiteral("height"), item->height());
            }
            out.append(entry);
        }
    }
    for (QObject* child : node->children()) {
        collectNamedObjects(child, prefix, onlyVisible, out);
    }
    if (auto* item = qobject_cast<QQuickItem*>(node); item != nullptr) {
        for (QQuickItem* childItem : item->childItems()) {
            // Avoid double-visiting QObject children that are also childItems.
            if (childItem->parent() != node) {
                collectNamedObjects(childItem, prefix, onlyVisible, out);
            }
        }
    }
}

namespace {
QObject* findNamedRecursive(QObject* node, const QString& objectName) {
    if (node == nullptr) {
        return nullptr;
    }
    if (node->objectName() == objectName) {
        return node;
    }
    for (QObject* child : node->children()) {
        if (QObject* found = findNamedRecursive(child, objectName);
            found != nullptr) {
            return found;
        }
    }
    if (auto* item = qobject_cast<QQuickItem*>(node); item != nullptr) {
        for (QQuickItem* childItem : item->childItems()) {
            if (childItem->parent() != node) {
                if (QObject* found = findNamedRecursive(childItem, objectName);
                    found != nullptr) {
                    return found;
                }
            }
        }
    }
    return nullptr;
}
} // namespace

QObject* AutomationServer::findObjectByName(const QString& objectName) const {
    if (m_root == nullptr || objectName.isEmpty()) {
        return nullptr;
    }
    return findNamedRecursive(m_root.data(), objectName);
}

QQuickWindow* AutomationServer::resolveWindow(QObject* obj) const {
    if (auto* item = qobject_cast<QQuickItem*>(obj); item != nullptr) {
        if (item->window() != nullptr) {
            return item->window();
        }
    }
    if (auto* win = qobject_cast<QQuickWindow*>(obj); win != nullptr) {
        return win;
    }
    return qobject_cast<QQuickWindow*>(m_root.data());
}

QJsonObject AutomationServer::handleCommand(const QJsonObject& request) {
    const QString cmd = request.value(QStringLiteral("cmd")).toString();

    if (cmd == QLatin1String("ping")) {
        QJsonArray objs;
        collectNamedObjects(m_root.data(), QString(), false, objs);
        return okResponse({
            {QStringLiteral("app"), QStringLiteral("SckdIn")},
            {QStringLiteral("objects"), objs.size()},
        });
    }

    if (cmd == QLatin1String("listObjects")) {
        const QString prefix = request.value(QStringLiteral("prefix"))
                                   .toString();
        const bool onlyVisible = request.value(QStringLiteral("onlyVisible"))
                                     .toBool(false);
        QJsonArray objs;
        collectNamedObjects(m_root.data(), prefix, onlyVisible, objs);
        return okResponse({{QStringLiteral("objects"), objs}});
    }

    if (cmd == QLatin1String("exists")) {
        const QString target = request.value(QStringLiteral("target"))
                                   .toString();
        QObject* obj = findObjectByName(target);
        bool visible = false;
        if (auto* item = qobject_cast<QQuickItem*>(obj); item != nullptr) {
            visible = item->isVisible();
        } else if (obj != nullptr) {
            visible = true;
        }
        return okResponse({
            {QStringLiteral("exists"), obj != nullptr},
            {QStringLiteral("visible"), visible},
        });
    }

    if (cmd == QLatin1String("getProperty")) {
        const QString target = request.value(QStringLiteral("target"))
                                   .toString();
        const QString prop = request.value(QStringLiteral("property"))
                                 .toString();
        QObject* obj = findObjectByName(target);
        if (obj == nullptr) {
            return errorResponse(
                QStringLiteral("Object not found: %1").arg(target));
        }
        const QVariant val = obj->property(prop.toUtf8().constData());
        if (!val.isValid()) {
            return errorResponse(QStringLiteral("Property not found or "
                                                "invalid: %1.%2")
                                     .arg(target, prop));
        }
        return okResponse({
            {QStringLiteral("value"), QJsonValue::fromVariant(val)},
        });
    }

    if (cmd == QLatin1String("setProperty")) {
        const QString target = request.value(QStringLiteral("target"))
                                   .toString();
        const QString prop = request.value(QStringLiteral("property"))
                                 .toString();
        QObject* obj = findObjectByName(target);
        if (obj == nullptr) {
            return errorResponse(
                QStringLiteral("Object not found: %1").arg(target));
        }
        const QVariant val = request.value(QStringLiteral("value")).toVariant();
        obj->setProperty(prop.toUtf8().constData(), val);
        return okResponse({{QStringLiteral("updated"), true}});
    }

    if (cmd == QLatin1String("click")) {
        const QString target = request.value(QStringLiteral("target"))
                                   .toString();
        QObject* obj = findObjectByName(target);
        auto* item = qobject_cast<QQuickItem*>(obj);
        if (item == nullptr) {
            return errorResponse(
                QStringLiteral("QQuickItem not found: %1").arg(target));
        }
        QQuickWindow* win = resolveWindow(item);
        if (win == nullptr) {
            return errorResponse(
                QStringLiteral("No QQuickWindow for item: %1").arg(target));
        }
        const QPointF localCenter(item->width() / 2.0, item->height() / 2.0);
        const QPointF scenePos = item->mapToScene(localCenter);
        const QPointF globalPos = win->mapToGlobal(scenePos);
        const QPointingDevice* dev = QPointingDevice::primaryPointingDevice();
        static quint64 s_eventTs = 1000;

        QMouseEvent move(QEvent::MouseMove,
                         scenePos,
                         scenePos,
                         globalPos,
                         Qt::NoButton,
                         Qt::NoButton,
                         Qt::NoModifier,
                         dev);
        move.setTimestamp(s_eventTs++);
        QMouseEvent press(QEvent::MouseButtonPress,
                          scenePos,
                          scenePos,
                          globalPos,
                          Qt::LeftButton,
                          Qt::LeftButton,
                          Qt::NoModifier,
                          dev);
        press.setTimestamp(s_eventTs++);
        QMouseEvent release(QEvent::MouseButtonRelease,
                            scenePos,
                            scenePos,
                            globalPos,
                            Qt::LeftButton,
                            Qt::NoButton,
                            Qt::NoModifier,
                            dev);
        release.setTimestamp(s_eventTs++);
        QCoreApplication::sendEvent(win, &move);
        QCoreApplication::sendEvent(win, &press);
        QCoreApplication::sendEvent(win, &release);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        return okResponse({
            {QStringLiteral("clicked"), target},
            {QStringLiteral("x"), scenePos.x()},
            {QStringLiteral("y"), scenePos.y()},
        });
    }

    if (cmd == QLatin1String("inputText")) {
        const QString target = request.value(QStringLiteral("target"))
                                   .toString();
        const QString text = request.value(QStringLiteral("text")).toString();
        QObject* obj = findObjectByName(target);
        if (obj == nullptr) {
            return errorResponse(
                QStringLiteral("Object not found: %1").arg(target));
        }
        if (auto* item = qobject_cast<QQuickItem*>(obj); item != nullptr) {
            item->forceActiveFocus();
        }
        obj->setProperty("text", text);
        QMetaObject::invokeMethod(obj, "editingFinished");
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        return okResponse({
            {QStringLiteral("target"), target},
            {QStringLiteral("text"), text},
        });
    }

    if (cmd == QLatin1String("invokeMethod")) {
        const QString target = request.value(QStringLiteral("target"))
                                   .toString();
        const QString method = request.value(QStringLiteral("method"))
                                   .toString();
        QObject* obj = findObjectByName(target);
        if (obj == nullptr) {
            return errorResponse(
                QStringLiteral("Object not found: %1").arg(target));
        }
        const bool ok = QMetaObject::invokeMethod(obj,
                                                  method.toUtf8().constData());
        if (!ok) {
            return errorResponse(
                QStringLiteral("Failed to invoke %1.%2").arg(target, method));
        }
        return okResponse({{QStringLiteral("invoked"), method}});
    }

    if (cmd == QLatin1String("screenshot")) {
        QQuickWindow* win = resolveWindow(m_root.data());
        if (win == nullptr) {
            return errorResponse(QStringLiteral("No QQuickWindow available"));
        }
        const QImage img = win->grabWindow();
        if (img.isNull()) {
            return errorResponse(QStringLiteral("grabWindow returned null"));
        }
        const QString path = request.value(QStringLiteral("path")).toString();
        if (!path.isEmpty()) {
            if (!img.save(path, "PNG")) {
                return errorResponse(QStringLiteral("Failed to save screenshot "
                                                    "to %1")
                                         .arg(path));
            }
            return okResponse({
                {QStringLiteral("path"), path},
                {QStringLiteral("width"), img.width()},
                {QStringLiteral("height"), img.height()},
            });
        }
        QByteArray bytes;
        QBuffer buf(&bytes);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
        return okResponse({
            {QStringLiteral("pngBase64"),
             QString::fromLatin1(bytes.toBase64())},
            {QStringLiteral("width"), img.width()},
            {QStringLiteral("height"), img.height()},
        });
    }

    if (cmd == QLatin1String("quit")) {
        QTimer::singleShot(50, qApp, &QCoreApplication::quit);
        return okResponse({{QStringLiteral("quitting"), true}});
    }

    return errorResponse(QStringLiteral("Unknown command: %1").arg(cmd));
}
