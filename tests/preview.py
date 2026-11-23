"""Genera una hoja de prueba del degradado ajustado sin Krita: python tests/preview.py salida.png"""

import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

from PyQt5.QtCore import QPointF, QRectF, Qt
from PyQt5.QtGui import QColor, QFont, QGuiApplication, QImage, QPainter, QPainterPath

from fit_gradient import core

app = QGuiApplication(sys.argv[:1])
S = 240


def shape_mask(kind):
    img = QImage(S, S, QImage.Format_Alpha8)
    img.fill(0)
    p = QPainter(img)
    p.setRenderHint(QPainter.Antialiasing)
    p.setPen(Qt.NoPen)
    p.setBrush(Qt.black)
    if kind == "gota":
        path = QPainterPath()
        path.moveTo(120, 20)
        path.cubicTo(200, 110, 215, 150, 190, 190)
        path.cubicTo(160, 235, 80, 235, 50, 190)
        path.cubicTo(25, 150, 40, 110, 120, 20)
        hole = QPainterPath()
        hole.addEllipse(QPointF(120, 165), 28, 28)
        p.drawPath(path.subtracted(hole))
    else:
        f = QFont("Arial Black", 120)
        f.setBold(True)
        path = QPainterPath()
        path.addText(18, 190, f, "S")
        p.drawPath(path)
    p.end()
    return img


stops = [(0.0, QColor("#1e3a8a")), (0.5, QColor("#f472b6")), (1.0, QColor("#fde047"))]
rows = [("gota", core.MODE_SPAN, 0), ("gota", core.MODE_SPAN, 90), ("gota", core.MODE_SPAN, 35),
        ("gota", core.MODE_LINE, 35), ("gota", core.MODE_SHAPE, 35), ("S", core.MODE_SPAN, 0),
        ("S", core.MODE_SPAN, 60)]

sheet = QImage((S + 10) * len(rows) + 10, S + 20, QImage.Format_ARGB32_Premultiplied)
sheet.fill(QColor("#2b2b2b"))
p = QPainter(sheet)
for i, (kind, mode, angle) in enumerate(rows):
    t = time.perf_counter()
    out = core.render(shape_mask(kind), stops, angle, mode)
    ms = (time.perf_counter() - t) * 1000
    p.drawImage(10 + i * (S + 10), 10, out)
    print(f"{kind:5} {mode:5} {angle:3} grados  {ms:6.1f} ms")
p.end()
sheet.save(sys.argv[1])

# tiempo en una imagen grande
big = QImage(3000, 2000, QImage.Format_Alpha8)
big.fill(0)
bp = QPainter(big)
bp.setRenderHint(QPainter.Antialiasing)
bp.setBrush(Qt.black)
bp.setPen(Qt.NoPen)
bp.drawEllipse(QRectF(100, 100, 2800, 1800))
bp.end()
t = time.perf_counter()
core.render(big, stops, 30, core.MODE_SPAN)
print(f"3000x2000 a 30 grados: {(time.perf_counter() - t):.2f} s")
