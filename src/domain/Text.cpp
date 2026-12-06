#include "domain/Text.h"

#include <QHash>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace katsodi {

QString searchText(const QString &value)
{
    const QString decomposed = value.normalized(QString::NormalizationForm_KD);
    QString out;
    out.reserve(decomposed.size());
    bool space = false;
    for (const QChar ch : decomposed) {
        const auto category = ch.category();
        if (category == QChar::Mark_NonSpacing || category == QChar::Mark_SpacingCombining
            || category == QChar::Mark_Enclosing)
            continue;
        if (ch.isSpace()) {
            space = !out.isEmpty();
            continue;
        }
        if (space) {
            out.append(u' ');
            space = false;
        }
        QChar lower = ch.toLower();
        if (lower == QChar(0x0451)) // ё
            lower = QChar(0x0435);  // е
        out.append(lower);
    }
    return out;
}

QString soundKey(const QString &value)
{
    // 1. Cyrillic to Latin (ГОСТ-like, as names are usually written).
    static const QHash<QChar, QString> cyrillic{
        {u'а', "a"}, {u'б', "b"}, {u'в', "v"}, {u'г', "g"}, {u'д', "d"}, {u'е', "e"}, {u'ж', "zh"},
        {u'з', "z"}, {u'и', "i"}, {u'й', "i"}, {u'к', "k"}, {u'л', "l"}, {u'м', "m"}, {u'н', "n"},
        {u'о', "o"}, {u'п', "p"}, {u'р', "r"}, {u'с', "s"}, {u'т', "t"}, {u'у', "u"}, {u'ф', "f"},
        {u'х', "h"}, {u'ц', "ts"}, {u'ч', "ch"}, {u'ш', "sh"}, {u'щ', "sch"}, {u'ъ', ""}, {u'ы', "y"},
        {u'ь', ""}, {u'э', "e"}, {u'ю', "yu"}, {u'я', "ya"}, {u'і', "i"}, {u'ї', "i"}, {u'є', "e"}, {u'ґ', "g"}};
    QStringList words;
    for (const QString &word : searchText(value).split(u' ', Qt::SkipEmptyParts)) {
        QString latin;
        for (const QChar ch : word) {
            if (const auto found = cyrillic.constFind(ch); found != cyrillic.constEnd())
                latin += *found;
            else if (ch.isLetterOrNumber())
                latin += ch;
        }
        // 2. Spellings of one sound become one symbol: sh $, ch %, zh &;
        //    c is k (s before e/i), w is v, ph f, j dzh, q k, x ks; h and g
        //    sound alike across the alphabets (Гарри/Harry, Хоббит/Hobbit).
        latin.replace(QStringLiteral("sch"), QStringLiteral("s%"));
        latin.replace(QStringLiteral("tch"), QStringLiteral("%"));
        latin.replace(QStringLiteral("sh"), QStringLiteral("$"));
        latin.replace(QStringLiteral("ch"), QStringLiteral("%"));
        latin.replace(QStringLiteral("zh"), QStringLiteral("&"));
        latin.replace(QStringLiteral("kh"), QStringLiteral("h"));
        latin.replace(QStringLiteral("ph"), QStringLiteral("f"));
        latin.replace(QStringLiteral("th"), QStringLiteral("t"));
        latin.replace(QStringLiteral("ck"), QStringLiteral("k"));
        latin.replace(u'j', QStringLiteral("d&"));
        latin.replace(u'q', u'k');
        latin.replace(u'x', QStringLiteral("ks"));
        latin.replace(u'w', u'v');
        latin.replace(u'h', u'g');
        QString sounded;
        for (int i = 0; i < latin.size(); ++i) {
            const QChar ch = latin.at(i);
            if (ch == u'c') {
                const QChar next = i + 1 < latin.size() ? latin.at(i + 1) : QChar();
                sounded += next == u'e' || next == u'i' ? u's' : u'k';
            } else {
                sounded += ch;
            }
        }
        // 3. The consonant skeleton: vowels go (not a word's first letter),
        //    doubled letters collapse.
        QString key;
        for (int i = 0; i < sounded.size(); ++i) {
            const QChar ch = sounded.at(i);
            if (i > 0 && QStringLiteral("aeiouy").contains(ch))
                continue;
            if (!key.isEmpty() && key.back() == ch)
                continue;
            key += ch;
        }
        if (!key.isEmpty())
            words.append(key);
    }
    return words.join(QString());
}

bool matchesSearch(const QString &query, const QStringList &values)
{
    const QString text = searchText(values.join(u' '));
    const QStringList tokens = searchText(query).split(u' ', Qt::SkipEmptyParts);
    bool written = true;
    for (const QString &token : tokens)
        if (!text.contains(token)) {
            written = false;
            break;
        }
    if (written)
        return true;
    // Spelled in another alphabet or another way ("блич" for "Bleach",
    // "гарри поттер" for "Harry Potter"): the whole query's sound key, from
    // the start of a word of the values on. Short keys would match too much.
    const QString key = soundKey(query);
    if (key.size() < 3)
        return false;
    QString sound;                // the values' words' keys, joined
    QList<qsizetype> wordStarts;  // where each word begins in it
    for (const QString &word : text.split(u' ', Qt::SkipEmptyParts)) {
        wordStarts.append(sound.size());
        sound += soundKey(word);
    }
    for (const qsizetype start : wordStarts)
        if (QStringView(sound).mid(start).startsWith(key))
            return true;
    return false;
}

bool isUuid(const QString &value)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"));
    return pattern.match(value).hasMatch();
}

bool isValidMessage(const QString &text)
{
    const QString trimmed = text.trimmed();
    return !trimmed.isEmpty() && trimmed.size() <= 2000;
}

bool isAcceptableSource(const QString &input)
{
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty() || input.size() > 2048)
        return false;
    for (const QChar ch : trimmed)
        if (ch.unicode() <= 0x20 || ch.unicode() == 0x7f)
            return false;
    const QUrl url(trimmed, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QLatin1StringView("https") || !url.userName().isEmpty()
        || !url.password().isEmpty() || (url.port() != -1 && url.port() != 443))
        return false;
    const QString host = url.host().toLower();
    static const QRegularExpression ipv4(QStringLiteral(R"(^[\d.]+$)"));
    static const QRegularExpression reserved(QStringLiteral(R"(\.(localhost|local|internal|test|invalid|example)$)"));
    return host.contains(u'.') && !ipv4.match(host).hasMatch() && !host.contains(u':') && !host.startsWith(u'[')
           && !reserved.match(host).hasMatch() && !host.endsWith(u'.');
}

QString youtubeVideoId(const QString &input)
{
    if (!isAcceptableSource(input))
        return {};
    const QUrl url(input.trimmed(), QUrl::StrictMode);
    const QString host = url.host().toLower();
    static const QStringList hosts{QStringLiteral("youtube.com"), QStringLiteral("www.youtube.com"),
                                   QStringLiteral("m.youtube.com"), QStringLiteral("youtu.be")};
    if (!hosts.contains(host))
        return {};
    QString id;
    const QString path = url.path();
    if (host == QLatin1StringView("youtu.be")) {
        id = path.mid(1);
    } else if (path == QLatin1StringView("/watch")) {
        id = QUrlQuery(url).queryItemValue(QStringLiteral("v"));
    } else {
        static const QRegularExpression embed(QStringLiteral(R"(^/(?:embed|shorts|live)/([^/]+)$)"));
        const auto match = embed.match(path);
        if (match.hasMatch())
            id = match.captured(1);
    }
    static const QRegularExpression valid(QStringLiteral(R"(^[A-Za-z0-9_-]{11}$)"));
    return valid.match(id).hasMatch() ? id : QString();
}

QString streamingService(const QString &input)
{
    const QUrl url(input.trimmed(), QUrl::StrictMode);
    if (url.scheme() != QLatin1StringView("https") || !url.userInfo().isEmpty())
        return {};
    static const QHash<QString, QString> hosts{
        {QStringLiteral("netflix.com"), QStringLiteral("netflix")}, {QStringLiteral("www.netflix.com"), QStringLiteral("netflix")},
        {QStringLiteral("hbomax.com"), QStringLiteral("hbomax")}, {QStringLiteral("www.hbomax.com"), QStringLiteral("hbomax")},
        {QStringLiteral("play.hbomax.com"), QStringLiteral("hbomax")}, {QStringLiteral("max.com"), QStringLiteral("hbomax")},
        {QStringLiteral("www.max.com"), QStringLiteral("hbomax")}, {QStringLiteral("play.max.com"), QStringLiteral("hbomax")},
        {QStringLiteral("primevideo.com"), QStringLiteral("primevideo")}, {QStringLiteral("www.primevideo.com"), QStringLiteral("primevideo")},
        {QStringLiteral("disneyplus.com"), QStringLiteral("disneyplus")}, {QStringLiteral("www.disneyplus.com"), QStringLiteral("disneyplus")},
        {QStringLiteral("crunchyroll.com"), QStringLiteral("crunchyroll")}, {QStringLiteral("www.crunchyroll.com"), QStringLiteral("crunchyroll")}};
    return hosts.value(url.host().toLower());
}

QString syncSource(const QString &input)
{
    if (!youtubeVideoId(input).isEmpty())
        return QStringLiteral("youtube");
    if (!isAcceptableSource(input))
        return {};
    const QUrl url(input.trimmed(), QUrl::StrictMode);
    const QString host = url.host().toLower();
    // A direct HLS stream: the player page's <video> plays it on the shared
    // timeline once the server has read it as clear (no encryption, no DRM).
    if (url.scheme() == QLatin1StringView("https") && url.path().endsWith(QLatin1StringView(".m3u8"), Qt::CaseInsensitive))
        return QStringLiteral("stream");
    // TikTok: its embed player's postMessage API (a video page, an embed or
    // a short share link, which the server reads to the video).
    static const QRegularExpression tiktokVideo(QStringLiteral(R"(^/(?:@[A-Za-z0-9._]{0,40}/video|embed/v2|embed|player/v1)/\d{15,21}/?$)"));
    static const QRegularExpression tiktokOld(QStringLiteral(R"(^/v/\d{15,21}\.html$)"));
    static const QRegularExpression tiktokShort(QStringLiteral(R"(^/[A-Za-z0-9]{5,20}/?$)"));
    if (((host == QLatin1StringView("tiktok.com") || host == QLatin1StringView("www.tiktok.com") || host == QLatin1StringView("m.tiktok.com"))
         && (tiktokVideo.match(url.path()).hasMatch() || tiktokOld.match(url.path()).hasMatch()))
        || ((host == QLatin1StringView("vm.tiktok.com") || host == QLatin1StringView("vt.tiktok.com")) && tiktokShort.match(url.path()).hasMatch()))
        return QStringLiteral("tiktok");
    if (host == QLatin1StringView("vimeo.com") || host == QLatin1StringView("www.vimeo.com"))
        return QStringLiteral("vimeo");
    // VK Video (its player API; the room plays the embed the server resolves).
    static const QStringList vkHosts{QStringLiteral("vk.com"), QStringLiteral("www.vk.com"), QStringLiteral("m.vk.com"),
                                     QStringLiteral("vk.ru"), QStringLiteral("vkvideo.ru"), QStringLiteral("www.vkvideo.ru"),
                                     QStringLiteral("m.vkvideo.ru")};
    static const QRegularExpression vkVideo(QStringLiteral(R"(^/(?:video|live|clip)-?\d{1,12}_\d{1,12}/?$)"));
    if (vkHosts.contains(host)
        && (vkVideo.match(url.path()).hasMatch()
            || (url.path() == QLatin1StringView("/video_ext.php") && QUrlQuery(url).hasQueryItem(QStringLiteral("oid"))
                && QUrlQuery(url).hasQueryItem(QStringLiteral("id")) && QUrlQuery(url).hasQueryItem(QStringLiteral("hash")))))
        return QStringLiteral("vk");
    // A subscription service: each person plays it signed in to their own account.
    if (!streamingService(input).isEmpty())
        return QStringLiteral("service");
    // A Spotify track: its iFrame API plays, pauses and seeks (the website plays it per person).
    static const QRegularExpression spotifyTrack(QStringLiteral(R"(^(?:/intl-[a-z-]+)?/track/[A-Za-z0-9]{22}/?$)"));
    if (host == QLatin1StringView("open.spotify.com") && spotifyTrack.match(url.path()).hasMatch())
        return QStringLiteral("spotify");
    // A SoundCloud track known by id (from a set read without API keys).
    static const QRegularExpression soundcloudId(QStringLiteral(R"(^/tracks/\d{1,15}$)"));
    if (host == QLatin1StringView("api.soundcloud.com") && soundcloudId.match(url.path()).hasMatch())
        return QStringLiteral("soundcloud");
    static const QRegularExpression track(QStringLiteral(R"(^/[^/]+/[^/]+/?$)"));
    if ((host == QLatin1StringView("soundcloud.com") || host == QLatin1StringView("www.soundcloud.com")
         || host == QLatin1StringView("m.soundcloud.com"))
        && track.match(url.path()).hasMatch())
        return QStringLiteral("soundcloud");
    // Twitch: its Embed API (channels, past broadcasts; clips through their frame).
    const QString path = url.path();
    static const QStringList twitchReserved{
        QStringLiteral("directory"), QStringLiteral("downloads"), QStringLiteral("jobs"), QStringLiteral("p"),
        QStringLiteral("payments"), QStringLiteral("search"), QStringLiteral("settings"), QStringLiteral("subscriptions"),
        QStringLiteral("turbo"), QStringLiteral("videos"), QStringLiteral("wallet"), QStringLiteral("inventory"),
        QStringLiteral("drops")};
    static const QRegularExpression twitchVideo(QStringLiteral(R"(^/videos/\d{1,12}/?$)"));
    static const QRegularExpression twitchClip(QStringLiteral(R"(^/[A-Za-z0-9_]{3,25}/clip/[A-Za-z0-9_-]{4,100}/?$)"));
    static const QRegularExpression twitchChannel(QStringLiteral(R"(^/([A-Za-z0-9_]{3,25})/?$)"));
    static const QRegularExpression clipPage(QStringLiteral(R"(^/[A-Za-z0-9_-]{4,100}/?$)"));
    if (host == QLatin1StringView("twitch.tv") || host == QLatin1StringView("www.twitch.tv") || host == QLatin1StringView("m.twitch.tv")) {
        const auto channel = twitchChannel.match(path);
        if (twitchVideo.match(path).hasMatch() || twitchClip.match(path).hasMatch()
            || (channel.hasMatch() && !twitchReserved.contains(channel.captured(1).toLower())))
            return QStringLiteral("twitch");
    }
    if (host == QLatin1StringView("clips.twitch.tv") && clipPage.match(path).hasMatch())
        return QStringLiteral("twitch");
    // Players without an API, kept in step by the <video> in their frame.
    static const QStringList kickReserved{
        QStringLiteral("browse"), QStringLiteral("categories"), QStringLiteral("category"), QStringLiteral("following"),
        QStringLiteral("search"), QStringLiteral("settings"), QStringLiteral("dashboard"), QStringLiteral("terms-of-service"),
        QStringLiteral("privacy-policy"), QStringLiteral("community-guidelines"), QStringLiteral("video"), QStringLiteral("clips")};
    static const QRegularExpression kickVideo(QStringLiteral(R"(^/[A-Za-z0-9_-]{2,40}/videos/[0-9a-fA-F-]{36}/?$)"));
    static const QRegularExpression kickChannel(QStringLiteral(R"(^/([A-Za-z0-9_-]{2,40})/?$)"));
    if (host == QLatin1StringView("kick.com") || host == QLatin1StringView("www.kick.com")) {
        const auto channel = kickChannel.match(path);
        if (kickVideo.match(path).hasMatch() || (channel.hasMatch() && !kickReserved.contains(channel.captured(1).toLower())))
            return QStringLiteral("frame");
    }
    static const QRegularExpression driveFile(QStringLiteral(R"(^/file/d/[A-Za-z0-9_-]{20,80}(?:/(?:view|preview|edit))?/?$)"));
    if (host == QLatin1StringView("drive.google.com")
        && (driveFile.match(path).hasMatch()
            || ((path == QLatin1StringView("/open") || path == QLatin1StringView("/uc"))
                && QUrlQuery(url).hasQueryItem(QStringLiteral("id")))))
        return QStringLiteral("frame");
    static const QRegularExpression rutube(QStringLiteral(R"(^/(?:video|play/embed)/[0-9a-fA-F]{32}/?$)"));
    if ((host == QLatin1StringView("rutube.ru") || host == QLatin1StringView("www.rutube.ru")) && rutube.match(path).hasMatch())
        return QStringLiteral("frame");
    static const QRegularExpression ok(QStringLiteral(R"(^/(?:video|videoembed|live)/\d{3,20}/?$)"));
    if ((host == QLatin1StringView("ok.ru") || host == QLatin1StringView("www.ok.ru") || host == QLatin1StringView("m.ok.ru"))
        && ok.match(path).hasMatch())
        return QStringLiteral("frame");
    return {};
}

QString initials(const QString &name)
{
    QString out;
    for (const QString &word : name.split(u' ', Qt::SkipEmptyParts)) {
        for (const QChar ch : word)
            if (ch.isLetterOrNumber()) {
                out.append(ch.toUpper());
                break;
            }
        if (out.size() == 2)
            break;
    }
    return out.isEmpty() ? QStringLiteral("K") : out;
}

QString formatText(QString text, const QString &key, const QString &value)
{
    return text.replace(u'{' + key + u'}', value);
}

} // namespace katsodi
