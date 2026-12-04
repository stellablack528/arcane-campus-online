#include "network/CampusOnlineSession.hpp"

namespace arcane::network {

CampusOnlineSession::CampusOnlineSession(QObject* parent)
    : QObject(parent), host_(qEnvironmentVariable("ARCANE_SERVER_HOST", "127.0.0.1"))
{
    bool validPort = false;
    const auto configuredPort = qEnvironmentVariable("ARCANE_SERVER_PORT", "8888").toUShort(&validPort);
    port_ = validPort && configuredPort != 0 ? configuredPort : quint16{8888};
    client_.setEndpoint(host_, port_);
    connect(&client_, &CampusWireClient::connectionAttempting, this, &CampusOnlineSession::ensureLocalHost);
    connect(&client_, &CampusWireClient::messageReceived, this, &CampusOnlineSession::messageReceived);
}

void CampusOnlineSession::setIdentity(const QString& name)
{
    client_.leave();
    name_ = name;
}

void CampusOnlineSession::setWorld(const QString& id)
{
    client_.setEra(id);
}

void CampusOnlineSession::setPublicScene(const QString& sceneId)
{
    if (sceneId.isEmpty()) {
        client_.leave();
        return;
    }
    if (!name_.isEmpty()) client_.join(name_, sceneId);
}

void CampusOnlineSession::ensureLocalHost()
{
    if (server_.port() != 0) return;
    if (host_ == QLatin1String("::1"))
        (void)server_.listen(QHostAddress::LocalHostIPv6, port_);
    else if (host_ == QLatin1String("127.0.0.1") || host_ == QLatin1String("localhost"))
        (void)server_.listen(QHostAddress::LocalHost, port_);
}

} // namespace arcane::network
