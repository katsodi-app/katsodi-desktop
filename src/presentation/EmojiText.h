#pragma once
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUrl>

namespace katsodi {

/**
 * Emoji drawn with the Apple artwork the website ships (web/public/emoji/apple,
 * copied to artwork/emoji next to the app), so flags and new emoji look the
 * same on Windows and every Linux desktop. Images are named by code points in
 * hex joined by "-", without U+FE0F.
 */
class EmojiText : public QObject {
    Q_OBJECT
public:
    explicit EmojiText(const QString &folder, QObject *parent = nullptr);

    struct Part {
        QString text;
        QString key; ///< Image name for an emoji, empty for plain text.
        bool operator==(const Part &other) const = default;
    };

    /** The image name for an emoji sequence. */
    static QString keyOf(const QString &emoji);
    /** Text cut into plain runs and emoji that have an image, in order. */
    QList<Part> split(const QString &text) const;

    /**
     * Styled text (already escaped by the caller) with every emoji replaced
     * by an inline image of the given pixel size.
     */
    Q_INVOKABLE QString styled(const QString &escaped, int size) const;
    /** Plain text escaped for StyledText, with emoji images. */
    Q_INVOKABLE QString rich(const QString &text, int size) const;
    /** The image of one emoji, or an empty URL without one. */
    Q_INVOKABLE QUrl image(const QString &emoji) const;

    /** For tests: the images known, as their names. */
    void setKeys(const QSet<QString> &keys);

private:
    QString m_folder;
    QSet<QString> m_keys;
    int m_longest = 0;
};

} // namespace katsodi
