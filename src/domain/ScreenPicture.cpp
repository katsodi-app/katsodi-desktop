#include "ScreenPicture.h"

#include <QtMath>
#include <algorithm>

namespace katsodi::picture {

namespace {
/** A pixel this dark (every channel) is a bar, not picture: video coding keeps true black near 0. */
constexpr int barLevel = 10;
/** Bars thinner than this part of a side are left in place. */
constexpr qreal minBar = 0.04;
/** The two bars of a pair may differ by this much (sampling and coding). */
constexpr qreal symmetry = 0.03;

bool close(const QRectF &a, const QRectF &b)
{
    return qAbs(a.x() - b.x()) <= symmetry && qAbs(a.y() - b.y()) <= symmetry
        && qAbs(a.width() - b.width()) <= symmetry && qAbs(a.height() - b.height()) <= symmetry;
}
} // namespace

Reading read(const QImage &sample)
{
    const QImage image = sample.convertToFormat(QImage::Format_RGB32);
    const int width = image.width(), height = image.height();
    int left = width, right = -1, top = height, bottom = -1;
    for (int y = 0; y < height; ++y) {
        const auto *row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < width; ++x) {
            const QRgb p = row[x];
            if (qRed(p) > barLevel || qGreen(p) > barLevel || qBlue(p) > barLevel) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    Reading reading;
    if (right < 0)
        return reading;
    reading.box = QRect(QPoint(left, top), QPoint(right, bottom));
    const int span = reading.box.width();
    for (int part = 0; part < 3; ++part) {
        const int from = left + span * part / 3;
        const int to = std::max(from + 1, left + span * (part + 1) / 3);
        qint64 r = 0, g = 0, b = 0, n = 0;
        for (int y = top; y <= bottom; ++y) {
            const auto *row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = from; x < to; ++x) {
                r += qRed(row[x]);
                g += qGreen(row[x]);
                b += qBlue(row[x]);
                ++n;
            }
        }
        reading.colors[size_t(part)] = n ? QColor(int(qRound(double(r) / double(n))), int(qRound(double(g) / double(n))),
                                                  int(qRound(double(b) / double(n))))
                                         : QColor(0, 0, 0);
    }
    return reading;
}

std::optional<QRectF> barsCrop(const Reading &reading, QSize sample)
{
    if (reading.box.isEmpty() || sample.isEmpty())
        return std::nullopt;
    const qreal width = sample.width(), height = sample.height();
    // Half a sample pixel inside the picture: the sample's edge pixel is
    // part bar, and a sliver of bar would show as a dark line.
    const qreal leftBar = (reading.box.left() + 0.5) / width;
    const qreal rightBar = (width - reading.box.right() - 0.5) / width;
    const qreal topBar = (reading.box.top() + 0.5) / height;
    const qreal bottomBar = (height - reading.box.bottom() - 0.5) / height;
    const bool sides = std::min(leftBar, rightBar) >= minBar && qAbs(leftBar - rightBar) <= symmetry;
    const bool ends = std::min(topBar, bottomBar) >= minBar && qAbs(topBar - bottomBar) <= symmetry;
    if (!sides && !ends)
        return full;
    return QRectF(sides ? leftBar : 0, ends ? topBar : 0, sides ? 1 - leftBar - rightBar : 1,
                  ends ? 1 - topBar - bottomBar : 1);
}

QRectF CropTracker::push(const std::optional<QRectF> &next)
{
    if (!next)
        return m_shown;
    const QRectF n = *next;
    const bool widens = n.x() < m_shown.x() - symmetry || n.y() < m_shown.y() - symmetry
        || n.right() > m_shown.right() + symmetry || n.bottom() > m_shown.bottom() + symmetry;
    if (widens && close(n, full)) {
        reset();
        return m_shown;
    }
    if (close(n, m_shown)) {
        m_candidate.reset();
        m_count = 0;
        return m_shown;
    }
    if (m_candidate && close(n, *m_candidate)) {
        ++m_count;
    } else {
        m_candidate = n;
        m_count = 1;
    }
    if (m_count >= steadySamples || widens) {
        m_shown = n;
        m_candidate.reset();
        m_count = 0;
    }
    return m_shown;
}

void CropTracker::reset()
{
    m_shown = full;
    m_candidate.reset();
    m_count = 0;
}

QString device(const QString &trackName, qreal aspect)
{
    if (trackName == QLatin1String("demo-phone"))
        return QStringLiteral("phone");
    return aspect > 0 && aspect < 0.85 ? QStringLiteral("phone") : QStringLiteral("monitor");
}

QColor ambient(const QColor &average)
{
    const auto lift = [](int v) { return std::min(255, int(qRound(v * 0.85 + 28))); };
    return QColor(lift(average.red()), lift(average.green()), lift(average.blue()));
}

} // namespace katsodi::picture
