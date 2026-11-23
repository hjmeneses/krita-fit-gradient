"""Degradado ajustado: plugin de Krita que rellena con un degradado que sigue la forma."""

try:
    from krita import Krita
except ImportError:   # fuera de Krita (pruebas del núcleo)
    Krita = None

if Krita is not None:
    from .extension import FitGradientExtension

    Krita.instance().addExtension(FitGradientExtension(Krita.instance()))
