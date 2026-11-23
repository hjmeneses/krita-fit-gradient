// Hoja de prueba del núcleo C++ sin Krita: core_preview salida.png
#include "FitGradientCore.h"

#include <QElapsedTimer>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <cstdio>

static const int S = 240;

static QImage shapeMask(bool drop)
{
    QImage img(S, S, QImage::Format_Grayscale8);
    img.fill(0);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    QPainterPath path;
    if (drop) {
        path.moveTo(120, 20);
        path.cubicTo(200, 110, 215, 150, 190, 190);
        path.cubicTo(160, 235, 80, 235, 50, 190);
        path.cubicTo(25, 150, 40, 110, 120, 20);
        QPainterPath hole;
        hole.addEllipse(QPointF(120, 165), 28, 28);
        path = path.subtracted(hole);
    } else {
        QFont f("Arial Black", 120);
        f.setBold(true);
        path.addText(18, 190, f, "S");
    }
    p.drawPath(path);
    return img;
}

static QRgb colorAt(float t)
{
    const QColor a("#1e3a8a"), b("#f472b6"), c("#fde047");
    auto mix = [](const QColor& x, const QColor& y, float k) {
        return qRgb(x.red() + (y.red() - x.red()) * k, x.green() + (y.green() - x.green()) * k,
            x.blue() + (y.blue() - x.blue()) * k);
    };
    return t < 0.5f ? mix(a, b, t * 2) : mix(b, c, t * 2 - 1);
}

static QImage render(const QImage& mask, double angle, FitGradient::Mode mode, qint64 *ms)
{
    QVector<quint8> m(S * S);
    for (int y = 0; y < S; ++y) {
        memcpy(m.data() + y * S, mask.constScanLine(y), S);
    }
    QElapsedTimer timer;
    timer.start();
    const QVector<float> t = FitGradient::computeT(m.constData(), S, S, angle, mode);
    *ms = timer.elapsed();
    QImage out(S, S, QImage::Format_ARGB32);
    for (int y = 0; y < S; ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < S; ++x) {
            const int k = y * S + x;
            row[x] = t[k] < 0 ? 0 : (colorAt(t[k]) & 0xFFFFFF) | (uint(m[k]) << 24);
        }
    }
    return out;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    struct Case
    {
        bool drop;
        FitGradient::Mode mode;
        double angle;
    };
    const Case cases[] = { { true, FitGradient::Mode::Span, 0 }, { true, FitGradient::Mode::Span, 90 },
        { true, FitGradient::Mode::Span, 35 }, { true, FitGradient::Mode::Line, 35 },
        { true, FitGradient::Mode::Shape, 35 }, { false, FitGradient::Mode::Span, 0 },
        { false, FitGradient::Mode::Span, 60 } };
    const int n = int(sizeof(cases) / sizeof(cases[0]));
    QImage sheet((S + 10) * n + 10, S + 20, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(QColor("#2b2b2b"));
    QPainter p(&sheet);
    for (int i = 0; i < n; ++i) {
        qint64 ms = 0;
        p.drawImage(10 + i * (S + 10), 10, render(shapeMask(cases[i].drop), cases[i].angle, cases[i].mode, &ms));
        std::printf("%s modo %d %3.0f grados %lld ms\n", cases[i].drop ? "gota" : "S   ", int(cases[i].mode),
            cases[i].angle, ms);
    }
    p.end();
    sheet.save(argc > 1 ? argv[1] : "core_preview.png");

    // tiempo en una imagen grande
    const int W = 3000, H = 2000;
    QImage big(W, H, QImage::Format_Grayscale8);
    big.fill(0);
    QPainter bp(&big);
    bp.setRenderHint(QPainter::Antialiasing);
    bp.setPen(Qt::NoPen);
    bp.setBrush(Qt::white);
    bp.drawEllipse(QRectF(100, 100, 2800, 1800));
    bp.end();
    QVector<quint8> m(W * H);
    for (int y = 0; y < H; ++y) {
        memcpy(m.data() + size_t(y) * W, big.constScanLine(y), W);
    }
    QElapsedTimer timer;
    timer.start();
    FitGradient::computeT(m.constData(), W, H, 30, FitGradient::Mode::Span);
    std::printf("3000x2000 a 30 grados: %lld ms\n", timer.elapsed());
    return 0;
}
