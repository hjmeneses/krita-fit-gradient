#include "FitGradientCore.h"

#include <QtMath>
#include <algorithm>
#include <cmath>

namespace FitGradient
{
namespace
{

constexpr int kMargin = 3;
constexpr int kPad = 2;         // celdas que se extiende cada tramo, para interpolar en la orilla
constexpr int kInside = 32;     // cobertura mínima (de 255) para que una celda cuente como forma
constexpr float kEmpty = -1.0f;

float sampleMask(const quint8 *mask, int w, int h, double x, double y)
{
    // bilineal; fuera de la imagen vale 0
    const int x0 = int(std::floor(x));
    const int y0 = int(std::floor(y));
    const double fx = x - x0;
    const double fy = y - y0;
    auto at = [&](int xx, int yy) -> double {
        if (xx < 0 || yy < 0 || xx >= w || yy >= h) {
            return 0.0;
        }
        return mask[size_t(yy) * w + xx];
    };
    const double top = at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx;
    const double bottom = at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx;
    return float(top * (1 - fy) + bottom * fy);
}

QVector<float> shapeT(const quint8 *mask, int w, int h, double c, double s)
{
    double umin = 1e300;
    double umax = -1e300;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (mask[size_t(y) * w + x]) {
                const double u = (x + 0.5) * c + (y + 0.5) * s;
                umin = std::min(umin, u - 0.5);
                umax = std::max(umax, u + 0.5);
            }
        }
    }
    QVector<float> out(w * h, kEmpty);
    const double len = std::max(umax - umin, 1e-6);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t k = size_t(y) * w + x;
            if (mask[k]) {
                const double u = (x + 0.5) * c + (y + 0.5) * s;
                out[k] = float(qBound(0.0, (u - umin) / len, 1.0));
            }
        }
    }
    return out;
}

} // namespace

QVector<float> computeT(const quint8 *mask, int w, int h, double angleDeg, Mode mode)
{
    if (w <= 0 || h <= 0) {
        return {};
    }
    const double a = qDegreesToRadians(angleDeg);
    const double c = std::cos(a);
    const double s = std::sin(a);

    if (mode == Mode::Shape) {
        return shapeT(mask, w, h, c, s);
    }

    // Rejilla girada: u corre en la dirección del degradado, v es perpendicular.
    double umin = 1e300, umax = -1e300, vmin = 1e300, vmax = -1e300;
    for (const auto& p : { std::pair<double, double>{ 0, 0 }, { double(w), 0 }, { 0, double(h) },
             { double(w), double(h) } }) {
        const double u = p.first * c + p.second * s;
        const double v = -p.first * s + p.second * c;
        umin = std::min(umin, u);
        umax = std::max(umax, u);
        vmin = std::min(vmin, v);
        vmax = std::max(vmax, v);
    }
    const int u0 = int(std::floor(umin)) - kMargin;
    const int v0 = int(std::floor(vmin)) - kMargin;
    const int gw = int(std::ceil(umax)) - u0 + kMargin;
    const int gh = int(std::ceil(vmax)) - v0 + kMargin;

    QVector<float> grid(gw * gh, kEmpty);
    QVector<quint8> inside(gw);

    for (int j = 0; j < gh; ++j) {
        const double v = v0 + j + 0.5;
        int first = -1, last = -1;
        for (int i = 0; i < gw; ++i) {
            const double u = u0 + i + 0.5;
            const double px = u * c - v * s;
            const double py = u * s + v * c;
            inside[i] = sampleMask(mask, w, h, px - 0.5, py - 0.5) >= kInside;
            if (inside[i]) {
                if (first < 0) {
                    first = i;
                }
                last = i;
            }
        }
        if (first < 0) {
            continue;
        }
        float *row = grid.data() + size_t(j) * gw;
        QVector<std::pair<int, int>> runs;
        if (mode == Mode::Line) {
            runs.append({ first, last });
        } else {
            for (int i = first; i <= last;) {
                if (!inside[i]) {
                    ++i;
                    continue;
                }
                int e = i;
                while (e + 1 <= last && inside[e + 1]) {
                    ++e;
                }
                runs.append({ i, e });
                i = e + 1;
            }
        }
        for (const auto& r : runs) {
            const float len = float(r.second - r.first + 1);
            for (int i = r.first; i <= r.second; ++i) {
                row[i] = (i - r.first + 0.5f) / len;
            }
        }
        // extiende cada tramo unas celdas con su valor de orilla, para que la interpolación
        // de regreso no mezcle celdas vacías
        for (const auto& r : runs) {
            for (int d = 1; d <= kPad; ++d) {
                if (r.first - d >= 0 && row[r.first - d] == kEmpty) {
                    row[r.first - d] = row[r.first];
                }
                if (r.second + d < gw && row[r.second + d] == kEmpty) {
                    row[r.second + d] = row[r.second];
                }
            }
        }
    }

    // relleno vertical de las celdas vacías junto a filas con datos
    for (int pass = 0; pass < kPad; ++pass) {
        QVector<float> prev = grid;
        for (int j = 0; j < gh; ++j) {
            for (int i = 0; i < gw; ++i) {
                const size_t k = size_t(j) * gw + i;
                if (prev[k] != kEmpty) {
                    continue;
                }
                if (j > 0 && prev[k - gw] != kEmpty) {
                    grid[k] = prev[k - gw];
                } else if (j + 1 < gh && prev[k + gw] != kEmpty) {
                    grid[k] = prev[k + gw];
                }
            }
        }
    }

    // De regreso a la imagen: interpolación bilineal solo entre celdas con valor
    QVector<float> out(w * h, kEmpty);
    QVector<float> fallback;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t k = size_t(y) * w + x;
            if (!mask[k]) {
                continue;
            }
            const double px = x + 0.5;
            const double py = y + 0.5;
            const double gx = (px * c + py * s) - u0 - 0.5;
            const double gy = (-px * s + py * c) - v0 - 0.5;
            const int i0 = int(std::floor(gx));
            const int j0 = int(std::floor(gy));
            const double fx = gx - i0;
            const double fy = gy - j0;
            double sum = 0, wsum = 0;
            for (int dj = 0; dj <= 1; ++dj) {
                for (int di = 0; di <= 1; ++di) {
                    const int i = i0 + di;
                    const int j = j0 + dj;
                    if (i < 0 || j < 0 || i >= gw || j >= gh) {
                        continue;
                    }
                    const float t = grid[size_t(j) * gw + i];
                    if (t == kEmpty) {
                        continue;
                    }
                    const double wt = (di ? fx : 1 - fx) * (dj ? fy : 1 - fy) + 1e-9;
                    sum += t * wt;
                    wsum += wt;
                }
            }
            if (wsum > 0) {
                out[k] = float(qBound(0.0, sum / wsum, 1.0));
            } else {
                // pixel casi transparente fuera de la rejilla: degradado recto de respaldo
                if (fallback.isEmpty()) {
                    fallback = shapeT(mask, w, h, c, s);
                }
                out[k] = fallback[k];
            }
        }
    }
    return out;
}

} // namespace FitGradient
