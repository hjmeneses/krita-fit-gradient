"""Extensión de Krita: Herramientas > Scripts > Degradado ajustado…

Toma la forma de la selección (o, sin selección, los pixeles no transparentes de la capa
activa), la rellena con el degradado ajustado en una capa nueva encima de la activa y la
actualiza en vivo mientras cambias el ángulo o el modo. Aceptar deja la capa; Cancelar la quita.
"""

from krita import Extension, Krita
from PyQt5.QtCore import Qt, QTimer
from PyQt5.QtGui import QColor
from PyQt5.QtWidgets import (QCheckBox, QComboBox, QDial, QDialog, QDialogButtonBox, QFormLayout,
                             QHBoxLayout, QLabel, QMessageBox, QSpinBox, QVBoxLayout, QWidget)

from . import core
from .gradients import stops_from_resource

PLUGIN = "fit_gradient"
LAYER_NAME = "Degradado ajustado"

MODES = [
    (core.MODE_SPAN, "Cada tramo (sigue la forma)"),
    (core.MODE_LINE, "Línea completa (ignora huecos)"),
    (core.MODE_SHAPE, "Toda la forma (degradado recto)"),
]
SOURCES = [("fgbg", "Color de frente → color de fondo"), ("gradient", "Degradado activo")]


def _setting(key, default):
    return Krita.instance().readSetting(PLUGIN, key, str(default))


def _save(key, value):
    Krita.instance().writeSetting(PLUGIN, key, str(value))


def _load_native_tool():
    import ctypes
    import os
    import sys

    lib_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib")
    dll = os.path.join(lib_dir, "kritafitgradient.dll")
    if not sys.platform.startswith("win") or not os.path.exists(dll):
        return None
    try:
        library = ctypes.CDLL(dll)
        library.load_fit_gradient_tool()
        print("[FitGradient] herramienta nativa cargada", flush=True)
        return library
    except (OSError, AttributeError) as e:
        print("[FitGradient] no se pudo cargar la herramienta nativa: %s" % e, flush=True)
        return None


class Target:
    """La forma a rellenar: rectángulo en el documento y su máscara de cobertura."""

    def __init__(self, doc, node):
        self.doc = doc
        self.node = node
        sel = doc.selection()
        if sel is not None and sel.width() > 0 and sel.height() > 0:
            self.x, self.y, self.w, self.h = sel.x(), sel.y(), sel.width(), sel.height()
            self.mask = core.mask_from_bytes(sel.pixelData(self.x, self.y, self.w, self.h), self.w, self.h)
            self.source = "la selección"
        else:
            if node is None or node.colorModel() != "RGBA" or node.colorDepth() != "U8":
                raise ValueError("Sin selección, la capa activa tiene que ser RGBA de 8 bits. "
                                 "Haz una selección con la forma a rellenar.")
            r = node.bounds()
            if r.width() <= 0 or r.height() <= 0:
                raise ValueError("La capa activa está vacía. Dibuja una forma o haz una selección.")
            self.x, self.y, self.w, self.h = r.x(), r.y(), r.width(), r.height()
            self.mask = core.mask_from_bgra(node.pixelData(self.x, self.y, self.w, self.h), self.w, self.h)
            self.source = "los pixeles de la capa «%s»" % node.name()


class FitGradientDialog(QDialog):
    def __init__(self, parent, view, target):
        super().__init__(parent)
        self.view = view
        self.target = target
        self.layer = None
        self.setWindowTitle("Degradado ajustado")

        self.mode = QComboBox()
        for key, label in MODES:
            self.mode.addItem(label, key)
        keys = [m[0] for m in MODES]
        saved = _setting("mode", core.MODE_SPAN)
        self.mode.setCurrentIndex(keys.index(saved) if saved in keys else 0)

        self.angle = QSpinBox()
        self.angle.setRange(0, 359)
        self.angle.setWrapping(True)
        self.angle.setSuffix("°")
        self.dial = QDial()
        self.dial.setRange(0, 359)
        self.dial.setWrapping(True)
        self.dial.setNotchesVisible(True)
        self.dial.setFixedSize(64, 64)
        # QDial pone el 0 abajo y crece en sentido horario; se gira 90° para que el 0 quede a la
        # derecha y el número coincida con la dirección del degradado en pantalla
        self.dial.valueChanged.connect(lambda v: self.angle.setValue((v + 90) % 360))
        self.angle.valueChanged.connect(lambda v: self._sync_dial(v))
        self.angle.setValue(int(_setting("angle", 0)) % 360)
        self._sync_dial(self.angle.value())

        self.source = QComboBox()
        for key, label in SOURCES:
            self.source.addItem(label, key)
        self.source.setCurrentIndex(1 if _setting("source", "fgbg") == "gradient" else 0)
        self.invert = QCheckBox("Invertir")
        self.invert.setChecked(_setting("invert", "False") == "True")
        self.live = QCheckBox("Vista previa en vivo")
        self.live.setChecked(_setting("live", "True") == "True")

        angle_row = QWidget()
        h = QHBoxLayout(angle_row)
        h.setContentsMargins(0, 0, 0, 0)
        h.addWidget(self.dial)
        h.addWidget(self.angle)
        h.addWidget(QLabel("0° = izquierda → derecha\n90° = arriba → abajo"))

        form = QFormLayout()
        form.addRow("Modo", self.mode)
        form.addRow("Ángulo", angle_row)
        form.addRow("Colores", self.source)
        form.addRow("", self.invert)

        info = QLabel("Rellena %s en una capa nueva. Para el degradado de contorno (de la orilla al "
                      "centro) usa la herramienta Degradado de Krita con la forma «Con forma»." % target.source)
        info.setWordWrap(True)
        info.setStyleSheet("color: palette(mid);")

        buttons = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)

        lay = QVBoxLayout(self)
        lay.addLayout(form)
        lay.addWidget(self.live)
        lay.addWidget(info)
        lay.addWidget(buttons)

        # Las vistas previas se agrupan: se pinta 150 ms después del último cambio
        self.timer = QTimer(self)
        self.timer.setSingleShot(True)
        self.timer.setInterval(150)
        self.timer.timeout.connect(self.apply)
        for signal in (self.mode.currentIndexChanged, self.angle.valueChanged,
                       self.source.currentIndexChanged, self.invert.toggled):
            signal.connect(self._changed)
        self.live.toggled.connect(self._changed)
        if self.live.isChecked():
            self.timer.start()

    def _sync_dial(self, value):
        self.dial.blockSignals(True)
        self.dial.setValue((value - 90) % 360)
        self.dial.blockSignals(False)

    def _changed(self, *_):
        if self.live.isChecked():
            self.timer.start()

    def _stops(self):
        fg = self.view.foregroundColor().colorForCanvas(self.view.canvas())
        bg = self.view.backgroundColor().colorForCanvas(self.view.canvas())
        stops = None
        if self.source.currentData() == "gradient":
            res = self.view.currentGradient()
            if res is not None:
                stops = stops_from_resource(res.filename(), res.data(), fg, bg)
        if not stops:
            stops = core.two_color_stops(QColor(fg), QColor(bg))
        return core.reversed_stops(stops) if self.invert.isChecked() else stops

    def apply(self):
        t = self.target
        img = core.render(t.mask, self._stops(), self.angle.value(), self.mode.currentData())
        if self.layer is None:
            self.layer = t.doc.createNode(LAYER_NAME, "paintlayer")
            if self.layer.colorModel() != "RGBA" or self.layer.colorDepth() != "U8":
                self.layer.setColorSpace("RGBA", "U8", t.doc.colorProfile())
            parent = t.node.parentNode() if t.node is not None else t.doc.rootNode()
            parent.addChildNode(self.layer, t.node)
        self.layer.setPixelData(core.to_bgra_bytes(img), t.x, t.y, t.w, t.h)
        t.doc.refreshProjection()

    def accept(self):
        self.timer.stop()
        self.apply()
        _save("mode", self.mode.currentData())
        _save("angle", self.angle.value())
        _save("source", self.source.currentData())
        _save("invert", self.invert.isChecked())
        _save("live", self.live.isChecked())
        t = self.target
        t.doc.setActiveNode(self.layer)
        super().accept()

    def reject(self):
        self.timer.stop()
        if self.layer is not None:
            self.layer.remove()
            self.layer = None
            self.target.doc.refreshProjection()
        super().reject()


class FitGradientExtension(Extension):
    def __init__(self, parent):
        super().__init__(parent)
        self.dialog = None

    def setup(self):
        # Si está la DLL nativa (lib/kritafitgradient.dll), registra la herramienta en la caja de
        # herramientas. El diálogo de Herramientas → Scripts sigue disponible en ambos casos.
        self.native = _load_native_tool()

    def createActions(self, window):
        action = window.createAction(PLUGIN, "Degradado ajustado…", "tools/scripts")
        action.triggered.connect(self.show_dialog)

    def show_dialog(self):
        app = Krita.instance()
        window = app.activeWindow()
        view = window.activeView() if window else None
        doc = app.activeDocument()
        if view is None or doc is None:
            QMessageBox.information(None, "Degradado ajustado", "Abre un documento primero.")
            return
        try:
            target = Target(doc, doc.activeNode())
        except ValueError as e:
            QMessageBox.information(window.qwindow(), "Degradado ajustado", str(e))
            return
        self.dialog = FitGradientDialog(window.qwindow(), view, target)
        self.dialog.setAttribute(Qt.WA_DeleteOnClose)
        self.dialog.show()
