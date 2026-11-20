#include "domain/Annotations.h"

#include <QStringList>

namespace katsodi::annotations {
namespace {

const QStringList strokeTools{QStringLiteral("pen"), QStringLiteral("highlighter"), QStringLiteral("arrow"),
                              QStringLiteral("box")};
const QStringList stampKinds{QStringLiteral("check"), QStringLiteral("cross"), QStringLiteral("star"),
                             QStringLiteral("question")};

bool unit(const QJsonValue &value) { return value.isDouble() && value.toDouble() >= 0 && value.toDouble() <= 1; }

bool markId(const QJsonValue &value)
{
    const QString id = value.toString();
    return value.isString() && !id.isEmpty() && id.size() <= 40;
}

bool points(const QJsonValue &value)
{
    if (!value.isArray())
        return false;
    const QJsonArray list = value.toArray();
    if (list.isEmpty() || list.size() > 400)
        return false;
    for (const QJsonValue &point : list) {
        const QJsonArray pair = point.toArray();
        if (pair.size() != 2 || !unit(pair.at(0)) || !unit(pair.at(1)))
            return false;
    }
    return true;
}

// A stored mark (snapshot entry): the same shapes plus `kind` and `author`.
QJsonObject validMark(const QJsonObject &mark)
{
    const QString kind = mark.value(QLatin1StringView("kind")).toString();
    const QString author = mark.value(QLatin1StringView("author")).toString();
    if (!markId(mark.value(QLatin1StringView("id"))) || author.size() > 64)
        return {};
    QJsonObject base{{QStringLiteral("kind"), kind},
                     {QStringLiteral("id"), mark.value(QLatin1StringView("id"))},
                     {QStringLiteral("author"), author}};
    if (kind == QLatin1StringView("stroke")) {
        if (!strokeTools.contains(mark.value(QLatin1StringView("tool")).toString())
            || !points(mark.value(QLatin1StringView("points"))))
            return {};
        base.insert(QStringLiteral("tool"), mark.value(QLatin1StringView("tool")));
        base.insert(QStringLiteral("points"), mark.value(QLatin1StringView("points")));
        return base;
    }
    if (!unit(mark.value(QLatin1StringView("x"))) || !unit(mark.value(QLatin1StringView("y"))))
        return {};
    base.insert(QStringLiteral("x"), mark.value(QLatin1StringView("x")));
    base.insert(QStringLiteral("y"), mark.value(QLatin1StringView("y")));
    if (kind == QLatin1StringView("stamp")) {
        if (!stampKinds.contains(mark.value(QLatin1StringView("stamp")).toString()))
            return {};
        base.insert(QStringLiteral("stamp"), mark.value(QLatin1StringView("stamp")));
        return base;
    }
    if (kind == QLatin1StringView("text")) {
        const QString text = mark.value(QLatin1StringView("text")).toString();
        if (text.isEmpty() || text.size() > 80)
            return {};
        base.insert(QStringLiteral("text"), text);
        return base;
    }
    return kind == QLatin1StringView("hint") ? base : QJsonObject();
}

} // namespace

QJsonObject validSignal(const QJsonObject &signal)
{
    const QString t = signal.value(QLatin1StringView("t")).toString();
    if (t == QLatin1StringView("stroke")) {
        if (!markId(signal.value(QLatin1StringView("id"))) || !strokeTools.contains(signal.value(QLatin1StringView("tool")).toString())
            || !points(signal.value(QLatin1StringView("points"))))
            return {};
        return {{QStringLiteral("t"), t}, {QStringLiteral("id"), signal.value(QLatin1StringView("id"))},
                {QStringLiteral("tool"), signal.value(QLatin1StringView("tool"))},
                {QStringLiteral("points"), signal.value(QLatin1StringView("points"))}};
    }
    if (t == QLatin1StringView("pointer")) {
        if (!unit(signal.value(QLatin1StringView("x"))) || !unit(signal.value(QLatin1StringView("y"))))
            return {};
        return {{QStringLiteral("t"), t}, {QStringLiteral("x"), signal.value(QLatin1StringView("x"))},
                {QStringLiteral("y"), signal.value(QLatin1StringView("y"))}};
    }
    if (t == QLatin1StringView("stamp") || t == QLatin1StringView("text") || t == QLatin1StringView("hint")) {
        QJsonObject mark = signal;
        mark.insert(QStringLiteral("kind"), t);
        mark.insert(QStringLiteral("author"), QString());
        if (t == QLatin1StringView("text"))
            mark.insert(QStringLiteral("text"), signal.value(QLatin1StringView("text")).toString().trimmed());
        QJsonObject valid = validMark(mark);
        if (valid.isEmpty())
            return {};
        valid.remove(QStringLiteral("kind"));
        valid.remove(QStringLiteral("author"));
        valid.insert(QStringLiteral("t"), t);
        return valid;
    }
    if (t == QLatin1StringView("erase")) {
        const QJsonArray ids = signal.value(QLatin1StringView("ids")).toArray();
        if (ids.isEmpty() || ids.size() > 50)
            return {};
        for (const QJsonValue &id : ids)
            if (!markId(id))
                return {};
        return {{QStringLiteral("t"), t}, {QStringLiteral("ids"), ids}};
    }
    if (t == QLatin1StringView("clear")) {
        const QString scope = signal.value(QLatin1StringView("scope")).toString();
        if (scope != QLatin1StringView("mine") && scope != QLatin1StringView("all"))
            return {};
        return {{QStringLiteral("t"), t}, {QStringLiteral("scope"), scope}};
    }
    if (t == QLatin1StringView("snapshot")) {
        const QJsonArray marks = signal.value(QLatin1StringView("marks")).toArray();
        if (marks.size() > maxMarks)
            return {};
        QJsonArray clean;
        for (const QJsonValue &mark : marks) {
            const QJsonObject valid = validMark(mark.toObject());
            if (valid.isEmpty())
                return {};
            clean.append(valid);
        }
        return {{QStringLiteral("t"), t}, {QStringLiteral("marks"), clean}};
    }
    return {};
}

QJsonArray apply(const QJsonArray &marks, const QJsonObject &signal, const QString &author, bool trusted)
{
    const QString t = signal.value(QLatin1StringView("t")).toString();
    const QString id = signal.value(QLatin1StringView("id")).toString();
    auto indexOf = [&](const QString &markId) {
        for (int i = 0; i < marks.size(); ++i)
            if (marks.at(i).toObject().value(QLatin1StringView("id")).toString() == markId)
                return i;
        return -1;
    };
    auto capped = [](QJsonArray list) {
        while (list.size() > maxMarks)
            list.removeFirst();
        return list;
    };
    if (t == QLatin1StringView("stroke")) {
        const int at = indexOf(id);
        if (at >= 0 && marks.at(at).toObject().value(QLatin1StringView("author")).toString() != author)
            return marks;
        const QJsonObject next{{QStringLiteral("kind"), QStringLiteral("stroke")}, {QStringLiteral("id"), id},
                               {QStringLiteral("author"), author},
                               {QStringLiteral("tool"), signal.value(QLatin1StringView("tool"))},
                               {QStringLiteral("points"), signal.value(QLatin1StringView("points"))}};
        // Strokes arrive repeatedly while drawn; the newest copy replaces it.
        QJsonArray out = marks;
        if (at >= 0)
            out.replace(at, next);
        else
            out.append(next);
        return capped(out);
    }
    if (t == QLatin1StringView("stamp") || t == QLatin1StringView("text") || t == QLatin1StringView("hint")) {
        if (indexOf(id) >= 0)
            return marks;
        QJsonObject next = signal;
        next.remove(QStringLiteral("t"));
        next.insert(QStringLiteral("kind"), t);
        next.insert(QStringLiteral("author"), author);
        QJsonArray out = marks;
        out.append(next);
        return capped(out);
    }
    if (t == QLatin1StringView("erase")) {
        const QJsonArray ids = signal.value(QLatin1StringView("ids")).toArray();
        QJsonArray out;
        for (const QJsonValue &mark : marks) {
            const QJsonObject m = mark.toObject();
            if (!(ids.contains(m.value(QLatin1StringView("id"))) && m.value(QLatin1StringView("author")).toString() == author))
                out.append(m);
        }
        return out;
    }
    if (t == QLatin1StringView("clear")) {
        if (signal.value(QLatin1StringView("scope")).toString() == QLatin1StringView("all"))
            return trusted ? QJsonArray() : marks;
        QJsonArray out;
        for (const QJsonValue &mark : marks)
            if (mark.toObject().value(QLatin1StringView("author")).toString() != author)
                out.append(mark);
        return out;
    }
    if (t == QLatin1StringView("snapshot"))
        return trusted ? capped(signal.value(QLatin1StringView("marks")).toArray()) : marks;
    return marks; // pointer: shown briefly, never stored
}

QString authorColor(const QString &author)
{
    static const char *const colors[] = {"#d4ef8b", "#ff8fc7", "#7cc8ff", "#ffb86b", "#b69cff", "#5eead4"};
    // The website's hash: h = h * 31 + UTF-16 code unit, as a 32-bit integer.
    qint32 hash = 0;
    for (const QChar c : author)
        hash = qint32(quint32(hash) * 31u + c.unicode());
    const qint64 positive = hash < 0 ? -qint64(hash) : qint64(hash);
    return QString::fromLatin1(colors[positive % 6]);
}

} // namespace katsodi::annotations
