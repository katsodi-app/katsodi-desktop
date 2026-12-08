#include "presentation/EmojiText.h"

#include <QDir>

namespace katsodi {

namespace {

constexpr char32_t variationSelector = 0xFE0F;

/**
 * Lone symbols drawn as emoji without U+FE0F (Unicode Emoji_Presentation in
 * the Basic Multilingual Plane). Others, like © or ↔, stay text unless the
 * text asks for the emoji form with U+FE0F.
 */
bool presentsAsEmoji(char32_t c)
{
    if (c >= 0x1F000)
        return true;
    static const QList<QPair<char32_t, char32_t>> ranges = {
        {0x231A, 0x231B}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3}, {0x25FD, 0x25FE},
        {0x2614, 0x2615}, {0x2648, 0x2653}, {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1},
        {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4},
        {0x26EA, 0x26EA}, {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD},
        {0x2705, 0x2705}, {0x270A, 0x270B}, {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E},
        {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797}, {0x27B0, 0x27B0}, {0x27BF, 0x27BF},
        {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55}};
    for (const auto &[from, to] : ranges)
        if (c >= from && c <= to)
            return true;
    return false;
}

QString hex(char32_t c) { return QString::number(c, 16); }

} // namespace

EmojiText::EmojiText(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder)
{
    QSet<QString> keys;
    const QStringList files = QDir(folder).entryList({QStringLiteral("*.webp")}, QDir::Files);
    for (const QString &file : files)
        keys.insert(file.chopped(5));
    setKeys(keys);
}

void EmojiText::setKeys(const QSet<QString> &keys)
{
    m_keys = keys;
    m_longest = 0;
    for (const QString &key : keys)
        m_longest = std::max(m_longest, int(key.count(QLatin1Char('-'))) + 1);
}

QString EmojiText::keyOf(const QString &emoji)
{
    QStringList points;
    for (const uint c : emoji.toUcs4())
        if (c != variationSelector)
            points.append(hex(c));
    return points.join(QLatin1Char('-'));
}

QList<EmojiText::Part> EmojiText::split(const QString &text) const
{
    QList<Part> parts;
    const QList<uint> points = text.toUcs4();
    QList<uint> plain;
    const auto flush = [&] {
        if (!plain.isEmpty())
            parts.append({QString::fromUcs4(reinterpret_cast<const char32_t *>(plain.constData()), plain.size()), {}});
        plain.clear();
    };
    qsizetype i = 0;
    while (i < points.size()) {
        // The longest sequence starting here that has an image.
        qsizetype end = -1;
        QString found;
        QString key;
        int length = 0;
        bool selector = false;
        for (qsizetype j = i; j < points.size() && length <= m_longest; ++j) {
            const char32_t c = points[j];
            if (c == variationSelector) {
                if (j == i)
                    break;
                selector = true;
            } else {
                key += (key.isEmpty() ? QString() : QStringLiteral("-")) + hex(c);
                ++length;
            }
            if (m_keys.contains(key) && (length > 1 || selector || presentsAsEmoji(points[i])))
                end = j + 1, found = key;
        }
        // A selector right after the match belongs to it.
        if (end > 0 && end < points.size() && points[end] == variationSelector)
            ++end;
        if (end < 0) {
            plain.append(points[i++]);
            continue;
        }
        flush();
        parts.append({QString::fromUcs4(reinterpret_cast<const char32_t *>(points.constData() + i), end - i), found});
        i = end;
    }
    flush();
    return parts;
}

QString EmojiText::styled(const QString &escaped, int size) const
{
    QString out;
    const QString image = QStringLiteral("<img src=\"%1\" width=\"%2\" height=\"%2\" align=\"middle\">");
    for (const Part &part : split(escaped))
        out += part.key.isEmpty()
                   ? part.text
                   : image.arg(QUrl::fromLocalFile(m_folder + QLatin1Char('/') + part.key + QStringLiteral(".webp"))
                                   .toString(QUrl::FullyEncoded),
                               QString::number(size));
    return out;
}

QString EmojiText::rich(const QString &text, int size) const
{
    QString escaped = text.toHtmlEscaped();
    escaped.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return styled(escaped, size);
}

QUrl EmojiText::image(const QString &emoji) const
{
    const QString key = keyOf(emoji);
    if (!m_keys.contains(key))
        return {};
    return QUrl::fromLocalFile(m_folder + QLatin1Char('/') + key + QStringLiteral(".webp"));
}

} // namespace katsodi
