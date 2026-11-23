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

static QImage shapeMask(int kind)
{
    QImage img(S, S, QImage::Format_Grayscale8);
    img.fill(0);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    QPainterPath path;
    if (kind == 2) {
        path.addEllipse(QPointF(120, 120), 100, 100);
    } else if (kind == 1) {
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

static QImage render(const QImage& mask, double angle, FitGradient::Mode mode, QPointF center, FitGradient::Falloff falloff, qint64 *ms)
{
    QVector<quint8> m(S * S);
    for (int y = 0; y < S; ++y) {
        memcpy(m.data() + y * S, mask.constScanLine(y), S);
    }
    QElapsedTimer timer;
    timer.start();
    QVector<float> t = center.x() > -1000
        ? FitGradient::computeRadialT(m.constData(), S, S, center.x(), center.y())
        : FitGradient::computeT(m.constData(), S, S, angle, mode);
    FitGradient::applyFalloff(t, falloff);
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
        int kind; // 0 = S, 1 = gota, 2 = círculo
        FitGradient::Mode mode;
        double angle;
        QPointF center = QPointF(-9999, 0); // radial si es válido
        FitGradient::Falloff falloff = FitGradient::Falloff::Linear;
    };
    const Case cases[] = { { 1, FitGradient::Mode::Span, 0 }, { 1, FitGradient::Mode::Span, 90 },
        { 1, FitGradient::Mode::Span, 35 }, { 1, FitGradient::Mode::Line, 35 },
        { 1, FitGradient::Mode::Shape, 35 }, { 0, FitGradient::Mode::Span, 0 },
        { 0, FitGradient::Mode::Span, 60 }, { 2, FitGradient::Mode::Span, 0, QPointF(85, 80) },
        { 1, FitGradient::Mode::Span, 0, QPointF(150, 120) }, { 2, FitGradient::Mode::Span, 0, QPointF(10, 10) },
        { 2, FitGradient::Mode::Span, 0, QPointF(85, 80), FitGradient::Falloff::Sphere },
        { 2, FitGradient::Mode::Span, 0, QPointF(85, 80), FitGradient::Falloff::Fast },
        { 1, FitGradient::Mode::Span, 35, QPointF(-9999, 0), FitGradient::Falloff::Smooth } };
    const int n = int(sizeof(cases) / sizeof(cases[0]));
    QImage sheet((S + 10) * n + 10, S + 20, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(QColor("#2b2b2b"));
    QPainter p(&sheet);
    for (int i = 0; i < n; ++i) {
        qint64 ms = 0;
        p.drawImage(10 + i * (S + 10), 10, render(shapeMask(cases[i].kind), cases[i].angle, cases[i].mode, cases[i].center, cases[i].falloff, &ms));
        std::printf("%s modo %d %3.0f grados %lld ms\n", cases[i].center.x() > -1000 ? "radial" : (cases[i].kind ? "gota" : "S   "), int(cases[i].mode),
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
    timer.restart();
    FitGradient::computeRadialT(m.constData(), W, H, 1000, 700);
    std::printf("3000x2000 radial: %lld ms\n", timer.elapsed());
    return 0;
}
