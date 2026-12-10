#include "domain/ScreenPicture.h"

#include <QPainter>
#include <QTest>

using namespace katsodi::picture;

/** A black frame with a coloured box. */
static QImage frame(QSize size, QRect box, QColor color = QColor(200, 100, 50))
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(Qt::black);
    QPainter(&image).fillRect(box, color);
    return image;
}

class TestPicture : public QObject
{
    Q_OBJECT
private slots:
    void phoneInSidewaysFrame()
    {
        const QImage image = frame({100, 50}, QRect(40, 0, 20, 50));
        const Reading reading = read(image);
        const auto crop = barsCrop(reading, image.size());
        QVERIFY(crop);
        QVERIFY(qAbs(crop->x() - 0.405) < 1e-9);
        QVERIFY(qAbs(crop->width() - 0.19) < 1e-9);
        QCOMPARE(crop->height(), 1.0);
        QCOMPARE(reading.colors[1], QColor(200, 100, 50));
    }
    void darkEdgeStays()
    {
        const QImage image = frame({100, 50}, QRect(30, 0, 70, 50));
        QCOMPARE(*barsCrop(read(image), image.size()), full);
    }
    void darkFrameChangesNothing()
    {
        const QImage image = frame({10, 10}, QRect());
        QVERIFY(!barsCrop(read(image), image.size()));
    }
    void steadyCutAndQuickWiden()
    {
        CropTracker tracker;
        const QRectF cut(0.4, 0, 0.2, 1);
        for (int i = 1; i < steadySamples; ++i)
            QCOMPARE(tracker.push(cut), full);
        QCOMPARE(tracker.push(cut), cut);
        QCOMPARE(tracker.push(std::nullopt), cut);
        QCOMPARE(tracker.push(full), full);
    }
    void devices()
    {
        QCOMPARE(device(QStringLiteral("demo-phone"), 2), QStringLiteral("phone"));
        QCOMPARE(device(QStringLiteral("demo"), 9.0 / 19.5), QStringLiteral("phone"));
        QCOMPARE(device(QStringLiteral("demo"), 16.0 / 9.0), QStringLiteral("monitor"));
        QCOMPARE(device({}, 0), QStringLiteral("monitor"));
    }
    void glow()
    {
        QCOMPARE(ambient(QColor(0, 0, 0)), QColor(28, 28, 28));
        QCOMPARE(ambient(QColor(255, 255, 255)), QColor(245, 245, 245));
    }
};

QTEST_GUILESS_MAIN(TestPicture)
#include "tst_picture.moc"
