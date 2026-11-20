#include "domain/DeepLink.h"

#include <QRegularExpression>
#include <QUrl>

namespace katsodi {

DeepLink parseDeepLink(const QString &text)
{
    if (text.size() > 300)
        return {};
    const QUrl url(text.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.scheme().toLower() != QLatin1StringView("katsodi") || !url.userInfo().isEmpty()
        || url.hasQuery() || url.hasFragment())
        return {};
    // katsodi://room/<id>: the route is the "host", the id the one path segment.
    const QString route = url.host().toLower();
    QString id = url.path();
    if (id.startsWith(u'/'))
        id.remove(0, 1);
    if (id.endsWith(u'/'))
        id.chop(1);
    static const QRegularExpression uuid(QStringLiteral("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"));
    static const QRegularExpression invite(QStringLiteral("^[A-Za-z0-9_-]{43}$"));
    static const QRegularExpression username(QStringLiteral("^[a-z][a-z0-9_]{2,23}$"));
    static const QRegularExpression fandom(QStringLiteral("^[a-z]+-\\d{1,3}$"));
    if (route == QLatin1StringView("room") && uuid.match(id).hasMatch())
        return {route, id.toLower()};
    if (route == QLatin1StringView("invite") && invite.match(id).hasMatch())
        return {route, id};
    if (route == QLatin1StringView("profile") && username.match(id.toLower()).hasMatch())
        return {route, id.toLower()};
    if (route == QLatin1StringView("fandom") && fandom.match(id).hasMatch())
        return {route, id};
    return {};
}

} // namespace katsodi
