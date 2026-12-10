#pragma once
#include <QColor>
#include <QImage>
#include <QRectF>
#include <QString>
#include <array>
#include <optional>

namespace katsodi::picture {

/**
 * What a shared screen's frames look like, read from a small copy of the
 * picture, the same rules as the website (src/lib/screen-picture.ts): where
 * the picture really is inside the frame (a phone that sends sideways frames
 * while held upright puts black bars around its screen), and the colours at
 * its left, middle and right for the stage's ambient light.
 *
 * A crop is a part of the frame as fractions of its width and height.
 */
inline const QRectF full{0, 0, 1, 1};
/** Samples in a row with the same bars before the picture is cut to them. */
inline constexpr int steadySamples = 3;

struct Reading
{
    /** The picture's box in sample pixels; empty when the frame is all dark. */
    QRect box;
    /** Average colours of the picture's left, middle and right thirds. */
    std::array<QColor, 3> colors;
};

/** Reads one sample (any format; converted to RGB32 inside). */
Reading read(const QImage &sample);

/**
 * The part of the frame to show for one reading, or nothing for an all-dark
 * frame: bars are cut only when they are even on both sides and wide enough.
 */
std::optional<QRectF> barsCrop(const Reading &reading, QSize sample);

/**
 * Keeps the shown part steady: a cut is taken after steadySamples readings
 * agree; picture inside the cut-off bars brings the whole frame back at
 * once; an all-dark frame changes nothing.
 */
class CropTracker
{
public:
    QRectF current() const { return m_shown; }
    QRectF push(const std::optional<QRectF> &next);
    void reset();

private:
    QRectF m_shown = full;
    std::optional<QRectF> m_candidate;
    int m_count = 0;
};

/** "phone" (named so by the app, or upright) or "monitor". */
QString device(const QString &trackName, qreal aspect);

/** A glow colour: a little brighter and calmer than the average, so dark scenes still glow. */
QColor ambient(const QColor &average);

} // namespace katsodi::picture
