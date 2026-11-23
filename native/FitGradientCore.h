/*
 * Degradado ajustado: núcleo sin dependencias de Krita (solo Qt Core).
 *
 * Dada una máscara de cobertura (1 byte por pixel) y un ángulo, calcula para cada pixel
 * cubierto la posición t ∈ [0,1] dentro del degradado, de modo que cada línea en la
 * dirección del ángulo recorra el degradado completo de orilla a orilla.
 */
#ifndef FIT_GRADIENT_CORE_H_
#define FIT_GRADIENT_CORE_H_

#include <QVector>
#include <QtGlobal>

namespace FitGradient
{

enum class Mode
{
    Span = 0,  // cada tramo de cada línea, vuelve a empezar después de un hueco
    Line = 1,  // de la primera a la última orilla de la línea, ignora huecos
    Shape = 2, // un solo degradado recto ajustado a toda la forma
};

/**
 * mask: w*h bytes, fila por fila. Devuelve w*h valores t; -1 donde la máscara es 0.
 * angleDeg: 0 = izquierda → derecha, 90 = arriba → abajo (eje y hacia abajo).
 */
QVector<float> computeT(const quint8 *mask, int w, int h, double angleDeg, Mode mode);

/**
 * Radial ajustado: desde el punto (cx, cy) (coordenadas de la máscara, puede quedar fuera de
 * ella) cada rayo recorre el degradado completo, de t = 0 donde entra a la forma (el centro, si
 * está dentro) a t = 1 donde sale por última vez. Los huecos en el camino se ignoran.
 */
QVector<float> computeRadialT(const quint8 *mask, int w, int h, double cx, double cy);

/// Curva de caída: cómo avanza el degradado a lo largo de cada tramo o rayo.
enum class Falloff
{
    Linear = 0, // t
    Smooth = 1, // smoothstep
    Sphere = 2, // 1 - sqrt(1 - t²): perfil de una esfera, la caída se junta en la orilla
    Fast = 3,   // sqrt(t)
    Slow = 4,   // t²
};

/// Aplica la curva a todos los valores t >= 0 (los -1 de fuera de la forma se quedan).
void applyFalloff(QVector<float>& t, Falloff falloff);

} // namespace FitGradient

#endif // FIT_GRADIENT_CORE_H_
