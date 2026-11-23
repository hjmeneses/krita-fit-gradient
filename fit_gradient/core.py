"""Núcleo del degradado ajustado. Solo usa Qt (nada de Krita) para poder probarlo por separado.

Idea, como el relleno "Fit" de Deluxe Paint: la forma se recorre en líneas paralelas al ángulo
del degradado y cada línea recorre el degradado completo de orilla a orilla, así que el
degradado se deforma siguiendo el contorno en vez de verse recortado.

Cómo se hace rápido sin numpy: se gira la máscara para que las líneas queden horizontales,
se buscan los tramos de cada renglón con una expresión regular sobre los bytes de alfa, se
pinta cada tramo con un QLinearGradient (QPainter trabaja en C++) y se gira de regreso.
"""

import math
import re

from PyQt5.QtCore import QRectF
from PyQt5.QtGui import QBrush, QGradient, QImage, QLinearGradient, QPainter, QTransform

MODE_SPAN = "span"    # cada tramo de cada línea recorre el degradado completo (sigue la forma)
MODE_LINE = "line"    # cada línea completa, del primer al último pixel de la forma en esa línea
MODE_SHAPE = "shape"  # degradado recto ajustado a los extremos de toda la forma

_RUN = re.compile(rb"[^\x00]+")


def mask_from_bytes(data, width, height):
    """Máscara de cobertura (1 byte por pixel, 0..255) como QImage Alpha8 independiente."""
    img = QImage(bytes(data), width, height, width, QImage.Format_Alpha8)
    return img.copy()


def mask_from_bgra(data, width, height):
    """Máscara a partir del canal alfa de pixeles BGRA de 8 bits."""
    return mask_from_bytes(bytes(data)[3::4], width, height)


def _alpha_rows(img):
    """Bytes del canal alfa de cada renglón de una imagen ARGB32."""
    ptr = img.constBits()
    ptr.setsize(img.sizeInBytes())
    buf = bytes(ptr)
    stride = img.bytesPerLine()
    w = img.width()
    for y in range(img.height()):
        start = y * stride
        yield y, buf[start + 3:start + 4 * w:4]


def _spans(img, mode):
    """Tramos (renglón, x0, x1) de la máscara girada, según el modo."""
    rows = []
    for y, alpha in _alpha_rows(img):
        runs = [(m.start(), m.end() - 1) for m in _RUN.finditer(alpha)]
        if runs:
            rows.append((y, runs))
    if not rows:
        return []
    if mode == MODE_SPAN:
        return [(y, x0, x1) for y, runs in rows for x0, x1 in runs]
    if mode == MODE_LINE:
        return [(y, runs[0][0], runs[-1][1]) for y, runs in rows]
    # MODE_SHAPE: los mismos extremos para todos los renglones
    lo = min(runs[0][0] for _, runs in rows)
    hi = max(runs[-1][1] for _, runs in rows)
    return [(y, lo, hi) for y, _ in rows]


def render(mask, stops, angle, mode=MODE_SPAN, pad=2):
    """Pinta el degradado ajustado dentro de la máscara.

    mask  -- QImage Alpha8 con la cobertura de la forma (0 = fuera)
    stops -- lista [(posición 0..1, QColor)], como QGradient.setStops
    angle -- grados; 0 = de izquierda a derecha, 90 = de arriba a abajo
    mode  -- MODE_SPAN, MODE_LINE o MODE_SHAPE
    pad   -- pixeles que se extiende el color fuera de la forma antes de recortar, para que
             al girar de regreso las orillas no se mezclen con transparente

    Devuelve un QImage ARGB32 premultiplicado del tamaño de la máscara.
    """
    w, h = mask.width(), mask.height()
    rot = QTransform().rotate(-angle)
    bounds = rot.mapRect(QRectF(0, 0, w, h))
    margin = pad + 1
    cw = int(math.ceil(bounds.width())) + 2 * margin
    ch = int(math.ceil(bounds.height())) + 2 * margin
    # máscara -> lienzo girado (en Qt, a * b aplica primero a y luego b)
    to_canvas = rot * QTransform.fromTranslate(-bounds.x() + margin, -bounds.y() + margin)

    turned = QImage(cw, ch, QImage.Format_ARGB32_Premultiplied)
    turned.fill(0)
    p = QPainter(turned)
    p.setTransform(to_canvas)
    p.drawImage(0, 0, mask)
    p.end()

    colored = QImage(cw, ch, QImage.Format_ARGB32_Premultiplied)
    colored.fill(0)
    p = QPainter(colored)
    for y, x0, x1 in _spans(turned, mode):
        grad = QLinearGradient(x0, 0.0, x1 + 1.0, 0.0)
        grad.setStops(stops)
        grad.setSpread(QGradient.PadSpread)
        p.fillRect(QRectF(x0 - pad, y, x1 - x0 + 1 + 2 * pad, 1), QBrush(grad))
    # Extiende el color hacia arriba y abajo, por debajo de lo ya pintado
    p.setCompositionMode(QPainter.CompositionMode_DestinationOver)
    for _ in range(pad):
        src = colored.copy()
        p.drawImage(0, -1, src)
        p.drawImage(0, 1, src)
    p.end()

    out = QImage(w, h, QImage.Format_ARGB32_Premultiplied)
    out.fill(0)
    p = QPainter(out)
    p.setRenderHint(QPainter.SmoothPixmapTransform)
    back, _ = to_canvas.inverted()
    p.setTransform(back)
    p.drawImage(0, 0, colored)
    p.resetTransform()
    p.setCompositionMode(QPainter.CompositionMode_DestinationIn)
    p.drawImage(0, 0, mask)   # alfa final = alfa del degradado x cobertura de la forma
    p.end()
    return out


def to_bgra_bytes(img):
    """QImage -> bytes BGRA de 8 bits sin premultiplicar (lo que espera Krita en RGBA/U8)."""
    img = img.convertToFormat(QImage.Format_ARGB32)
    ptr = img.constBits()
    ptr.setsize(img.sizeInBytes())
    return bytes(ptr)


def reversed_stops(stops):
    return [(1.0 - pos, color) for pos, color in reversed(stops)]


def two_color_stops(start, end):
    return [(0.0, start), (1.0, end)]

