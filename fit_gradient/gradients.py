"""Convierte un degradado de Krita (.svg de paradas o .ggr de GIMP) en paradas para Qt.

Las paradas que en Krita son "color de frente" o "color de fondo" se resuelven con los
colores actuales. Si el archivo no se puede leer, se regresa None y se usa frente -> fondo.
"""

import xml.etree.ElementTree as ET

from PyQt5.QtGui import QColor


def _clamp01(v):
    return max(0.0, min(1.0, v))


def _offset(text):
    text = (text or "0").strip()
    if text.endswith("%"):
        return _clamp01(float(text[:-1]) / 100.0)
    return _clamp01(float(text))


def _local(tag):
    return tag.rsplit("}", 1)[-1]


def _svg_stops(data, fg, bg):
    root = ET.fromstring(data)
    grad = next((el for el in root.iter() if _local(el.tag) in ("linearGradient", "radialGradient")), None)
    if grad is None:
        return None
    stops = []
    for el in grad:
        if _local(el.tag) != "stop":
            continue
        attrs = {_local(k): v for k, v in el.attrib.items()}
        for part in attrs.get("style", "").split(";"):
            if ":" in part:
                k, v = part.split(":", 1)
                attrs[k.strip()] = v.strip()
        kind = attrs.get("stop-type", "").lower()
        if "fore" in kind:
            color = QColor(fg)
        elif "back" in kind:
            color = QColor(bg)
        else:
            color = QColor(attrs.get("stop-color", "#000000"))
        color.setAlphaF(_clamp01(float(attrs.get("stop-opacity", "1"))) * color.alphaF())
        stops.append((_offset(attrs.get("offset")), color))
    return sorted(stops, key=lambda s: s[0]) or None


def _ggr_color(values, kind, fg, bg):
    # tipos de color de GIMP: 0 fijo, 1 frente, 2 frente transparente, 3 fondo, 4 fondo transparente
    if kind in (1, 2):
        c = QColor(fg)
    elif kind in (3, 4):
        c = QColor(bg)
    else:
        c = QColor.fromRgbF(*(_clamp01(v) for v in values))
    if kind in (2, 4):
        c.setAlpha(0)
    return c


def _ggr_stops(text, fg, bg):
    lines = [ln.strip() for ln in text.splitlines() if ln.strip()]
    if not lines or not lines[0].startswith("GIMP Gradient"):
        return None
    i = 1
    if lines[i].startswith("Name:"):
        i += 1
    count = int(lines[i])
    stops = []
    for ln in lines[i + 1:i + 1 + count]:
        nums = ln.split()
        left, mid, right = (float(x) for x in nums[0:3])
        c0 = [float(x) for x in nums[3:7]]
        c1 = [float(x) for x in nums[7:11]]
        k0 = int(nums[13]) if len(nums) > 13 else 0
        k1 = int(nums[14]) if len(nums) > 14 else 0
        a = _ggr_color(c0, k0, fg, bg)
        b = _ggr_color(c1, k1, fg, bg)
        # El punto medio se aproxima con el promedio de los dos colores (mezcla lineal)
        m = QColor.fromRgbF((a.redF() + b.redF()) / 2, (a.greenF() + b.greenF()) / 2,
                            (a.blueF() + b.blueF()) / 2, (a.alphaF() + b.alphaF()) / 2)
        stops += [(_clamp01(left), a), (_clamp01(mid), m), (_clamp01(right), b)]
    return stops or None


def stops_from_resource(filename, data, fg, bg):
    """Paradas [(pos, QColor)] del archivo de degradado, o None si no se pudo leer."""
    try:
        raw = bytes(data)
        name = (filename or "").lower()
        if name.endswith(".ggr") or raw.lstrip().startswith(b"GIMP Gradient"):
            return _ggr_stops(raw.decode("utf-8", "replace"), fg, bg)
        if name.endswith(".svg") or b"<svg" in raw[:512]:
            return _svg_stops(raw, fg, bg)
    except (ValueError, IndexError, ET.ParseError):
        return None
    return None
