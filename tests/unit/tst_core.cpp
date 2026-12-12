#include "application/Session.h"
#include "infrastructure/credentials/CredentialStore.h"
#include "domain/Records.h"
#include "domain/Text.h"
#include "presentation/ChatModel.h"
#include "presentation/FandomModel.h"
#include "presentation/Preferences.h"
#include "presentation/RoomListModel.h"
#include "presentation/Strings.h"
#include "presentation/EmojiText.h"
#include "presentation/ThemeController.h"
#include "presentation/VoiceController.h"
#include "presentation/SearchModel.h"
#include "infrastructure/storage/LocalLibrary.h"
#include "app/PosterImageProvider.h"
#include "presentation/RoomController.h"
#include "infrastructure/api/ApiClient.h"
#include "presentation/PlayerController.h"
#include "presentation/ScreenController.h"
#include "presentation/BrowserController.h"
#include "presentation/DiscordPresence.h"
#include "domain/Annotations.h"
#include "domain/DeepLink.h"
#include "presentation/Updater.h"
#include "app/ChatImageProvider.h"
#include "presentation/PeopleController.h"
#include "presentation/MusicController.h"
#include "presentation/MusicPlayerController.h"
#include "platform/DiscordSockets.h"
#include "platform/ShareSources.h"
#include "platform/SystemInfo.h"
#include "provider-helper/HelperPolicy.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QDir>
#include <QTemporaryDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTest>

using namespace katsodi;

namespace {
/** Records what the controller asks of the media engine. */
class FakeVoiceEngine final : public VoiceEngine {
public:
    using VoiceEngine::VoiceEngine;
    bool available() const override { return true; }
    void connectCall(quint64 generation, const QString &, const QString &) override { connects << generation; }
    void setMicrophone(bool on) override { microphone << on; emit microphoneChanged(on); }
    void setDeafened(bool on) override { deafened << on; }
    void disconnectCall() override { ++disconnects; }
    void refreshDevices() override {}
    void setInputDevice(const QString &) override {}
    void setOutputDevice(const QString &) override {}
    QList<quint64> connects;
    QList<bool> microphone, deafened;
    int disconnects = 0;
};

/** Minimal HTTP server: voice tokens, room snapshots and pings. */
class TokenServer : public QObject {
public:
    TokenServer()
    {
        m_server.listen(QHostAddress::LocalHost);
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const QByteArray request = socket->readAll();
                    if (!request.contains("/voice-token")) {
                        respond(socket, 200, request.contains("/occupancy") ? QByteArray("{}") : snapshot);
                        return;
                    }
                    ++requests;
                    respond(socket, status, status == 200
                        ? QByteArray(R"({"url":"wss://test.livekit.cloud","token":"t"})")
                        : QByteArray(R"({"error":{"code":"access_denied","messageKey":"native.errorAccess","retryable":false,"requestId":"x"}})"));
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    static void respond(QTcpSocket *socket, int code, const QByteArray &body)
    {
        socket->write("HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Type: application/json\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    }
    QUrl origin() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort())); }
    int requests = 0;
    int status = 200;
    QByteArray snapshot;

private:
    QTcpServer m_server;
};

const QString room1 = QStringLiteral("20000000-0000-4000-8000-000000000001");
const QString user1 = QStringLiteral("10000000-0000-4000-8000-000000000001");

QJsonObject roomJson()
{
    return QJsonObject{{"id", room1}, {"owner_id", user1}, {"name", "Вечер"}, {"description", ""},
                       {"format", "video"}, {"visibility", "public"}, {"url", "https://youtu.be/x"},
                       {"art", "orbit"}, {"closed_at", QJsonValue::Null}, {"created_at", "2026-11-12T10:00:00.123+00:00"},
                       {"fandom_id", QJsonValue::Null}};
}

MessageRecord message(int n, const QString &sender = user1)
{
    MessageRecord m;
    m.id = QStringLiteral("30000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0'));
    m.senderId = sender;
    m.body = QStringLiteral("m%1").arg(n);
    m.kind = QStringLiteral("text");
    m.createdAt = QDateTime(QDate(2026, 11, 12), QTime(10, n), QTimeZone::UTC);
    return m;
}

/** A snapshot in which the viewer is a joined member. */
QByteArray joinedSnapshot()
{
    return QJsonDocument(QJsonObject{{"room", roomJson()}, {"joined", true},
                                     {"members", QJsonArray{QJsonObject{{"user_id", user1}, {"role", "member"}, {"status", "active"}}}},
                                     {"profiles", QJsonArray{}}, {"messages", QJsonArray{}}})
        .toJson(QJsonDocument::Compact);
}

QStringList ids(const ChatModel &model)
{
    QStringList out;
    for (int i = 0; i < model.rowCount(); ++i)
        out << model.data(model.index(i), ChatModel::BodyRole).toString();
    return out;
}
} // namespace

class CoreTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_settings;
private slots:
    void initTestCase()
    {
        // Preferences of the test go to a temporary INI file, not the registry.
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    }

    void searchMatchesTheWebsite()
    {
        QCOMPARE(searchText(QStringLiteral("  Ёлка   Café ")), QStringLiteral("елка cafe"));
        QVERIFY(matchesSearch(QStringLiteral("ведьмак ЁЖ"), {QStringLiteral("Ведьмак и ёж")}));
        QVERIFY(matchesSearch(QStringLiteral("star wars"), {QStringLiteral("Star"), QStringLiteral("Wars")}));
        QVERIFY(!matchesSearch(QStringLiteral("star trek"), {QStringLiteral("Star Wars")}));
        // Across alphabets and spellings, by sound (no word list).
        QCOMPARE(soundKey(QStringLiteral("блич")), soundKey(QStringLiteral("Bleach")));
        QVERIFY(matchesSearch(QStringLiteral("блич"), {QStringLiteral("Bleach")}));
        QVERIFY(matchesSearch(QStringLiteral("наруто"), {QStringLiteral("Naruto")}));
        QVERIFY(matchesSearch(QStringLiteral("гарри поттер"), {QStringLiteral("Harry Potter")}));
        QVERIFY(matchesSearch(QStringLiteral("майнкрафт"), {QStringLiteral("Minecraft")}));
        QVERIFY(matchesSearch(QStringLiteral("тейлор свифт"), {QStringLiteral("Taylor Swift")}));
        QVERIFY(matchesSearch(QStringLiteral("геншин"), {QStringLiteral("Genshin Impact")}));
        QVERIFY(matchesSearch(QStringLiteral("джуджуцу"), {QStringLiteral("Jujutsu Kaisen")}));
        QVERIFY(matchesSearch(QStringLiteral("покемон"), {QStringLiteral("Pokémon")}));
        QVERIFY(matchesSearch(QStringLiteral("хоббит"), {QStringLiteral("The Hobbit")}));
        QVERIFY(matchesSearch(QStringLiteral("киберпанк"), {QStringLiteral("Cyberpunk 2077")}));
        QVERIFY(matchesSearch(QStringLiteral("блэкпинк"), {QStringLiteral("BLACKPINK")}));
        QVERIFY(matchesSearch(QStringLiteral("фоллаут"), {QStringLiteral("Fallout")}));
        QVERIFY(matchesSearch(QStringLiteral("naruto"), {QStringLiteral("Наруто: Деревня Листа")}));
        QVERIFY(!matchesSearch(QStringLiteral("блюз"), {QStringLiteral("Bleach")}));
        QVERIFY(!matchesSearch(QStringLiteral("дом"), {QStringLiteral("Dome")})); // too short a key
        QVERIFY(!matchesSearch(QStringLiteral("марвел"), {QStringLiteral("Naruto")}));
        QVERIFY(matchesSearch(QString(), {QStringLiteral("anything")}));
    }

    void validatesIdsAndMessages()
    {
        QVERIFY(isUuid(room1));
        QVERIFY(isUuid(room1.toUpper()));
        QVERIFY(!isUuid(QStringLiteral("../admin")));
        QVERIFY(!isUuid(room1 + QStringLiteral("0")));
        QVERIFY(isValidMessage(QStringLiteral(" привет ")));
        QVERIFY(!isValidMessage(QStringLiteral("   ")));
        QVERIFY(isValidMessage(QString(2000, u'a')));
        QVERIFY(!isValidMessage(QString(2001, u'a')));
        QCOMPARE(initials(QStringLiteral("the last of us")), QStringLiteral("TL"));
        QCOMPARE(formatText(QStringLiteral("Hi {name}"), QStringLiteral("name"), QStringLiteral("Ann")),
                 QStringLiteral("Hi Ann"));
    }

    void parsesRoomsStrictly()
    {
        const auto room = parseRoom(roomJson());
        QVERIFY(room.has_value());
        QCOMPARE(room->name, QStringLiteral("Вечер"));
        QVERIFY(room->fandomId.isEmpty()); // optional fandom stays "none"
        QVERIFY(!room->closed);
        for (const auto &[key, value] : std::vector<std::pair<QString, QJsonValue>>{
                 {"format", "podcast"}, {"visibility", "secret"}, {"id", "x"}, {"art", 3},
                 {"created_at", "yesterday"}, {"name", ""}, {"fandom_id", 5}}) {
            QJsonObject bad = roomJson();
            bad.insert(key, value);
            QVERIFY2(!parseRoom(bad).has_value(), qPrintable(key));
        }
        QJsonObject closed = roomJson();
        closed.insert("closed_at", "2026-11-12T11:00:00Z");
        QVERIFY(parseRoom(closed)->closed);
        // PostgreSQL timestamps carry microseconds.
        const auto micro = parseTimestamp(QStringLiteral("2026-11-09T20:47:03.360928+00:00"));
        QVERIFY(micro.has_value());
        QCOMPARE(micro->time().msec(), 360);
        QVERIFY(!parseTimestamp(QStringLiteral("not a date")).has_value());
    }

    void musicRoomsWhereEveryonePlaysTheirOwn()
    {
        // music_mode (migration 3400): absent or unknown means one shared player.
        QJsonObject music = roomJson();
        music.insert("format", "music");
        QCOMPARE(parseRoom(music)->musicMode, QStringLiteral("synced"));
        music.insert("music_mode", "own");
        QCOMPARE(parseRoom(music)->musicMode, QStringLiteral("own"));
        music.insert("music_mode", "party");
        QCOMPARE(parseRoom(music)->musicMode, QStringLiteral("synced"));
        music.insert("music_mode", "own");
        // members_queue (migration 3500): absent or not a flag means members add.
        QVERIFY(parseRoom(music)->membersQueue);
        music.insert("members_queue", false);
        QVERIFY(!parseRoom(music)->membersQueue);
        music.insert("members_queue", "no");
        QVERIFY(parseRoom(music)->membersQueue);
        music.remove("members_queue");

        // The next track: in order, nothing after the last when a track ends, the first again on Next.
        const QString a = QStringLiteral("60000000-0000-4000-8000-000000000001"), b = QStringLiteral("60000000-0000-4000-8000-000000000002");
        const QVariantList queue{QVariantMap{{"id", a}, {"url", "https://soundcloud.com/x/a"}},
                                 QVariantMap{{"id", b}, {"url", "https://soundcloud.com/x/b"}}};
        QCOMPARE(RoomController::nextOwnTrack(queue, QString(), false).value("id").toString(), a);
        QCOMPARE(RoomController::nextOwnTrack(queue, a, false).value("id").toString(), b);
        QVERIFY(RoomController::nextOwnTrack(queue, b, false).isEmpty());
        QCOMPARE(RoomController::nextOwnTrack(queue, b, true).value("url").toString(), QStringLiteral("https://soundcloud.com/x/a"));
        QVERIFY(RoomController::nextOwnTrack({}, a, true).isEmpty());

        // In the room: the shared timeline is not followed, a member drives their own player.
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:9")));
        Preferences preferences(QStringLiteral("Katsodi Test"));
        Session session(&api, CredentialStore(QStringLiteral("Katsodi Test/session")));
        RoomController room(&api, &session, &preferences);
        QJsonObject body = QJsonDocument::fromJson(joinedSnapshot()).object();
        music.insert("url", "https://soundcloud.com/x/shared");
        body.insert("room", music);
        body.insert("queue", QJsonArray{QJsonObject{{"id", a}, {"url", "https://soundcloud.com/x/a"}}});
        body.insert("playback", QJsonObject{{"state", "playing"}, {"position", 12}, {"updated_at", "2026-11-13T12:00:00Z"},
                                            {"source_url", "https://soundcloud.com/x/shared"}});
        room.applySnapshot(body);
        QVERIFY(room.ownMusic());
        QVERIFY(!room.canControl());
        QVERIFY(room.playerControl());
        QVERIFY(room.playback().isEmpty());
        QVERIFY(room.source().isEmpty()); // nothing chosen here yet
        QVERIFY(!room.setPlayback(QStringLiteral("playing"), 1));
        room.playOwn(a);
        QCOMPARE(room.source(), QStringLiteral("https://soundcloud.com/x/a"));
        QCOMPARE(room.ownItem(), a);
        QCOMPARE(room.syncKind(), QStringLiteral("soundcloud"));
        room.ownEnded(); // the last track ended: music stops
        QVERIFY(room.source().isEmpty());

        // Back to one shared player: the room's track and timeline again.
        music.insert("music_mode", "synced");
        body.insert("room", music);
        room.applySnapshot(body);
        QVERIFY(!room.ownMusic());
        QVERIFY(!room.playerControl());
        QCOMPARE(room.source(), QStringLiteral("https://soundcloud.com/x/shared"));
        QCOMPARE(room.playback(), QStringLiteral("playing"));
    }

    void chatAppliesDeltasPrecisely()
    {
        ChatModel model;
        model.replaceAll({message(1), message(2), message(3)});
        QCOMPARE(ids(model), (QStringList{"m1", "m2", "m3"}));

        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        // m2 deleted, m4 new: one removal, one insertion, no reset.
        model.applyDelta({message(1).id, message(3).id, message(4).id}, {message(4)});
        QCOMPARE(ids(model), (QStringList{"m1", "m3", "m4"}));
        QCOMPARE(removed.count(), 1);
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(reset.count(), 0);

        // A full snapshot replaces the window; unknown delta ids are skipped.
        model.applyDelta({message(9).id, message(4).id}, {});
        QCOMPARE(ids(model), (QStringList{"m4"}));
        model.replaceAll({message(5), message(6)});
        QCOMPARE(ids(model), (QStringList{"m5", "m6"}));
    }

    void chatShowsPendingMessagesAtOnce()
    {
        ChatModel model;
        model.setViewer(user1);
        model.replaceAll({message(1)});
        // A message being sent shows at once, as one's own.
        MessageRecord pending = message(2);
        pending.id = QStringLiteral("pending:1");
        model.addPending(pending);
        QCOMPARE(ids(model), (QStringList{"m1", "m2"}));
        QVERIFY(model.data(model.index(1), ChatModel::OwnRole).toBool());
        // The next delta asks after the newest confirmed message: a pending
        // row's local id would be refused by the server (invalid_request).
        QCOMPARE(model.lastId(), message(1).id);
        // A snapshot without it yet keeps it; the server's copy replaces it (no double).
        model.applyDelta({message(1).id}, {});
        QCOMPARE(ids(model), (QStringList{"m1", "m2"}));
        model.applyDelta({message(1).id, message(2).id}, {message(2)});
        QCOMPARE(ids(model), (QStringList{"m1", "m2"}));
        QCOMPARE(model.data(model.index(1), ChatModel::IdRole).toString(), message(2).id);
        QCOMPARE(model.lastId(), message(2).id);
        // Refused by the server: it goes away.
        MessageRecord refused = message(3);
        refused.id = QStringLiteral("pending:2");
        model.addPending(refused);
        model.dropPending(refused.id);
        QCOMPARE(ids(model), (QStringList{"m1", "m2"}));
    }

    void chatGroupsAndNamesAuthors()
    {
        ChatModel model;
        model.setViewer(user1);
        const QString other = QStringLiteral("10000000-0000-4000-8000-000000000002");
        model.replaceAll({message(1), message(2), message(3, other)});
        model.setNames({{user1, QStringLiteral("Аня")}});
        QCOMPARE(model.data(model.index(0), ChatModel::AuthorRole).toString(), QStringLiteral("Аня"));
        QCOMPARE(model.data(model.index(1), ChatModel::GroupedRole).toBool(), true);
        QCOMPARE(model.data(model.index(2), ChatModel::GroupedRole).toBool(), false);
        QCOMPARE(model.data(model.index(0), ChatModel::OwnRole).toBool(), true);
        QCOMPARE(model.data(model.index(2), ChatModel::OwnRole).toBool(), false);
    }

    void roomListKeepsOnlyValidOpenRooms()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:1")));
        RoomListModel model(&api);
        QJsonObject music = roomJson();
        music.insert("id", "20000000-0000-4000-8000-000000000002");
        music.insert("format", "music");
        music.insert("name", "Плейлист вечера");
        QJsonObject closed = roomJson();
        closed.insert("id", "20000000-0000-4000-8000-000000000003");
        closed.insert("closed_at", "2026-11-12T11:00:00Z");
        QJsonObject broken = roomJson();
        broken.insert("format", "podcast");
        model.apply(QJsonObject{{"rooms", QJsonArray{roomJson(), music, closed, broken}}});
        QCOMPARE(model.rowCount(), 2);
        model.setFormat(QStringLiteral("music"));
        QCOMPARE(model.rowCount(), 1);
        model.setFormat(QString());
        model.setQuery(QStringLiteral("плейлист"));
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.data(model.index(0), RoomListModel::NameRole).toString(), QStringLiteral("Плейлист вечера"));
        // Home's shelves read every loaded room, whatever the screen's filter.
        QCOMPARE(model.roomsOfFormat(QStringLiteral("video")).size(), 1);
        QCOMPARE(model.roomsOfFormat(QStringLiteral("music")).size(), 1);
        QCOMPARE(model.roomsOfFormat(QString()).size(), 2);
        QCOMPARE(model.roomsOfFormat(QString(), 1).size(), 1);
        const QVariantList saved = model.roomsOfFormat(QString(), 8, {QStringLiteral("20000000-0000-4000-8000-000000000002"),
                                                                      QStringLiteral("missing")});
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.first().toMap().value("name").toString(), QStringLiteral("Плейлист вечера"));
    }

    void forYouKeepsReasonsAndDropsClosedRooms()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:1")));
        RoomListModel model(&api);
        QJsonObject closed = roomJson();
        closed.insert("closed_at", "2026-11-12T11:00:00Z");
        model.applyForYou(QJsonObject{{"items", QJsonArray{
            QJsonObject{{"room", roomJson()}, {"people", 3},
                        {"reason", QJsonObject{{"key", "recoFandom"}, {"values", QJsonObject{{"fandom", "Naruto"}}}}}},
            QJsonObject{{"room", roomJson()}, {"reason", QJsonObject{{"key", "<script>"}}}},
            QJsonObject{{"room", closed}, {"reason", QJsonObject{{"key", "recoNew"}}}}}}});
        QCOMPARE(model.forYou().size(), 2);
        const QVariantMap first = model.forYou().first().toMap();
        QCOMPARE(first.value("reasonKey").toString(), QStringLiteral("recoFandom"));
        QCOMPARE(first.value("reasonValues").toMap().value("fandom").toString(), QStringLiteral("Naruto"));
        QCOMPARE(first.value("people").toInt(), 3);
        // An unknown reason falls back to a neutral one.
        QCOMPARE(model.forYou().at(1).toMap().value("reasonKey").toString(), QStringLiteral("recoPopular"));
    }

    void bundledResourcesLoad()
    {
        Preferences preferences(QStringLiteral("Katsodi Test"));
        ThemeController theme(&preferences);
        QCOMPARE(theme.palettes().size(), 5);
        for (const QString &name : theme.palettes())
            QVERIFY2(theme.paletteColors(name).value("background").value<QColor>().isValid(), qPrintable(name));
        QVERIFY(theme.paletteColors("paper").value("background") != theme.paletteColors("obsidian").value("background"));
        QVERIFY(!theme.load(R"({"obsidian":{"colors":{}}})")); // incomplete palettes are refused

        Strings strings(&preferences);
        preferences.setLocale(QStringLiteral("ru"));
        QCOMPARE(strings.text(QStringLiteral("navHome")), QStringLiteral("Главная"));
        preferences.setLocale(QStringLiteral("en"));
        QCOMPARE(strings.text(QStringLiteral("navHome")), QStringLiteral("Home"));
        QCOMPARE(strings.format(QStringLiteral("accountSignedIn"), QStringLiteral("name"), QStringLiteral("Ann")),
                 QStringLiteral("Signed in as Ann."));
        QVERIFY(!strings.load(R"({"ru":{"a":"1"},"en":{"b":"2"}})"));
        preferences.setLocale(QStringLiteral("pl"));
        QCOMPARE(preferences.locale(), QStringLiteral("pl"));
        QCOMPARE(strings.text(QStringLiteral("navHome")), QStringLiteral("Start"));
        QCOMPARE(strings.text(QStringLiteral("language")), QStringLiteral("Język interfejsu"));
        preferences.setLocale(QStringLiteral("de")); // not an interface language
        QCOMPARE(preferences.locale(), QStringLiteral("pl"));
        preferences.setLocale(QStringLiteral("en"));

        FandomModel fandoms(QUrl(QStringLiteral("file:///art/")));
        QCOMPARE(fandoms.total(), 150);
        fandoms.setCategory(QStringLiteral("anime"));
        QCOMPARE(fandoms.rowCount(), 25);
        fandoms.setCategory(QString());
        fandoms.setQuery(QStringLiteral("star"));
        QVERIFY(fandoms.rowCount() >= 2);
        QCOMPARE(fandoms.nameOf(QStringLiteral("cinema-0")), QStringLiteral("Star Wars"));
        QCOMPARE(fandoms.artOf(QStringLiteral("cinema-0")), QStringLiteral("fandoms/cinema-0.webp"));
        // Home's category rows ignore the screen's own filter.
        const QVariantList anime = fandoms.ofCategory(QStringLiteral("anime"), 100);
        QCOMPARE(anime.size(), 25);
        QCOMPARE(anime.first().toMap().value("category").toString(), QStringLiteral("anime"));
        QCOMPARE(fandoms.ofCategory(QStringLiteral("anime"), 5).size(), 5);
        const QVariantList only = fandoms.ofCategory(QString(), 8, {QStringLiteral("cinema-0")});
        QCOMPARE(only.size(), 1);
        QCOMPARE(only.first().toMap().value("art").toString(), QStringLiteral("fandoms/cinema-0.webp"));
    }

    void preferencesValidateInput()
    {
        Preferences preferences(QStringLiteral("Katsodi Test"));
        preferences.setTheme(QStringLiteral("ember"));
        QCOMPARE(preferences.theme(), QStringLiteral("ember"));
        preferences.setTheme(QStringLiteral("neon"));
        QCOMPARE(preferences.theme(), QStringLiteral("ember"));
        preferences.setResourceMode(QStringLiteral("low"));
        QVERIFY(preferences.lowResources());
        preferences.setResourceMode(QStringLiteral("turbo"));
        QCOMPARE(preferences.resourceMode(), QStringLiteral("low"));
        preferences.setResourceMode(QStringLiteral("standard"));
        QVERIFY(!preferences.lowResources());
        QVERIFY(Preferences::autoLow(2ull << 30, 8));
        QVERIFY(Preferences::autoLow(16ull << 30, 2));
        QVERIFY(!Preferences::autoLow(16ull << 30, 8));
        QVERIFY(!Preferences::autoLow(0, 0)); // unknown is not "weak"
    }

    void authUrlMustBeSafe()
    {
        QVERIFY(Session::acceptableAuthUrl(QUrl("https://project.supabase.co"), false));
        QVERIFY(!Session::acceptableAuthUrl(QUrl("http://project.supabase.co"), false));
        QVERIFY(!Session::acceptableAuthUrl(QUrl("http://127.0.0.1:54321"), false));
        QVERIFY(Session::acceptableAuthUrl(QUrl("http://127.0.0.1:54321"), true));
        QVERIFY(!Session::acceptableAuthUrl(QUrl("https://user:pw@project.supabase.co"), false));
        QVERIFY(!Session::acceptableAuthUrl(QUrl("https://project.supabase.co/?x=1"), false));
    }

    void voiceFollowsTheWebsiteRules()
    {
        TokenServer server;
        ApiClient api(server.origin());
        Session session(&api, CredentialStore(QStringLiteral("Katsodi Test/session")));
        Preferences preferences(QStringLiteral("Katsodi Test"));
        RoomController room(&api, &session, &preferences);
        FakeVoiceEngine engine;
        VoiceController voice(&api, &room, &engine);

        // Not in the room yet: no token is requested.
        voice.join();
        QCOMPARE(voice.errorKey(), QStringLiteral("voiceJoinRoom"));
        QCOMPARE(server.requests, 0);

        server.snapshot = joinedSnapshot();
        room.open(room1);
        QTRY_VERIFY(room.joined());
        voice.join();
        QCOMPARE(voice.state(), QStringLiteral("joining"));
        QTRY_COMPARE(engine.connects.size(), 1);
        QCOMPARE(server.requests, 1);
        emit engine.connected(engine.connects.last());
        QCOMPARE(voice.state(), QStringLiteral("connected"));
        QVERIFY(!voice.microphone()); // listen first, as on the website

        voice.toggleMicrophone();
        QVERIFY(voice.microphone());
        voice.toggleDeafen(); // deafen also turns the microphone off...
        QVERIFY(voice.deafened());
        QCOMPARE(engine.microphone, (QList<bool>{true, false}));
        QCOMPARE(engine.deafened, (QList<bool>{true}));
        voice.toggleMicrophone(); // ...and it cannot be turned on while deafened
        QCOMPARE(engine.microphone.size(), 2);
        voice.toggleDeafen(); // ...and comes back afterwards
        QCOMPARE(engine.microphone, (QList<bool>{true, false, true}));
        QVERIFY(!voice.deafened());

        // A network drop: retried with a fresh token after 2 s, microphone off.
        emit engine.ended(engine.connects.last(), VoiceEngine::Ended::Network);
        QCOMPARE(voice.state(), QStringLiteral("reconnecting"));
        QVERIFY(!voice.microphone());
        QTRY_COMPARE_WITH_TIMEOUT(engine.connects.size(), 2, 4000);
        QCOMPARE(server.requests, 2);
        emit engine.connected(engine.connects.first()); // stale attempt: ignored
        QCOMPARE(voice.state(), QStringLiteral("reconnecting"));
        emit engine.connected(engine.connects.last());
        QCOMPARE(voice.state(), QStringLiteral("connected"));

        // Removed by the server: no retry.
        emit engine.ended(engine.connects.last(), VoiceEngine::Ended::Removed);
        QCOMPARE(voice.state(), QStringLiteral("idle"));
        QCOMPARE(voice.errorKey(), QStringLiteral("voiceDisconnected"));
        QTest::qWait(2500);
        QCOMPARE(engine.connects.size(), 2);

        // A refused token stops at once and never reaches the engine.
        server.status = 403;
        voice.join();
        QTRY_COMPARE(voice.state(), QStringLiteral("idle"));
        QCOMPARE(voice.errorKey(), QStringLiteral("voiceAccess"));
        QCOMPARE(engine.connects.size(), 2);

        // Leaving the room ends the call.
        server.status = 200;
        voice.join();
        QTRY_COMPARE(engine.connects.size(), 3);
        emit engine.connected(engine.connects.last());
        const int before = engine.disconnects;
        room.close();
        QCOMPARE(voice.state(), QStringLiteral("idle"));
        QVERIFY(engine.disconnects > before);
    }

    void sourceCheckMatchesTheWebsite()
    {
        QVERIFY(isAcceptableSource(QStringLiteral("https://www.youtube.com/watch?v=abc")));
        QVERIFY(isAcceptableSource(QStringLiteral("https://soundcloud.com/a/b:443")));
        for (const char *bad : {"http://youtube.com/watch", "https://user:pw@youtube.com/", "https://127.0.0.1/x",
                                "https://localhost/x", "https://site.local/x", "https://youtube.com:8443/x",
                                "javascript:alert(1)", "https://exa mple.com/", "https://[::1]/", "https://intranet/"})
            QVERIFY2(!isAcceptableSource(QString::fromLatin1(bad)), bad);
    }

    void playerSourcesMatchTheWebsite()
    {
        // youtubeVideoId / syncSource in src/lib/providers.ts and playback.ts.
        const QString id = QStringLiteral("aqz-KE-bpKQ");
        for (const char *link : {"https://www.youtube.com/watch?v=aqz-KE-bpKQ", "https://youtu.be/aqz-KE-bpKQ",
                                 "https://m.youtube.com/shorts/aqz-KE-bpKQ", "https://youtube.com/live/aqz-KE-bpKQ",
                                 "https://www.youtube.com/embed/aqz-KE-bpKQ"})
            QCOMPARE(youtubeVideoId(QString::fromLatin1(link)), id);
        for (const char *bad : {"https://www.youtube.com/watch?v=short", "https://evil.com/watch?v=aqz-KE-bpKQ",
                                "http://youtu.be/aqz-KE-bpKQ", "https://youtu.be/aqz-KE-bpKQ/x",
                                "https://www.youtube.com/playlist?list=aqz-KE-bpKQ"})
            QVERIFY2(youtubeVideoId(QString::fromLatin1(bad)).isEmpty(), bad);
        QCOMPARE(syncSource(QStringLiteral("https://youtu.be/aqz-KE-bpKQ")), QStringLiteral("youtube"));
        QCOMPARE(syncSource(QStringLiteral("https://vimeo.com/22439234")), QStringLiteral("vimeo"));
        // Direct HLS: https only, by the manifest path.
        QCOMPARE(syncSource(QStringLiteral("https://cdn.example.org/v/master.m3u8")), QStringLiteral("stream"));
        QCOMPARE(syncSource(QStringLiteral("https://cdn.example.org/v/master.M3U8?token=a")), QStringLiteral("stream"));
        QCOMPARE(syncSource(QStringLiteral("http:" "//cdn.example.org/v/master.m3u8")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://cdn.example.org/live/manifest.mpd")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://soundcloud.com/forss/flickermood")), QStringLiteral("soundcloud"));
        QCOMPARE(syncSource(QStringLiteral("https:" "//open.spotify.com/track/4HCOHRCSQelz2GPX8iTamO")), QStringLiteral("spotify"));
        QCOMPARE(syncSource(QStringLiteral("https:" "//open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M")), QString());
        QCOMPARE(syncSource(QStringLiteral("https:" "//www.netflix.com/watch/81234567")), QStringLiteral("service"));
        QCOMPARE(streamingService(QStringLiteral("https:" "//play.hbomax.com/video/watch/a/b")), QStringLiteral("hbomax"));
        QCOMPARE(streamingService(QStringLiteral("https:" "//netflix.com.evil.org/watch/1")), QString());
        QCOMPARE(streamingService(QStringLiteral("http:" "//www.netflix.com/browse")), QString());
        // VK Video syncs like the website (its player API).
        QCOMPARE(syncSource(QStringLiteral("https://vkvideo.ru/video-218668913_456242265")), QStringLiteral("vk"));
        QCOMPARE(syncSource(QStringLiteral("https://vk.com/video-1_2")), QStringLiteral("vk"));
        QCOMPARE(syncSource(QStringLiteral("https://vkvideo.ru/video_ext.php?oid=-1&id=2&hash=abcdef12")), QStringLiteral("vk"));
        QCOMPARE(syncSource(QStringLiteral("https://vkvideo.ru/@channel")), QString());
        // A SoundCloud set is a playlist, not one track: not synchronized.
        QCOMPARE(syncSource(QStringLiteral("https://soundcloud.com/soundcloud-scenes/sets/dreams")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://open.spotify.com/track/x")), QString());
        // Twitch (its Embed API) and the players kept in step through their
        // <video> (Kick, Google Drive, Rutube, OK).
        QCOMPARE(syncSource(QStringLiteral("https://www.twitch.tv/SkyWhyWalker")), QStringLiteral("twitch"));
        QCOMPARE(syncSource(QStringLiteral("https://www.twitch.tv/videos/2290112233")), QStringLiteral("twitch"));
        QCOMPARE(syncSource(QStringLiteral("https://clips.twitch.tv/FunnyClipSlug")), QStringLiteral("twitch"));
        QCOMPARE(syncSource(QStringLiteral("https://www.twitch.tv/directory")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://kick.com/xqc")), QStringLiteral("frame"));
        QCOMPARE(syncSource(QStringLiteral("https://kick.com/xqc/videos/0b6f1b1e-2c3d-4e5f-8a9b-0c1d2e3f4a5b")), QStringLiteral("frame"));
        QCOMPARE(syncSource(QStringLiteral("https://kick.com/categories")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://drive.google.com/file/d/1AbCdEfGhIjKlMnOpQrStUvWxYz012345/view")), QStringLiteral("frame"));
        QCOMPARE(syncSource(QStringLiteral("https://drive.google.com/drive/folders/1AbCdEfGhIjKlMnOpQrStUvWxYz012345")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://rutube.ru/video/0123456789abcdef0123456789abcdef/")), QStringLiteral("frame"));
        QCOMPARE(syncSource(QStringLiteral("https://ok.ru/video/8540390816")), QStringLiteral("frame"));
        QCOMPARE(syncSource(QStringLiteral("https://www.dailymotion.com/video/x2kdx9f")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://kick.com.evil.org/xqc")), QString());
        // TikTok: its embed player's postMessage API; a short link plays what
        // the server reads behind its redirect.
        QCOMPARE(syncSource(QStringLiteral("https://www.tiktok.com/@scout2015/video/6718335390845095173")), QStringLiteral("tiktok"));
        QCOMPARE(syncSource(QStringLiteral("https://www.tiktok.com/@scout2015/video/6718335390845095173?is_from_webapp=1")), QStringLiteral("tiktok"));
        QCOMPARE(syncSource(QStringLiteral("https://m.tiktok.com/v/6718335390845095173.html")), QStringLiteral("tiktok"));
        QCOMPARE(syncSource(QStringLiteral("https://www.tiktok.com/embed/v2/6718335390845095173")), QStringLiteral("tiktok"));
        QCOMPARE(syncSource(QStringLiteral("https://vm.tiktok.com/ZMhvqA1bC/")), QStringLiteral("tiktok"));
        QCOMPARE(syncSource(QStringLiteral("https://vt.tiktok.com/ZSabc123/")), QStringLiteral("tiktok"));
        QCOMPARE(syncSource(QStringLiteral("https://www.tiktok.com/@scout2015")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://www.tiktok.com/@scout2015/video/123")), QString());
        QCOMPARE(syncSource(QStringLiteral("https://www.tiktok.com.evil.org/@a/video/6718335390845095173")), QString());
        QCOMPARE(syncSource(QStringLiteral("http://www.tiktok.com/@a/video/6718335390845095173")), QString());

        // The shared timeline advances only while playing.
        QCOMPARE(PlayerController::expectedPosition(QStringLiteral("playing"), 10, 2500), 12.5);
        QCOMPARE(PlayerController::expectedPosition(QStringLiteral("paused"), 10, 2500), 10.0);
        QCOMPARE(PlayerController::expectedPosition(QStringLiteral("playing"), 10, -500), 10.0);
        QCOMPARE(PlayerController::expectedPosition(QStringLiteral("playing"), -1, 100), 0.0);
    }

    void linkCheckReadsTheSharedRegistry()
    {
        // POST /rooms/<id>/resolve → { media } (src/lib/media-support.ts).
        const QJsonObject synced{{"embed", true}, {"playPause", true}, {"seek", true}, {"sync", true}};
        const QJsonObject live{{"embed", true}, {"playPause", true}, {"seek", false}, {"sync", true}};
        const QJsonObject own{{"embed", true}, {"playPause", false}, {"seek", false}, {"sync", false}};
        const QVariantMap twitch = RoomController::linkCheckFrom(QJsonObject{
            {"status", "ready"}, {"providerName", "Twitch"}, {"mediaType", "live"},
            {"url", "https://www.twitch.tv/somechannel"},
            {"support", QJsonObject{{"web", own}, {"desktop", live}, {"android", live}}},
            {"limitations", QJsonArray{"perPersonOnWebsite", "livePauseOnly", "unknownLimit"}},
            {"details", QJsonObject{{"title", "  Stream\n title "}, {"thumbnail", "http://insecure.example/x.jpg"}}}});
        QCOMPARE(twitch.value("state").toString(), QStringLiteral("done"));
        QCOMPARE(twitch.value("statusKey").toString(), QStringLiteral("mediaStatusReady"));
        QCOMPARE(twitch.value("typeKey").toString(), QStringLiteral("mediaTypeLive"));
        QCOMPARE(twitch.value("title").toString(), QStringLiteral("Stream title"));
        QCOMPARE(twitch.value("cover").toString(), QString()); // https only
        QVERIFY(twitch.value("canAdd").toBool());
        QVERIFY(!twitch.value("openSite").toBool());
        const QVariantList clients = twitch.value("clients").toList();
        QCOMPARE(clients.size(), 3);
        QCOMPARE(clients[0].toMap().value("supportKey").toString(), QStringLiteral("mediaSupportOwn"));
        QCOMPARE(clients[1].toMap().value("supportKey").toString(), QStringLiteral("mediaSupportPause"));
        QVERIFY(clients[1].toMap().value("here").toBool());
        QCOMPARE(twitch.value("limits").toStringList(),
                 QStringList({QStringLiteral("mediaLimitWebsite"), QStringLiteral("mediaLimitLive")}));
        const QVariantMap youtube = RoomController::linkCheckFrom(QJsonObject{
            {"status", "ready"}, {"support", QJsonObject{{"web", synced}, {"desktop", synced}, {"android", synced}}}});
        QCOMPARE(youtube.value("clients").toList()[1].toMap().value("supportKey").toString(), QStringLiteral("mediaSupportSync"));
        const QVariantMap blocked = RoomController::linkCheckFrom(QJsonObject{
            {"status", "blocked"}, {"providerName", "Dailymotion"}, {"url", "https://www.dailymotion.com/video/x8abcd"}});
        QVERIFY(!blocked.value("canAdd").toBool());
        QVERIFY(blocked.value("openSite").toBool());
        QCOMPARE(blocked.value("clients").toList()[2].toMap().value("supportKey").toString(), QStringLiteral("mediaSupportNone"));
        const QVariantMap companion = RoomController::linkCheckFrom(QJsonObject{
            {"status", "companion"},
            {"support", QJsonObject{{"desktop", QJsonObject{{"companion", true}, {"sync", true}}}}}});
        QCOMPARE(companion.value("clients").toList()[1].toMap().value("supportKey").toString(), QStringLiteral("mediaSupportCompanion"));
        QVERIFY(RoomController::linkCheckFrom(QJsonObject{{"status", "invalid"}}).value("clients").toList().isEmpty());
        QVERIFY(!RoomController::linkCheckFrom(QJsonObject{{"status", "invalid"}}).value("canAdd").toBool());
        // Anything unexpected reads as a failed check, never as a player.
        QCOMPARE(RoomController::linkCheckFrom(QJsonObject{{"status", "iframe"}}).value("state").toString(), QStringLiteral("network"));
        const QVariantMap unsafe = RoomController::linkCheckFrom(QJsonObject{{"status", "unavailable"}, {"url", "javascript:alert(1)"}});
        QCOMPARE(unsafe.value("url").toString(), QString());
        QVERIFY(!unsafe.value("openSite").toBool());
        // Scans: a stream is described, not queued; a found player is never "official".
        const QVariantMap stream = RoomController::linkCheckFrom(QJsonObject{
            {"status", "protected"}, {"providerName", "cdn.example.org"}, {"mediaType", "video"},
            {"limitations", QJsonArray{"encrypted"}},
            {"scan", QJsonObject{{"source", "stream"},
                                 {"stream", QJsonObject{{"format", "hls"}, {"timing", "vod"}, {"protection", "sample-aes"},
                                                        {"renditions", 3}, {"maxHeight", 720}, {"durationSeconds", 634},
                                                        {"features", QJsonArray{"subtitles"}}}}}}});
        QCOMPARE(stream.value("statusKey").toString(), QStringLiteral("mediaStatusProtected"));
        QVERIFY(!stream.value("canAdd").toBool());
        QVERIFY(!stream.value("openSite").toBool());
        QCOMPARE(stream.value("limits").toStringList(), QStringList({QStringLiteral("mediaLimitEncrypted")}));
        QCOMPARE(stream.value("factsKey").toString(), QStringLiteral("mediaScanStream"));
        QStringList facts;
        for (const QVariant &fact : stream.value("facts").toList())
            facts.append(fact.toMap().value("key").toString() + fact.toMap().value("text").toString());
        QCOMPARE(facts, QStringList({"HLS", "mediaScanVod", "10:34", "mediaScanRenditions", "720p", "mediaScanCaptions", "SAMPLE-AES"}));
        const QVariantMap found = RoomController::linkCheckFrom(QJsonObject{
            {"status", "ready"}, {"providerName", "players.brightcove.net"},
            {"limitations", QJsonArray{"discoveredPlayer"}},
            {"scan", QJsonObject{{"source", "page"}, {"players", QJsonArray{"Brightcove"}}, {"video", 1},
                                 {"embeds", QJsonArray{"players.brightcove.net"}}}}});
        QCOMPARE(found.value("statusKey").toString(), QStringLiteral("mediaStatusDiscovered"));
        QVERIFY(found.value("canAdd").toBool());
        QCOMPARE(found.value("facts").toList().size(), 3);
        QCOMPARE(found.value("facts").toList()[2].toMap().value("value").toString(), QStringLiteral("players.brightcove.net"));
        QCOMPARE(found.value("limits").toStringList(), QStringList({QStringLiteral("mediaLimitDiscovered")}));
        // A clear HLS stream plays everywhere on the shared timeline: it may be queued.
        const QVariantMap clear = RoomController::linkCheckFrom(QJsonObject{
            {"status", "stream"}, {"providerName", "cdn.example.org"}, {"mediaType", "video"},
            {"limitations", QJsonArray{"livePauseOnly"}},
            {"support", QJsonObject{{"web", QJsonObject{}}, {"desktop", QJsonObject{{"embed", true}, {"playPause", true}, {"seek", true}, {"sync", true}}},
                                    {"android", QJsonObject{{"embed", true}, {"playPause", true}, {"seek", true}, {"sync", true}}}}}});
        QCOMPARE(clear.value("statusKey").toString(), QStringLiteral("mediaStatusStream"));
        QVERIFY(clear.value("canAdd").toBool());
        QCOMPARE(clear.value("limits").toStringList(), QStringList({QStringLiteral("mediaLimitLive")}));
    }

    void demoFollowsTheWebsitesTimeRules()
    {
        // demoCurrent in src/lib/demo.ts: a request waits 10 minutes; a running
        // demo lasts while its presenter confirmed it within a minute.
        const QDateTime now = QDateTime::fromString(QStringLiteral("2026-11-13T12:00:00.000Z"), Qt::ISODateWithMs);
        const QString user = QStringLiteral("30000000-0000-4000-8000-000000000003");
        auto demo = [&](const char *status, const char *requested, const char *seen) {
            return QJsonObject{{"user_id", user}, {"status", status}, {"requested_at", requested}, {"seen_at", seen},
                               {"url", "https://example.org/"}};
        };
        QCOMPARE(RoomController::currentDemoStatus(demo("pending", "2026-11-13T11:51:00Z", "2026-11-13T11:51:00Z"), now),
                 QStringLiteral("pending"));
        QCOMPARE(RoomController::currentDemoStatus(demo("pending", "2026-11-13T11:49:00Z", "2026-11-13T11:59:59Z"), now),
                 QString());
        QCOMPARE(RoomController::currentDemoStatus(demo("live", "2026-11-13T10:00:00Z", "2026-11-13T11:59:10Z"), now),
                 QStringLiteral("live"));
        QCOMPARE(RoomController::currentDemoStatus(demo("paused", "2026-11-13T10:00:00Z", "2026-11-13T11:59:10Z"), now),
                 QStringLiteral("paused"));
        QCOMPARE(RoomController::currentDemoStatus(demo("live", "2026-11-13T10:00:00Z", "2026-11-13T11:58:59Z"), now),
                 QString());
        QCOMPARE(RoomController::currentDemoStatus(demo("ended", "2026-11-13T11:59:00Z", "2026-11-13T11:59:00Z"), now),
                 QString());
        QJsonObject noUser = demo("live", "2026-11-13T11:59:00Z", "2026-11-13T11:59:30Z");
        noUser.insert("user_id", "someone");
        QCOMPARE(RoomController::currentDemoStatus(noUser, now), QString());
        QCOMPARE(RoomController::currentDemoStatus({}, now), QString());
        // Published screen sizes stay inside the box and aligned to 4.
        QCOMPARE(ScreenController::publishedSize({3840, 2160}, 1080), QSize(1920, 1080));
        QCOMPARE(ScreenController::publishedSize({1444, 822}, 720), QSize(1264, 720));
        QCOMPARE(ScreenController::publishedSize({}, 1080), QSize());
        QCOMPARE(ScreenController::publishedSize({1680, 720}, 720), QSize(1680, 720));
        // The shared browser takes the stage's shape: 5:4 to 21:9, at most 1920 wide.
        QCOMPARE(BrowserController::viewportFor(1600, 900, 720), QSize(1280, 720));
        QCOMPARE(BrowserController::viewportFor(2100, 900, 720), QSize(1680, 720));
        QCOMPARE(BrowserController::viewportFor(4000, 900, 720), QSize(1680, 720));
        QCOMPARE(BrowserController::viewportFor(800, 900, 720), QSize(900, 720));
        QCOMPARE(BrowserController::viewportFor(2100, 900, 1080), QSize(1920, 822));
        QCOMPARE(ScreenController::bitrateFor(720, 15), 2'000'000);
        QCOMPARE(ScreenController::bitrateFor(1080, 30), 5'000'000);
        // The shared browser's address field: Google when empty, a search
        // for words, the address otherwise.
        QCOMPARE(BrowserController::resolve(QStringLiteral("  ")), QStringLiteral("https://www.google.com/"));
        QCOMPARE(BrowserController::resolve(QStringLiteral("kinogo")),
                 QStringLiteral("https://www.google.com/search?q=kinogo"));
        QCOMPARE(BrowserController::resolve(QStringLiteral("dune 2 online")),
                 QStringLiteral("https://www.google.com/search?q=dune%202%20online"));
        QCOMPARE(BrowserController::resolve(QStringLiteral(" example.com/a ")), QStringLiteral("example.com/a"));
        QCOMPARE(BrowserController::resolve(QStringLiteral("https://intranet")), QStringLiteral("https://intranet"));
    }

    void chatImages()
    {
        // A large photo: at most 2560 px and 2 MiB, as JPEG.
        QImage photo(4000, 3000, QImage::Format_RGB32);
        for (int y = 0; y < photo.height(); y += 3)
            for (int x = 0; x < photo.width(); x += 3)
                photo.setPixel(x, y, qRgb((x * 7) % 256, (y * 13) % 256, (x ^ y) % 256)); // noisy: compresses badly
        QByteArray type;
        QByteArray data = RoomController::chatImageBytes(photo, &type);
        QCOMPARE(type, QByteArray("image/jpeg"));
        QVERIFY(!data.isEmpty() && data.size() <= 2 * 1024 * 1024);
        const QImage back = QImage::fromData(data);
        QCOMPARE(std::max(back.width(), back.height()), 2560);
        // Transparency survives as PNG.
        QImage clear(300, 200, QImage::Format_ARGB32);
        clear.fill(Qt::transparent);
        data = RoomController::chatImageBytes(clear, &type);
        QCOMPARE(type, QByteArray("image/png"));
        QVERIFY(QImage::fromData(data).hasAlphaChannel());
        QVERIFY(RoomController::chatImageBytes(QImage(), &type).isEmpty());
        // Only message ids reach the image server.
        QVERIFY(ChatImageProvider::validId("3fd4e42d-46f8-4697-9908-b5bca40764ba"));
        QVERIFY(!ChatImageProvider::validId("../me"));
        using K = ChatImageProvider::Kind;
        QCOMPARE(ChatImageProvider::pathFor(K::Profile, "3fd4e42d-46f8-4697-9908-b5bca40764ba/avatar?v=2026"),
                 QStringLiteral("/api/native/v1/profile-media/3fd4e42d-46f8-4697-9908-b5bca40764ba/avatar"));
        QVERIFY(ChatImageProvider::pathFor(K::Profile, "3fd4e42d-46f8-4697-9908-b5bca40764ba/secret").isEmpty());
        QVERIFY(ChatImageProvider::pathFor(K::Profile, "3fd4e42d-46f8-4697-9908-b5bca40764ba/avatar/x").isEmpty());
        QVERIFY(ChatImageProvider::pathFor(K::Chat, "3fd4e42d-46f8-4697-9908-b5bca40764ba/avatar").isEmpty());
        // Avatars come out round: transparent corners, the picture inside.
        QImage square(40, 30, QImage::Format_RGB32);
        square.fill(Qt::red);
        const QImage round = ChatImageProvider::round(square);
        QCOMPARE(round.size(), QSize(30, 30));
        QCOMPARE(qAlpha(round.pixel(0, 0)), 0);
        QCOMPARE(round.pixelColor(15, 15).red(), 255);
        // The middle crop the website's cropper would send: 1:1 and 3:1.
        QCOMPARE(PeopleController::centredCrop({400, 200}, 1.0), QRectF(0.25, 0, 0.5, 1));
        QCOMPARE(PeopleController::centredCrop({300, 300}, 3.0), QRectF(0, 1.0 / 3, 1, 1.0 / 3));
    }

    void updates()
    {
        QVERIFY(Updater::newer("0.2.0", "0.1.0"));
        QVERIFY(Updater::newer("0.10.0", "0.9.9"));
        QVERIFY(Updater::newer("1.0.0", "0.99.99"));
        QVERIFY(!Updater::newer("0.1.0", "0.1.0"));
        QVERIFY(!Updater::newer("0.0.9", "0.1.0"));
        QVERIFY(!Updater::newer("latest", "0.1.0"));
        QVERIFY(!Updater::newer("0.2", "0.1.0"));
        // Installers come only from Katsodi's places (and GitHub's file hosts).
        QVERIFY(Updater::allowedSource(QUrl("https://github.com/katsodi-app/katsodi-desktop/releases/download/v0.2.0/Katsodi-Setup-0.2.0.exe")));
        QVERIFY(Updater::allowedSource(QUrl("https://objects.githubusercontent.com/github-production-release-asset/1/2")));
        QVERIFY(Updater::allowedSource(QUrl("https://katsodi.watch/download/Katsodi-Setup-0.2.0.exe")));
        QVERIFY(!Updater::allowedSource(QUrl("http://katsodi.watch/x.exe")));
        QVERIFY(!Updater::allowedSource(QUrl("https://github.com/someone/else/releases/download/x.exe")));
        QVERIFY(!Updater::allowedSource(QUrl("https://katsodi.watch.evil.example/x.exe")));
        QVERIFY(!Updater::allowedSource(QUrl("https://user@katsodi.watch/x.exe")));
    }

    void deepLinks()
    {
        const auto link = [](const char *text) { const DeepLink d = parseDeepLink(text); return d.route + "|" + d.id; };
        QCOMPARE(link("katsodi://room/3FD4E42D-46F8-4697-9908-B5BCA40764BA"), QStringLiteral("room|3fd4e42d-46f8-4697-9908-b5bca40764ba"));
        QCOMPARE(link("katsodi://room/3fd4e42d-46f8-4697-9908-b5bca40764ba/"), QStringLiteral("room|3fd4e42d-46f8-4697-9908-b5bca40764ba"));
        QCOMPARE(link("katsodi://invite/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQ"),
                 QStringLiteral("invite|abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQ"));
        QCOMPARE(link("katsodi://profile/Veracept"), QStringLiteral("profile|veracept"));
        QCOMPARE(link("katsodi://fandom/anime-2"), QStringLiteral("fandom|anime-2"));
        // Anything else does nothing.
        for (const char *bad : {"https://katsodi.watch/room/3fd4e42d-46f8-4697-9908-b5bca40764ba", "katsodi://room/../settings",
                                "katsodi://room/x", "katsodi://settings/", "katsodi://profile/a", "katsodi://room/3fd4e42d-46f8-4697-9908-b5bca40764ba?x=1",
                                "katsodi://user@room/3fd4e42d-46f8-4697-9908-b5bca40764ba", "--flag"})
            QVERIFY2(parseDeepLink(bad).route.isEmpty(), bad);
    }

    void embedPlayers()
    {
        // Only Spotify and VK embeds become the app's embed-only player.
        const auto iframe = [](const char *src) { return QJsonObject{{"kind", "iframe"}, {"src", src}}; };
        QString provider;
        QCOMPARE(RoomController::allowedEmbed(iframe("https://open.spotify.com/embed/track/0VjIjW4GlUZAMYd2vXMi3b?utm_source=x"), &provider),
                 QStringLiteral("https://open.spotify.com/embed/track/0VjIjW4GlUZAMYd2vXMi3b?utm_source=x"));
        QCOMPARE(provider, QStringLiteral("Spotify"));
        QVERIFY(!RoomController::allowedEmbed(iframe("https://vk.com/video_ext.php?oid=-1&id=2&hash=abc"), &provider).isEmpty());
        QCOMPARE(provider, QStringLiteral("VK"));
        QVERIFY(RoomController::allowedEmbed(iframe("https://evil.example/video_ext.php"), &provider).isEmpty());
        QVERIFY(RoomController::allowedEmbed(iframe("http://open.spotify.com/embed/track/0VjIjW4GlUZAMYd2vXMi3b"), &provider).isEmpty());
        QVERIFY(RoomController::allowedEmbed(iframe("https://open.spotify.com/track/0VjIjW4GlUZAMYd2vXMi3b"), &provider).isEmpty());
        QVERIFY(RoomController::allowedEmbed(QJsonObject{{"kind", "external"}}, &provider).isEmpty());
        // Playlists: SoundCloud sets and YouTube playlists play in their own widget.
        QVERIFY(!RoomController::allowedEmbed(iframe("https://w.soundcloud.com/player/?visual=true&url=https%3A%2F%2Fapi.soundcloud.com%2Fplaylists%2F1"), &provider).isEmpty());
        QCOMPARE(provider, QStringLiteral("SoundCloud"));
        QVERIFY(!RoomController::allowedEmbed(iframe("https://www.youtube.com/embed/videoseries?list=PLFgquLnL59alCl_2TQvOiD5Vgm1hCaGSU"), &provider).isEmpty());
        QCOMPARE(provider, QStringLiteral("YouTube"));
        QVERIFY(RoomController::allowedEmbed(iframe("https://www.youtube.com/embed/aqz-KE-bpKQ"), &provider).isEmpty());
        // OK.ru's embed (its id is digits).
        QVERIFY(!RoomController::allowedEmbed(iframe("https://ok.ru/videoembed/1234567890"), &provider).isEmpty());
        QCOMPARE(provider, QStringLiteral("OK"));
        QVERIFY(RoomController::allowedEmbed(iframe("https://ok.ru/videoembed/abc"), &provider).isEmpty());
        // TikTok's embed player, exactly its host and path.
        QCOMPARE(RoomController::allowedEmbed(iframe("https://www.tiktok.com/player/v1/6718335390845095173?rel=0"), &provider),
                 QStringLiteral("https://www.tiktok.com/player/v1/6718335390845095173?rel=0"));
        QCOMPARE(provider, QStringLiteral("TikTok"));
        QVERIFY(RoomController::allowedEmbed(iframe("https://tiktok.com/player/v1/6718335390845095173"), &provider).isEmpty());
        QVERIFY(RoomController::allowedEmbed(iframe("https://www.tiktok.com/@a/video/6718335390845095173"), &provider).isEmpty());
        QVERIFY(RoomController::allowedEmbed(iframe("https://www.tiktok.com/player/v1/abc"), &provider).isEmpty());
        // A player the server found on a public page: a sandboxed "page", named by its host,
        // only where the caller asks for one (a source with no synchronized player).
        QJsonObject found = iframe("https://players.brightcove.net/42/p1_default/index.html?videoId=7");
        found.insert("presentation", "discovered");
        found.insert("provider", "Official Brightcove");
        QString kind;
        QCOMPARE(RoomController::allowedEmbed(found, &provider, &kind),
                 QStringLiteral("https://players.brightcove.net/42/p1_default/index.html?videoId=7"));
        QCOMPARE(kind, QStringLiteral("page"));
        QCOMPARE(provider, QStringLiteral("players.brightcove.net"));
        QVERIFY(RoomController::allowedEmbed(found, &provider).isEmpty());
        found.insert("presentation", "source-page");
        found.insert("src", "https://news.example.org/clip");
        QCOMPARE(RoomController::allowedEmbed(found, &provider, &kind), QStringLiteral("https://news.example.org/clip"));
        found.insert("src", "http:" "//news.example.org/clip");
        QVERIFY(RoomController::allowedEmbed(found, &provider, &kind).isEmpty());
        found.insert("src", "https://user:pw@news.example.org/clip");
        QVERIFY(RoomController::allowedEmbed(found, &provider, &kind).isEmpty());
        QVERIFY(!RoomController::allowedEmbed(iframe("https://vk.com/video_ext.php?oid=-1&id=2&hash=abc"), &provider, &kind).isEmpty());
        QCOMPARE(kind, QStringLiteral("embed"));
        // A stream: only the room's own clear HLS link, as the server read it.
        const QString room = QStringLiteral("https://cdn.example.org/v/master.m3u8");
        const auto stream = [](const QString &src, const char *format) { return QJsonObject{{"src", src}, {"format", format}, {"live", false}}; };
        QCOMPARE(RoomController::allowedStream(stream(room, "hls"), room), room);
        QVERIFY(RoomController::allowedStream(stream(room, "dash"), room).isEmpty());
        QVERIFY(RoomController::allowedStream(stream(QStringLiteral("https://other.example.org/x.m3u8"), "hls"), room).isEmpty());
        QVERIFY(RoomController::allowedStream(QJsonObject{}, room).isEmpty());
        const QString plain = QStringLiteral("http:" "//cdn.example.org/v/master.m3u8");
        QVERIFY(RoomController::allowedStream(stream(plain, "hls"), plain).isEmpty());
        // Now-playing details: an https cover only.
        QVariantMap media = RoomController::mediaFrom(QJsonObject{{"title", "Track"}, {"author", "Artist"},
                                                                  {"thumbnail", "http:" "//x.example/a.jpg"}, {"provider", "SoundCloud"}});
        QCOMPARE(media.value("title").toString(), QStringLiteral("Track"));
        QVERIFY(media.value("cover").toString().isEmpty());
        QVERIFY(RoomController::mediaFrom(QJsonObject{{"title", "  "}}).isEmpty());
    }

    void drawingRules()
    {
        namespace a = annotations;
        const auto json = [](const char *text) { return QJsonDocument::fromJson(text).object(); };
        // Broken messages are refused.
        QVERIFY(a::validSignal(json(R"({"t":"stroke","id":"s1","tool":"laser","points":[[0.1,0.1]]})")).isEmpty());
        QVERIFY(a::validSignal(json(R"({"t":"hint","id":"h1","x":1.5,"y":0.2})")).isEmpty());
        QVERIFY(a::validSignal(json(R"({"t":"text","id":"t1","text":"   ","x":0.1,"y":0.2})")).isEmpty());
        QVERIFY(a::validSignal(json(R"({"t":"clear","scope":"everything"})")).isEmpty());
        // A stroke arrives repeatedly; the newest copy replaces it.
        QJsonArray marks;
        marks = a::apply(marks, a::validSignal(json(R"({"t":"stroke","id":"s1","tool":"pen","points":[[0.1,0.1]]})")), "ann", false);
        marks = a::apply(marks, a::validSignal(json(R"({"t":"stroke","id":"s1","tool":"pen","points":[[0.1,0.1],[0.2,0.2]]})")), "ann", false);
        QCOMPARE(marks.size(), 1);
        QCOMPARE(marks.at(0).toObject().value("points").toArray().size(), 2);
        QCOMPARE(marks.at(0).toObject().value("author").toString(), QStringLiteral("ann"));
        // Nobody changes someone else's stroke, erases it or clears it as "mine".
        marks = a::apply(marks, a::validSignal(json(R"({"t":"stroke","id":"s1","tool":"pen","points":[[0.9,0.9]]})")), "bob", false);
        QCOMPARE(marks.at(0).toObject().value("author").toString(), QStringLiteral("ann"));
        marks = a::apply(marks, a::validSignal(json(R"({"t":"erase","ids":["s1"]})")), "bob", false);
        QCOMPARE(marks.size(), 1);
        marks = a::apply(marks, a::validSignal(json(R"({"t":"hint","id":"h1","x":0.5,"y":0.5})")), "bob", false);
        marks = a::apply(marks, a::validSignal(json(R"({"t":"clear","scope":"mine"})")), "bob", false);
        QCOMPARE(marks.size(), 1);
        // "Clear all" and snapshots only from hosts or the presenter.
        QCOMPARE(a::apply(marks, a::validSignal(json(R"({"t":"clear","scope":"all"})")), "bob", false).size(), 1);
        QCOMPARE(a::apply(marks, a::validSignal(json(R"({"t":"clear","scope":"all"})")), "host", true).size(), 0);
        const QJsonObject snapshot = a::validSignal(
            json(R"({"t":"snapshot","marks":[{"kind":"stamp","id":"m1","author":"x","stamp":"star","x":0.3,"y":0.3}]})"));
        QVERIFY(!snapshot.isEmpty());
        QCOMPARE(a::apply({}, snapshot, "bob", false).size(), 0);
        QCOMPARE(a::apply({}, snapshot, "host", true).size(), 1);
        // The website's colours: the same author, the same colour.
        QCOMPARE(a::authorColor("abc"), a::authorColor("abc"));
        // Values computed by the website's authorColor().
        QCOMPARE(a::authorColor("x"), QStringLiteral("#d4ef8b"));
        QCOMPARE(a::authorColor("3fd4e42d-46f8-4697-9908-b5bca40764ba"), QStringLiteral("#ff8fc7"));
    }

    void discordActivity()
    {
        using S = DiscordPresence::Snapshot;
        const DiscordPresence::Texts texts{"Private room", "Katsodi", "Open Katsodi", "https://katsodi.watch/",
                                           "https://katsodi.watch/icons/icon-512.png",
                                           "https://katsodi.watch/images/discord/room-cover.png"};
        const qint64 now = 1'800'000'000'000;
        // Nothing to show clears the activity.
        QVERIFY(DiscordPresence::activity(S{}, texts, now, 0).isEmpty());
        // A public room: its name, fandom and art, the person's avatar, and
        // two buttons (the room, Katsodi); watching since joining.
        S room;
        room.kind = "room";
        room.title = "Friday anime";
        room.subtitle = "Bleach";
        room.cover = "https://katsodi.watch/images/fandoms/anime-2.webp";
        room.link = "https://katsodi.watch/room/3fd4e42d-46f8-4697-9908-b5bca40764ba";
        room.linkLabel = "Open the room";
        room.avatar = "https://cdn.discordapp.com/avatars/1/abc.png?size=128";
        room.avatarText = "veracept";
        QJsonObject a = DiscordPresence::activity(room, texts, now, now - 60'000);
        QCOMPARE(a.value("type").toInt(), 3);
        QCOMPARE(a.value("details").toString(), QStringLiteral("Friday anime"));
        QCOMPARE(a.value("state").toString(), QStringLiteral("Bleach"));
        QCOMPARE(a.value("timestamps").toObject().value("start").toInteger(), now - 60'000);
        QJsonObject assets = a.value("assets").toObject();
        QCOMPARE(assets.value("large_image").toString(), room.cover);
        QCOMPARE(assets.value("small_image").toString(), room.avatar);
        QCOMPARE(assets.value("small_text").toString(), QStringLiteral("veracept"));
        QJsonArray buttons = a.value("buttons").toArray();
        QCOMPARE(buttons.size(), 2);
        QCOMPARE(buttons.at(0).toObject().value("url").toString(), room.link);
        QCOMPARE(buttons.at(1).toObject().value("label").toString(), QStringLiteral("Open Katsodi"));
        // The company comes first on the second line.
        room.people = DiscordPresence::friendsText(3, "ru", "Проводит время с {n} другом", "Проводит время с {n} друзьями");
        a = DiscordPresence::activity(room, texts, now, 0);
        QCOMPARE(a.value("state").toString(), QStringLiteral("Проводит время с 3 друзьями · Bleach"));
        QCOMPARE(DiscordPresence::friendsText(21, "ru", "с {n} другом", "с {n} друзьями"), QStringLiteral("с 21 другом"));
        QCOMPARE(DiscordPresence::friendsText(11, "ru", "с {n} другом", "с {n} друзьями"), QStringLiteral("с 11 друзьями"));
        QCOMPARE(DiscordPresence::friendsText(1, "en", "with {n} friend", "with {n} friends"), QStringLiteral("with 1 friend"));
        QCOMPARE(DiscordPresence::friendsText(21, "en", "with {n} friend", "with {n} friends"), QStringLiteral("with 21 friends"));
        // Without a fandom: the Katsodi room cover.
        room.cover.clear();
        a = DiscordPresence::activity(room, texts, now, 0);
        QCOMPARE(a.value("assets").toObject().value("large_image").toString(), texts.roomCover);
        // A private room says only that: no name, fandom, art or room link.
        room.cover = "https://katsodi.watch/images/fandoms/anime-2.webp";
        room.privateRoom = true;
        a = DiscordPresence::activity(room, texts, now, 0);
        QCOMPARE(a.value("details").toString(), QStringLiteral("Private room"));
        // Only how many are there: not what the room is about.
        QCOMPARE(a.value("state").toString(), room.people);
        const QByteArray json = QJsonDocument(a).toJson();
        QVERIFY(!json.contains("Friday") && !json.contains("anime-2") && !json.contains("/room/"));
        QCOMPARE(a.value("assets").toObject().value("large_image").toString(), texts.roomCover);
        QCOMPARE(a.value("buttons").toArray().size(), 1);
        // Music: listening, the cover when it is https, start and end, the
        // track's page as the first button.
        S track;
        track.kind = "music";
        track.title = "don't leave me";
        track.subtitle = "seen twice, nixony";
        track.cover = "https://i.scdn.co/image/abc";
        track.link = "https://open.spotify.com/track/abc";
        track.linkLabel = "Listen on Spotify";
        track.playing = true;
        track.position = 20.4;
        track.duration = 121;
        a = DiscordPresence::activity(track, texts, now, 0);
        QCOMPARE(a.value("type").toInt(), 2);
        QCOMPARE(a.value("assets").toObject().value("large_image").toString(), track.cover);
        const QJsonObject times = a.value("timestamps").toObject();
        QCOMPARE(times.value("end").toInteger() - times.value("start").toInteger(), 121'000);
        QCOMPARE(a.value("buttons").toArray().at(0).toObject().value("label").toString(), QStringLiteral("Listen on Spotify"));
        track.cover = "http://insecure/x.jpg";
        a = DiscordPresence::activity(track, texts, now, 0);
        QCOMPARE(a.value("assets").toObject().value("large_image").toString(), texts.logo);
        // IPC frame: opcode and length, little-endian, then the JSON.
        const QByteArray f = DiscordPresence::frame(1, {{"a", 1}});
        QCOMPARE(f.left(8), QByteArray("\x01\x00\x00\x00\x07\x00\x00\x00", 8));
        QCOMPARE(f.mid(8), QByteArray("{\"a\":1}"));
    }

    void lyricsParseAndSearchTitles()
    {
        const QVariantList lines = RoomController::parseLrc(
            QStringLiteral("[ar: Someone]\n[00:12.50] First line\n[01:02.3][00:05.00]Chorus\nno stamp"));
        QCOMPARE(lines.size(), 3);
        QCOMPARE(lines[0].toMap().value("time").toDouble(), 5.0);
        QCOMPARE(lines[0].toMap().value("text").toString(), QStringLiteral("Chorus"));
        QCOMPARE(lines[1].toMap().value("time").toDouble(), 12.5);
        QCOMPARE(lines[2].toMap().value("time").toDouble(), 62.3);
        QCOMPARE(RoomController::lyricsSearchTitle(QStringLiteral("X (from GTAVI: The Album)")), QStringLiteral("X"));
        QCOMPARE(RoomController::lyricsSearchTitle(QStringLiteral("Flower (feat. SZA) [From GTAVI: Original Score]")), QStringLiteral("Flower"));
        QCOMPARE(RoomController::lyricsSearchTitle(QStringLiteral("Plain Title")), QStringLiteral("Plain Title"));
    }

    void sharedBrowserControlComesOnlyFromThePresenter()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:9")));
        Preferences preferences(QStringLiteral("Katsodi Test"));
        Session session(&api, CredentialStore(QStringLiteral("Katsodi Test/session")));
        RoomController room(&api, &session, &preferences);
        NullScreenEngine engine;
        ScreenController screen(&api, &room, &preferences, &engine, nullptr);
        const QString presenter = QStringLiteral("40000000-0000-4000-8000-000000000004");
        const QString stranger = QStringLiteral("50000000-0000-4000-8000-000000000005");
        QJsonObject body = QJsonDocument::fromJson(joinedSnapshot()).object();
        body.insert("serverTime", "2026-11-13T12:00:00.000Z");
        body.insert("demo", QJsonObject{{"user_id", presenter}, {"status", "live"}, {"url", "https://example.org/"},
                                        {"requested_at", "2026-11-13T11:50:00Z"}, {"seen_at", "2026-11-13T11:59:50Z"},
                                        {"annotations_open", true}});
        room.applySnapshot(body);
        QCOMPARE(room.demoStatus(), QStringLiteral("live"));
        QCOMPARE(room.demoUserId(), presenter);
        QVERIFY(room.demoChannelOpen());

        const auto control = [](bool all) {
            return QJsonDocument(QJsonObject{{"t", "control"}, {"all", all}, {"ids", QJsonArray{}}}).toJson(QJsonDocument::Compact);
        };
        // Anyone but the presenter announcing control is ignored.
        emit engine.dataReceived(stranger, control(true), QStringLiteral("katsodi-cobrowse"));
        QVERIFY(!screen.canControl());
        emit engine.dataReceived(presenter.toUpper(), control(true), QStringLiteral("katsodi-cobrowse"));
        QVERIFY(screen.canControl());
        emit engine.dataReceived(presenter, QByteArray("not json"), QStringLiteral("katsodi-cobrowse"));
        QVERIFY(screen.canControl());
        emit engine.dataReceived(presenter, control(false), QStringLiteral("katsodi-cobrowse"));
        QVERIFY(!screen.canControl());
        // Without a shared browser running here, input from others does nothing.
        emit engine.dataReceived(stranger, QByteArray(R"({"t":"input","type":"text","text":"x"})"), QStringLiteral("katsodi-cobrowse"));
        QVERIFY(!screen.browserSession());
        // Only hosts may open a shared browser; this viewer is a member.
        QVERIFY(!screen.startBrowser(QStringLiteral("https://example.org/")));
    }

    void peopleFollowTheWebsitesRules()
    {
        QCOMPARE(PeopleController::normalizeUsername(QStringLiteral("  @Anna_1 ")), QStringLiteral("anna_1"));
        for (const char *bad : {"ab", "1anna", "anna-1", "a" "nnnnnnnnnnnnnnnnnnnnnnnnnnn", "", "@"})
            QVERIFY2(PeopleController::normalizeUsername(QString::fromLatin1(bad)).isEmpty(), bad);

        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:9")));
        PeopleController people(&api);
        const QString friendId = QStringLiteral("80000000-0000-4000-8000-000000000008");
        const QString askerId = QStringLiteral("90000000-0000-4000-8000-000000000009");
        const QString requestId = QStringLiteral("a0000000-0000-4000-8000-00000000000a");
        people.applyOverview(QJsonDocument::fromJson(QStringLiteral(R"({
            "friends": [{"id": "%1", "username": "anna", "display_name": "Анна Б", "since": "2026-11-01T10:00:00Z"},
                        {"id": "not-a-uuid", "username": "x", "display_name": "X"}],
            "incoming": [{"id": "%3", "user_id": "%2", "username": "boris", "display_name": "", "created_at": "2026-11-12"}],
            "outgoing": [], "blocked": []})").arg(friendId, askerId, requestId).toUtf8()).object());
        QCOMPARE(people.friends().size(), 1); // a malformed row is skipped
        const QVariantMap anna = people.friends().first().toMap();
        QCOMPARE(anna.value("initials").toString(), QStringLiteral("АБ"));
        QCOMPARE(anna.value("since").toString(), QStringLiteral("2026-11-01"));
        const QVariantMap boris = people.incoming().first().toMap();
        QCOMPARE(boris.value("requestId").toString(), requestId);
        QCOMPARE(boris.value("name").toString(), QStringLiteral("boris")); // no display name: the username

        people.applyProfile(QJsonDocument::fromJson(QStringLiteral(R"({"id": "%1", "username": "anna",
            "display_name": "Анна Б", "bio": "кино", "self": false, "fandoms": ["anime-3"],
            "progress": {"xp": 150, "level": 2, "into_level": 50, "next_level": 283,
                         "achievements": [{"unlocked_at": "2026-11-02"}, {"unlocked_at": null}]}})")
                                                     .arg(friendId).toUtf8()).object());
        QVariantMap profile = people.profile();
        QCOMPARE(profile.value("relation").toString(), QStringLiteral("friend"));
        QCOMPARE(profile.value("level").toInt(), 2);
        QCOMPARE(profile.value("unlocked").toInt(), 1);
        QCOMPARE(profile.value("achievements").toInt(), 2);
        QVERIFY(!profile.contains("minutes")); // no stats before migration 2900
        people.applyProfile(QJsonDocument::fromJson(QStringLiteral(R"({"id": "%1", "username": "anna", "together": 5400,
            "stats": {"minutes": 95, "watch_minutes": 40, "fandoms": [{"id": "anime-3", "minutes": 60}],
                      "sites": [{"host": "youtube.com", "minutes": 80}, {"minutes": 2}]}})")
                                                     .arg(friendId).toUtf8()).object());
        profile = people.profile();
        QCOMPARE(profile.value("minutes").toInt(), 95);
        QCOMPARE(profile.value("together").toInt(), 5400);
        QCOMPARE(profile.value("sites").toList().size(), 1);
        QCOMPARE(profile.value("statFandoms").toList().first().toMap().value("id").toString(), QStringLiteral("anime-3"));
        people.applyProfile(QJsonDocument::fromJson(QStringLiteral(R"({"id": "%1", "username": "boris"})")
                                                         .arg(askerId).toUtf8()).object());
        QCOMPARE(people.profile().value("relation").toString(), QStringLiteral("incoming"));
        people.applyProfile(QJsonDocument::fromJson(QByteArray(R"({"id": "bad", "username": "x"})")).object());
        QCOMPARE(people.profileErrorKey(), QStringLiteral("errorServer"));
        // Nothing is sent for an invalid name.
        QVERIFY(!people.ask(QStringLiteral("no")));
    }

    void musicLibraryKeepsOnlySafeTracks()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:9")));
        Preferences preferences(QStringLiteral("Katsodi Test"));
        Session session(&api, CredentialStore(QStringLiteral("Katsodi Test/session")));
        RoomController room(&api, &session, &preferences);
        MusicController music(&api, &room);
        // Ordinary literals: moc mistakes "//" inside a raw string for a comment.
        music.applyLibrary(QJsonDocument::fromJson(QByteArray(
            "{"
            "\"chart\": {\"checked\": \"2026-11-08T10:00:00Z\", \"tracks\": ["
            "{\"rank\": 1, \"title\": \"Blinding Lights\", \"artists\": [\"The Weeknd\"], \"streams\": 5.6e9,"
            "\"thumb\": \"https://image-cdn-fa.spotifycdn.com/x\", \"spotifyId\": \"0VjIjW4GlUZAMYd2vXMi3b\"},"
            "{\"rank\": 2, \"title\": \"Bad id\", \"artists\": [], \"spotifyId\": \"nope\"}]},"
            "\"charts\": [{\"provider\": \"youtube\", \"checked\": \"2026-11-05\", \"status\": \"stale\", \"tracks\": ["
            "{\"rank\": 1, \"title\": \"Song\", \"artists\": [\"A\", \"B\"], \"url\": \"https://www.youtube.com/watch?v=BPZkZpGMxyz\","
            "\"cover\": \"http://insecure.example.org/c.jpg\", \"plays\": 10},"
            "{\"rank\": 2, \"title\": \"Local\", \"artists\": [], \"url\": \"https://127.0.0.1/x\"}]},"
            "{\"provider\": \"spotify\", \"tracks\": [{\"rank\": 1, \"title\": \"Week\", \"artists\": [\"A\"],"
            "\"url\": \"https://open.spotify.com/track/0VjIjW4GlUZAMYd2vXMi3b\"}]},"
            "{\"provider\": \"tiktok\", \"tracks\": []}],"
            "\"collections\": {\"popular\": {\"checked\": \"c\", \"tracks\": []}, \"trending\": {\"checked\": \"c\", \"tracks\": []}}"
            "}"
        )).object());
        // Empty shelves and Spotify's week are left out; its all-time top 150 comes last.
        QCOMPARE(music.shelves().size(), 2);
        QCOMPARE(music.shelves().at(0).toMap().value("id").toString(), QStringLiteral("chart-youtube"));
        QCOMPARE(music.shelves().at(1).toMap().value("id").toString(), QStringLiteral("all-time"));
        QCOMPARE(music.tracks().size(), 1); // a loopback link is not a source
        const QVariantMap song = music.tracks().first().toMap();
        QCOMPARE(song.value("artists").toString(), QStringLiteral("A, B"));
        QCOMPARE(song.value("cover").toString(), QString()); // http artwork is not loaded
        QVERIFY(music.shelves().at(0).toMap().value("stale").toBool());
        music.setShelf(QStringLiteral("all-time"));
        QCOMPARE(music.tracks().size(), 1); // the bad Spotify id is dropped
        QCOMPARE(music.tracks().first().toMap().value("url").toString(),
                 QStringLiteral("https://open.spotify.com/track/0VjIjW4GlUZAMYd2vXMi3b"));
        music.setQuery(QStringLiteral("weeknd"));
        QCOMPARE(music.tracks().size(), 1);
        music.setQuery(QStringLiteral("nothing like this"));
        QCOMPARE(music.tracks().size(), 0);
        QVERIFY(!music.roomTakesTracks());
        // The home feed takes the shelves in turns, whatever the screen's filter.
        const QVariantList feed = music.feedTracks(10);
        QCOMPARE(feed.size(), 2);
        QCOMPARE(feed.at(0).toMap().value("shelf").toString(), QStringLiteral("chart-youtube"));
        QCOMPARE(feed.at(1).toMap().value("shelf").toString(), QStringLiteral("all-time"));
        QCOMPARE(music.feedTracks(1).size(), 1);
    }

    void musicFeedTakesShelvesInTurns()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:9")));
        Preferences preferences(QStringLiteral("Katsodi Test"));
        Session session(&api, CredentialStore(QStringLiteral("Katsodi Test/session")));
        RoomController room(&api, &session, &preferences);
        MusicController music(&api, &room);
        music.applyLibrary(QJsonDocument::fromJson(QByteArray(
            "{\"charts\": [{\"provider\": \"youtube\", \"tracks\": ["
            "{\"rank\": 1, \"title\": \"Y1\", \"artists\": [], \"url\": \"https://www.youtube.com/watch?v=aaaaaaaaaaa\"},"
            "{\"rank\": 2, \"title\": \"Y2\", \"artists\": [], \"url\": \"https://www.youtube.com/watch?v=bbbbbbbbbbb\"}]}],"
            "\"collections\": {\"trending\": {\"tracks\": ["
            "{\"title\": \"T1\", \"artists\": [], \"url\": \"https://soundcloud.com/a/t1\"},"
            "{\"title\": \"Same\", \"artists\": [], \"url\": \"https://www.youtube.com/watch?v=bbbbbbbbbbb\"}]},"
            "\"popular\": {\"tracks\": [{\"title\": \"P1\", \"artists\": [], \"url\": \"https://soundcloud.com/a/p1\"}]}}}"
        )).object());
        QStringList titles;
        for (const QVariant &t : music.feedTracks(10))
            titles << t.toMap().value("title").toString();
        // Trending, popular, then the charts; a link twice comes once.
        QCOMPARE(titles, (QStringList{"T1", "P1", "Y1", "Same"}));
    }

    void musicPlayerQueueRules()
    {
        // Which links the app can play.
        QCOMPARE(MusicPlayerController::playableKind(QStringLiteral("https://www.youtube.com/watch?v=dQw4w9WgXcQ")),
                 QStringLiteral("youtube"));
        QCOMPARE(MusicPlayerController::playableKind(QStringLiteral("https://soundcloud.com/artist/track")),
                 QStringLiteral("soundcloud"));
        QCOMPARE(MusicPlayerController::playableKind(QStringLiteral("https://open.spotify.com/track/") + QString(22, QLatin1Char('a'))),
                 QStringLiteral("spotify"));
        QVERIFY(MusicPlayerController::playableKind(QStringLiteral("https://open.spotify.com/album/") + QString(22, QLatin1Char('a'))).isEmpty());
        QVERIFY(MusicPlayerController::playableKind(QStringLiteral("https://music.apple.com/us/song/x/1")).isEmpty());
        QVERIFY(MusicPlayerController::playableKind(QStringLiteral("http://open.spotify.com/track/") + QString(22, QLatin1Char('a'))).isEmpty());

        // Next and previous with each repeat mode.
        QCOMPARE(MusicPlayerController::following(0, 3, QStringLiteral("off"), true), 1);
        QCOMPARE(MusicPlayerController::following(2, 3, QStringLiteral("off"), true), -1);
        QCOMPARE(MusicPlayerController::following(2, 3, QStringLiteral("all"), true), 0);
        QCOMPARE(MusicPlayerController::following(0, 3, QStringLiteral("all"), false), 2);
        QCOMPARE(MusicPlayerController::following(0, 3, QStringLiteral("off"), false), 0);
        QCOMPARE(MusicPlayerController::following(1, 3, QStringLiteral("one"), true), 1);
        QCOMPARE(MusicPlayerController::following(0, 0, QStringLiteral("all"), true), -1);

        // Shuffle keeps every track once and the chosen one first.
        const QList<int> order = MusicPlayerController::shuffledOrder(10, 4, 1234);
        QCOMPARE(order.size(), 10);
        QCOMPARE(order.first(), 4);
        QList<int> sorted = order;
        std::sort(sorted.begin(), sorted.end());
        for (int i = 0; i < 10; ++i)
            QCOMPARE(sorted.at(i), i);

        // A queue keeps only playable tracks; nothing starts without a window.
        Preferences preferences(QStringLiteral("Katsodi Test"));
        MusicPlayerController player(&preferences, QUrl(QStringLiteral("http://127.0.0.1:9")), QString());
        player.playList({QVariantMap{{"title", "A"}, {"url", "https://music.apple.com/us/song/a/1"}},
                         QVariantMap{{"title", "B"}, {"url", "https://soundcloud.com/x/b"}},
                         QVariantMap{{"title", "C"}, {"url", "https://youtu.be/dQw4w9WgXcQ"}}},
                        2);
        QCOMPARE(player.queue().size(), 2);
        QCOMPARE(player.current().value(QStringLiteral("title")).toString(), QStringLiteral("C"));
        QCOMPARE(player.state(), QStringLiteral("off"));
        player.playNext(QVariantMap{{"title", "D"}, {"url", "https://soundcloud.com/x/d"}});
        QCOMPARE(player.queue().at(2).toMap().value(QStringLiteral("title")).toString(), QStringLiteral("D"));
        // Add to queue appends only playable tracks at the end.
        player.enqueue({QVariantMap{{"title", "E"}, {"url", "https://soundcloud.com/x/e"}},
                        QVariantMap{{"title", "F"}, {"url", "https://music.apple.com/us/song/f/1"}}});
        QCOMPARE(player.queue().size(), 4);
        QCOMPARE(player.queue().last().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("E"));
        player.stop();
        QCOMPARE(player.index(), -1);
        // With nothing queued, Add to queue starts the list.
        player.enqueue({QVariantMap{{"title", "G"}, {"url", "https://soundcloud.com/x/g"}}});
        QCOMPARE(player.current().value(QStringLiteral("title")).toString(), QStringLiteral("G"));
        player.stop();
    }

    void invitationTokensComeOnlyFromInvitations()
    {
        const QString token = QString(40, QLatin1Char('A')) + QStringLiteral("b-_");
        QCOMPARE(RoomController::inviteToken(token), token);
        QCOMPARE(RoomController::inviteToken(QStringLiteral("  ") + token + QStringLiteral("\n")), token);
        QCOMPARE(RoomController::inviteToken(QStringLiteral("https://katsodi.example/join#") + token), token);
        QCOMPARE(RoomController::inviteToken(QStringLiteral("https://katsodi.example/invite/") + token), token);
        QCOMPARE(RoomController::inviteToken(QStringLiteral("https://katsodi.example/invite/") + token + QStringLiteral("?x=1")),
                 token);
        QVERIFY(RoomController::inviteToken(token.left(42)).isEmpty());
        QVERIFY(RoomController::inviteToken(token + QStringLiteral("A")).isEmpty());
        QVERIFY(RoomController::inviteToken(QStringLiteral("https://katsodi.example/join#") + token.left(30)
                                            + QStringLiteral("<script>")).isEmpty());
        QVERIFY(RoomController::inviteToken(QString()).isEmpty());
    }

    void playerStaysOffWithoutHelperOrSource()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:9")));
        Preferences preferences(QStringLiteral("Katsodi Test"));
        Session session(&api, CredentialStore(QStringLiteral("Katsodi Test/session")));
        RoomController room(&api, &session, &preferences);
        PlayerController player(&room, &preferences, QUrl(QStringLiteral("http://127.0.0.1:9")), QString());
        QVERIFY(!player.available());
        QCOMPARE(player.state(), QStringLiteral("off"));
        // Asking for a surface without a helper never starts a process.
        player.setSurface(nullptr, 0, 0, 640, 360, true);
        QCOMPARE(player.state(), QStringLiteral("off"));
        player.togglePlay(); // ignored: nothing is ready
        player.seek(10);
        QCOMPARE(player.position(), 0.0);
    }

    void libraryKeepsDraftsSavedAndFandoms()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("library.sqlite"));
        {
            LocalLibrary library(file);
            QVERIFY(library.available());
            QCOMPARE(library.createDraft({{"name", "ab"}, {"format", "video"}, {"visibility", "public"}}),
                     QStringLiteral("createNameInvalid"));
            QCOMPARE(library.createDraft({{"name", "Вечер кино"}, {"format", "video"}, {"visibility", "public"},
                                          {"url", "http://insecure.example.org/"}}),
                     QStringLiteral("createUrlInvalid"));
            QCOMPARE(library.createDraft({{"name", "Вечер кино"}, {"format", "podcast"}, {"visibility", "public"}}),
                     QStringLiteral("errorInvalid"));
            QCOMPARE(library.createDraft({{"name", "  Вечер кино  "}, {"description", "чай"}, {"format", "video"},
                                          {"visibility", "private"}, {"url", "https://youtu.be/x"}, {"art", "moon"}}),
                     QString());
            QCOMPARE(library.count(), 1);
            QCOMPARE(library.data(library.index(0), LocalLibrary::NameRole).toString(), QStringLiteral("Вечер кино"));
            QVERIFY(library.toggleSaved(room1));
            QVERIFY(library.isSaved(room1));
            QVERIFY(!library.toggleSaved(QStringLiteral("not-a-uuid")));
            QVERIFY(library.toggleFollowed(QStringLiteral("anime-3")));
            QVERIFY(!library.toggleFollowed(QStringLiteral("../x")));
        }
        {
            // Everything survives a restart.
            LocalLibrary library(file);
            QCOMPARE(library.count(), 1);
            QVERIFY(library.isSaved(room1));
            QVERIFY(library.isFollowed(QStringLiteral("anime-3")));
            QVERIFY(!library.toggleSaved(room1)); // toggles off
            const QString id = library.data(library.index(0), LocalLibrary::IdRole).toString();
            library.deleteDraft(id);
            QCOMPARE(library.count(), 0);
        }
        {
            // A damaged file is kept aside and a fresh database is created.
            QFile broken(file);
            QVERIFY(broken.open(QIODevice::WriteOnly | QIODevice::Truncate));
            broken.write(QByteArray(4096, 'x'));
            broken.close();
            LocalLibrary library(file);
            QVERIFY(library.recovered());
            QVERIFY(library.available());
            QCOMPARE(library.count(), 0);
            QVERIFY(!QDir(dir.path()).entryList({QStringLiteral("library.sqlite.corrupt-*")}).isEmpty());
        }
    }

    void searchFindsRoomsAndFandoms()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:1")));
        RoomListModel rooms(&api);
        rooms.apply(QJsonObject{{"rooms", QJsonArray{roomJson()}}});
        FandomModel fandoms(QUrl(QStringLiteral("file:///art/")));
        SearchModel search(&rooms, &fandoms, nullptr); // no video search here
        QCOMPARE(search.count(), 0); // empty query: nothing, no work
        search.setQuery(QStringLiteral("вечер"));
        // The room first; a fandom that sounds alike ("Witcher") may follow.
        QVERIFY(search.count() >= 1);
        QCOMPARE(search.data(search.index(0), SearchModel::TypeRole).toString(), QStringLiteral("room"));
        search.setQuery(QStringLiteral("star"));
        QVERIFY(search.count() >= 2);
        QVERIFY(search.count() <= SearchModel::perGroup * 2);
        search.setFilter(QStringLiteral("rooms"));
        QCOMPARE(search.count(), 0);
        search.setFilter(QStringLiteral("bogus"));
        QCOMPARE(search.filter(), QStringLiteral("rooms"));
    }

    void posterIdsAreConfined()
    {
        QSize size;
        int radius = 0;
        QString relative;
        QVERIFY(PosterImageProvider::parse(QStringLiteral("240x336x24/fandoms/cinema-0.webp"), &size, &radius, &relative));
        QCOMPARE(size, QSize(240, 336));
        QCOMPARE(relative, QStringLiteral("fandoms/cinema-0.webp"));
        for (const char *bad : {"240x336x24/../secret.webp", "240x336x24/fandoms/../../a.webp", "0x10x1/fandoms/a.webp",
                                "99999x1x1/fandoms/a.webp", "240x336x24/C:/Windows/a.webp", "240x336x24/fandoms/a.png",
                                "240x336x24/other/a.webp"})
            QVERIFY2(!PosterImageProvider::parse(QString::fromLatin1(bad), &size, &radius, &relative), bad);
        // Rendering never decodes at full size and keeps the corners clear.
        QTemporaryDir dir;
        QImage source(800, 1200, QImage::Format_RGB32);
        source.fill(Qt::red);
        const QString file = dir.filePath(QStringLiteral("a.png"));
        QVERIFY(source.save(file));
        const QImage out = PosterImageProvider::render(file, QSize(100, 100), 20);
        QCOMPARE(out.size(), QSize(100, 100));
        QCOMPARE(qAlpha(out.pixel(0, 0)), 0);
        QCOMPARE(qAlpha(out.pixel(50, 50)), 255);
    }

    void apiRefusesForeignPaths()
    {
        ApiClient api(QUrl(QStringLiteral("http://127.0.0.1:1")));
        QObject context;
        int calls = 0;
        for (const QString &path : {QStringLiteral("https://evil.example/api/native/v1/x"),
                                    QStringLiteral("/api/rooms/1"), QStringLiteral("/api/native/v1/../../admin"),
                                    QStringLiteral("/api/native/v1/rooms\\x"), QStringLiteral("/api/native/v1/a b")}) {
            api.getPublic(path, &context, [&](const QJsonObject &, const ApiError *error) {
                ++calls;
                QVERIFY(error);
                QCOMPARE(error->code, QStringLiteral("invalid_request"));
            });
        }
        QCOMPARE(calls, 5);
    }

    // --- Linux platform layer (LINUX_APP_SPEC 14) --------------------------

    void emojiAsAppleImages()
    {
        EmojiText emoji(QStringLiteral("/emoji"));
        emoji.setKeys({QStringLiteral("1f916"), QStringLiteral("2764"), QStringLiteral("1f1f5-1f1f1"),
                       QStringLiteral("1f44d-1f3fd"), QStringLiteral("1f469-200d-1f4bb"), QStringLiteral("a9"),
                       QStringLiteral("31-20e3")});
        QCOMPARE(EmojiText::keyOf(QStringLiteral("❤️")), QStringLiteral("2764"));
        using Parts = QList<EmojiText::Part>;
        QCOMPARE(emoji.split(QStringLiteral("hi 🤖!")),
                 (Parts{{QStringLiteral("hi "), {}}, {QStringLiteral("🤖"), QStringLiteral("1f916")}, {QStringLiteral("!"), {}}}));
        // Flags, skin tones, ZWJ sequences and keycaps are one image each.
        QCOMPARE(emoji.split(QStringLiteral("🇵🇱👍🏽👩‍💻1️⃣")),
                 (Parts{{QStringLiteral("🇵🇱"), QStringLiteral("1f1f5-1f1f1")},
                        {QStringLiteral("👍🏽"), QStringLiteral("1f44d-1f3fd")},
                        {QStringLiteral("👩‍💻"), QStringLiteral("1f469-200d-1f4bb")},
                        {QStringLiteral("1️⃣"), QStringLiteral("31-20e3")}}));
        // A heart with the selector is an emoji; ©, digits and a bare ❤ stay text.
        QCOMPARE(emoji.split(QStringLiteral("❤️")), (Parts{{QStringLiteral("❤️"), QStringLiteral("2764")}}));
        QCOMPARE(emoji.split(QStringLiteral("© 1 ❤")), (Parts{{QStringLiteral("© 1 ❤"), {}}}));
        QCOMPARE(emoji.split(QString()), Parts{});
        // Styled text: an image in place of the emoji, the escaping kept.
        const QString rich = emoji.rich(QStringLiteral("<b>🤖"), 16);
        QVERIFY2(rich.startsWith(QStringLiteral("&lt;b&gt;<img src=\"file:///emoji/1f916.webp\" width=\"16\"")), qPrintable(rich));
        QCOMPARE(emoji.image(QStringLiteral("🇵🇱")), QUrl(QStringLiteral("file:///emoji/1f1f5-1f1f1.webp")));
        QVERIFY(emoji.image(QStringLiteral("🦕")).isEmpty());
    }

    void discordSocketPathsInOrder()
    {
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("XDG_RUNTIME_DIR"), QStringLiteral("/run/user/1000"));
        environment.insert(QStringLiteral("TMPDIR"), QStringLiteral("/var/tmp/"));
        const QStringList names = discordSocketNames(environment, true);
        QCOMPARE(names.size(), 50); // 5 folders × n = 0…9
        QCOMPARE(names.at(0), QStringLiteral("/run/user/1000/discord-ipc-0"));
        QCOMPARE(names.at(1), QStringLiteral("/run/user/1000/app/com.discordapp.Discord/discord-ipc-0"));
        QCOMPARE(names.at(2), QStringLiteral("/run/user/1000/snap.discord/discord-ipc-0"));
        QCOMPARE(names.at(3), QStringLiteral("/var/tmp/discord-ipc-0"));
        QCOMPARE(names.at(4), QStringLiteral("/tmp/discord-ipc-0"));
        QCOMPARE(names.at(5), QStringLiteral("/run/user/1000/discord-ipc-1"));
        QCOMPARE(names.last(), QStringLiteral("/tmp/discord-ipc-9"));
        // No runtime folder, a relative TMPDIR: only /tmp is tried.
        QProcessEnvironment bare;
        bare.insert(QStringLiteral("TMPDIR"), QStringLiteral("relative"));
        QCOMPARE(discordSocketNames(bare, true).first(), QStringLiteral("/tmp/discord-ipc-0"));
        QCOMPARE(discordSocketNames(bare, true).size(), 10);
        // Windows: the pipe names, unchanged.
        const QStringList pipes = discordSocketNames(environment, false);
        QCOMPARE(pipes.size(), 10);
        QCOMPARE(pipes.first(), QStringLiteral("discord-ipc-0"));
    }

    void systemInfoReadsMemoryAndMotion()
    {
        constexpr quint64 gib = 1024ull * 1024 * 1024;
        QCOMPARE(SystemInfo::cappedMemory(8 * gib, "max\n"), 8 * gib);
        QCOMPARE(SystemInfo::cappedMemory(8 * gib, QByteArray::number(2 * gib) + "\n"), 2 * gib);
        QCOMPARE(SystemInfo::cappedMemory(2 * gib, QByteArray::number(8 * gib)), 2 * gib);
        QCOMPARE(SystemInfo::cappedMemory(0, QByteArray::number(gib)), gib);
        QCOMPARE(SystemInfo::cappedMemory(4 * gib, "garbage"), 4 * gib);
        // A container capped at 2 GiB counts as weak in Auto mode.
        QVERIFY(Preferences::autoLow(SystemInfo::cappedMemory(16 * gib, QByteArray::number(2 * gib)), 8));

        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const QString path = folder.filePath(QStringLiteral("kdeglobals"));
        QVERIFY(!SystemInfo::kdeAnimationsOff(path)); // no file
        const auto write = [&path](const QByteArray &text) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(text);
        };
        write("[KDE]\nAnimationDurationFactor=0\n");
        QVERIFY(SystemInfo::kdeAnimationsOff(path));
        write("[KDE]\nAnimationDurationFactor=0.5\n");
        QVERIFY(!SystemInfo::kdeAnimationsOff(path));
        write("[General]\nColorScheme=Breeze\n");
        QVERIFY(!SystemInfo::kdeAnimationsOff(path));
    }

    void x11WindowFilter()
    {
        X11WindowFacts window;
        window.title = QStringLiteral("Firefox");
        window.process = 4242;
        window.viewable = true;
        window.width = 1280;
        window.height = 800;
        QVERIFY(x11Shareable(window, 1000));
        QVERIFY(!x11Shareable(window, 4242)); // our own
        X11WindowFacts untitled = window;
        untitled.title = QStringLiteral("   ");
        QVERIFY(!x11Shareable(untitled, 1000));
        X11WindowFacts dock = window;
        dock.normalType = false;
        QVERIFY(!x11Shareable(dock, 1000));
        X11WindowFacts tool = window;
        tool.skipTaskbar = true;
        QVERIFY(!x11Shareable(tool, 1000));
        X11WindowFacts unmapped = window;
        unmapped.viewable = false;
        QVERIFY(!x11Shareable(unmapped, 1000));
        unmapped.hidden = true; // minimized: listed, marked
        QVERIFY(x11Shareable(unmapped, 1000));
        X11WindowFacts tiny = window;
        tiny.width = 40;
        QVERIFY(!x11Shareable(tiny, 1000));
    }

    void playerNavigationPolicy()
    {
        using namespace katsodi::helper;
        QVERIFY(acceptableOrigin(QUrl(QStringLiteral("https://katsodi.watch"))));
        QVERIFY(acceptableOrigin(QUrl(QStringLiteral("http://127.0.0.1:8787"))));
        QVERIFY(!acceptableOrigin(QUrl(QStringLiteral("http://katsodi.watch"))));
        QVERIFY(!acceptableOrigin(QUrl(QStringLiteral("https://katsodi.watch/path"))));
        QVERIFY(!acceptableOrigin(QUrl(QStringLiteral("https://user@katsodi.watch"))));
        QVERIFY(!acceptableOrigin(QUrl(QStringLiteral("file:///etc/passwd"))));
        QVERIFY(browsable(QUrl(QStringLiteral("https://www.netflix.com/browse"))));
        QVERIFY(!browsable(QUrl(QStringLiteral("file:///home"))));
        QVERIFY(!browsable(QUrl(QStringLiteral("javascript:alert(1)"))));
        QVERIFY(!browsable(QUrl(QStringLiteral("https://user:pass@example.com/"))));
    }

    void browserHostRefusesPrivateNetwork()
    {
        using namespace katsodi::helper;
        for (const char *host : {"localhost", "127.0.0.1", "10.1.2.3", "192.168.0.10", "172.16.5.4", "100.64.0.1",
                                 "169.254.1.1", "printer.local", "router.lan", "::1", "[fd00::1]", "0x7f000001", "2130706433"})
            QVERIFY2(privateHost(QString::fromLatin1(host)), host);
        for (const char *host : {"example.com", "8.8.8.8", "www.youtube.com"})
            QVERIFY2(!privateHost(QString::fromLatin1(host)), host);
        QVERIFY(!browsable(QUrl(QStringLiteral("http://192.168.1.1/admin"))));
    }

    void appImageUpdateChecksumAndSignature()
    {
        const QString sha(64, u'a');
        const QJsonObject entry{{QStringLiteral("version"), QStringLiteral("1.4.0")},
                                {QStringLiteral("url"), QStringLiteral("https://katsodi.watch/download/Katsodi-1.4.0-x86_64.AppImage")},
                                {QStringLiteral("sha256"), sha},
                                {QStringLiteral("signature"), QStringLiteral("https://katsodi.watch/download/Katsodi-1.4.0-x86_64.AppImage.sig")}};
        const QJsonObject update{{QStringLiteral("version"), QStringLiteral("1.3.0")},
                                 {QStringLiteral("url"), QStringLiteral("https://katsodi.watch/download/Katsodi-Setup-1.3.0.exe")},
                                 {QStringLiteral("sha256"), QString(64, u'b')},
                                 {QStringLiteral("platforms"), QJsonObject{{QStringLiteral("linux-appimage-x86_64"), entry}}}};
        // Windows reads the top-level fields, untouched for old clients.
        QCOMPARE(Updater::offerFor(update, QString()).version, QStringLiteral("1.3.0"));
        const Updater::Offer linux = Updater::offerFor(update, QStringLiteral("linux-appimage-x86_64"));
        QVERIFY(linux.valid());
        QCOMPARE(linux.version, QStringLiteral("1.4.0"));
        QCOMPARE(linux.sha256, sha.toLatin1());
        QVERIFY(linux.signature.isValid());
        QVERIFY(!Updater::offerFor(update, QStringLiteral("linux-appimage-aarch64")).valid()); // not offered
        // An AppImage without a signature, a foreign host or a bad checksum is never offered.
        QJsonObject unsigned_ = entry;
        unsigned_.remove(QStringLiteral("signature"));
        QJsonObject foreign = entry;
        foreign.insert(QStringLiteral("url"), QStringLiteral("https://evil.example/Katsodi.AppImage"));
        QJsonObject shortSum = entry;
        shortSum.insert(QStringLiteral("sha256"), QStringLiteral("abc"));
        for (const QJsonObject &bad : {unsigned_, foreign, shortSum})
            QVERIFY(!Updater::offerFor(QJsonObject{{QStringLiteral("platforms"),
                                                    QJsonObject{{QStringLiteral("linux-appimage-x86_64"), bad}}}},
                                       QStringLiteral("linux-appimage-x86_64")).valid());
#ifdef KATSODI_LINUX
        QVERIFY(Updater::platformKey().startsWith(QStringLiteral("linux-appimage-")));
        // A real detached signature from a throwaway key.
        const QString gpg = QStandardPaths::findExecutable(QStringLiteral("gpg"));
        if (gpg.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("gpgv")).isEmpty())
            QSKIP("gpg and gpgv are needed for the signature part");
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QFile::setPermissions(home.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const auto run = [&](const QStringList &arguments, QByteArray *out = nullptr) {
            QProcess process;
            process.start(gpg, QStringList{QStringLiteral("--homedir"), home.path(), QStringLiteral("--batch"),
                                           QStringLiteral("--pinentry-mode"), QStringLiteral("loopback"),
                                           QStringLiteral("--passphrase"), QString()} + arguments);
            const bool ok = process.waitForFinished(60000) && process.exitCode() == 0;
            if (out)
                *out = process.readAllStandardOutput();
            return ok;
        };
        QVERIFY(run({QStringLiteral("--quick-gen-key"), QStringLiteral("Katsodi Test <test@katsodi.invalid>"),
                     QStringLiteral("ed25519"), QStringLiteral("sign"), QStringLiteral("never")}));
        QByteArray key;
        QVERIFY(run({QStringLiteral("--armor"), QStringLiteral("--export")}, &key));
        QVERIFY(key.contains("BEGIN PGP PUBLIC KEY BLOCK"));
        const QString image = home.filePath(QStringLiteral("Katsodi.AppImage"));
        {
            QFile file(image);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("an AppImage, for the test");
        }
        QVERIFY(run({QStringLiteral("--detach-sign"), QStringLiteral("--output"), image + QStringLiteral(".sig"), image}));
        QVERIFY(Updater::signatureVerifies(image, image + QStringLiteral(".sig"), key));
        QVERIFY(!Updater::signatureVerifies(image, image + QStringLiteral(".sig"), QByteArray())); // no key compiled in
        {
            QFile file(image);
            QVERIFY(file.open(QIODevice::Append));
            file.write("!"); // tampered after signing
        }
        QVERIFY(!Updater::signatureVerifies(image, image + QStringLiteral(".sig"), key));
#endif
    }

#ifdef KATSODI_LINUX
    void secretStoreRoundTrip()
    {
        const CredentialStore store(QStringLiteral("Katsodi Test/linux-roundtrip"));
        if (!store.available())
            QSKIP("No Secret Service on this session (libsecret or a keyring daemon is missing).");
        QVERIFY(store.write(QStringLiteral("token-é-123")));
        QCOMPARE(store.read().value_or(QString()), QStringLiteral("token-é-123"));
        store.remove();
        QVERIFY(!store.read().has_value());
    }
#endif
};

QTEST_MAIN(CoreTest)
#include "tst_core.moc"
