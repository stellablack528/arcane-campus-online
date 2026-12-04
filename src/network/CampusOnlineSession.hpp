#pragma once

#include "network/CampusWireClient.hpp"
#include "network/CampusWireServer.hpp"

namespace arcane::network {

class CampusOnlineSession final : public QObject {
    Q_OBJECT
public:
    explicit CampusOnlineSession(QObject* parent = nullptr);

    void setIdentity(const QString& name);
    void setWorld(const QString& id);
    // An empty scene leaves public presence while the player is in solo content.
    void setPublicScene(const QString& sceneId);
    [[nodiscard]] bool connected() const { return client_.connected(); }
    void say(const QString& text) { client_.say(text); }
    void owl(const QString& target, const QString& text) { client_.owl(target, text); }

signals:
    void messageReceived(const QString& channel, const QString& speaker, const QString& text);

private:
    void ensureLocalHost();

    CampusWireServer server_;
    CampusWireClient client_;
    QString host_;
    quint16 port_;
    QString name_;
};

} // namespace arcane::network
