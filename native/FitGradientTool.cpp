#include "FitGradientTool.h"

#include "FitGradientCore.h"

#include <QCheckBox>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <kcombobox.h>
#include <ksharedconfig.h>

#include <KoCanvasBase.h>
#include <KoColor.h>
#include <KoColorSpace.h>
#include <KoPointerEvent.h>
#include <KoViewConverter.h>
#include <resources/KoAbstractGradient.h>

#include <flake/kis_node_shape.h>
#include <kis_command_utils.h>
#include <kis_cursor.h>
#include <kis_default_bounds_base.h>
#include <kis_gradient_painter.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_painter.h>
#include <kis_pixel_selection.h>
#include <kis_processing_applicator.h>
#include <kis_resources_snapshot.h>
#include <kis_selection.h>

#include <windows.h>

namespace
{

constexpr int kLutSize = 1024;

/// La forma que se rellena: rectángulo y cobertura 0..255 por pixel.
struct ShapeMask
{
    QRect rect;
    QVector<quint8> alpha;
};

ShapeMask readShape(KisPaintDeviceSP device, KisSelectionSP selection)
{
    ShapeMask m;
    const QRect imageRect = device->defaultBounds()->bounds();
    if (selection) {
        m.rect = selection->selectedExactRect() & imageRect;
        if (m.rect.isEmpty()) {
            return m;
        }
        m.alpha.resize(m.rect.width() * m.rect.height());
        selection->projection()->readBytes(m.alpha.data(), m.rect);
    } else {
        m.rect = device->exactBounds() & imageRect;
        if (m.rect.isEmpty()) {
            return m;
        }
        const int n = m.rect.width() * m.rect.height();
        const KoColorSpace *cs = device->colorSpace();
        QVector<quint8> pixels(n * int(cs->pixelSize()));
        device->readBytes(pixels.data(), m.rect);
        m.alpha.resize(n);
        cs->copyOpacityU8(pixels.data(), m.alpha.data(), n);
    }
    return m;
}

/// Tabla de colores del degradado ya convertidos al espacio de color de la capa.
QVector<quint8> gradientLut(KoAbstractGradientSP gradient, const KoColorSpace *cs, bool reverse)
{
    const int ps = int(cs->pixelSize());
    QVector<quint8> lut(kLutSize * ps);
    KoColor color(cs);
    for (int i = 0; i < kLutSize; ++i) {
        qreal t = qreal(i) / (kLutSize - 1);
        if (reverse) {
            t = 1.0 - t;
        }
        gradient->colorAt(color, t);
        color.convertTo(cs);
        memcpy(lut.data() + i * ps, color.data(), ps);
    }
    return lut;
}

KUndo2Command *paintFit(KisResourcesSnapshotSP resources, double angle, int mode, bool reverse,
    QPointF center, int falloff)
{
    KisNodeSP node = resources->currentNode();
    KisPaintDeviceSP device = node->paintDevice();
    KoAbstractGradientSP gradient = resources->currentGradient();
    if (!device || !gradient) {
        return nullptr;
    }
    KisSelectionSP selection = resources->activeSelection();
    const ShapeMask shape = readShape(device, selection);
    if (shape.rect.isEmpty()) {
        return nullptr;
    }
    const int w = shape.rect.width();
    const int h = shape.rect.height();
    const KoColorSpace *cs = device->colorSpace();
    const int ps = int(cs->pixelSize());

    QVector<float> t = mode == KisToolFitGradient::ModeRadial
        ? FitGradient::computeRadialT(shape.alpha.constData(), w, h,
              center.x() - shape.rect.x(), center.y() - shape.rect.y())
        : FitGradient::computeT(
              shape.alpha.constData(), w, h, angle, static_cast<FitGradient::Mode>(mode));
    FitGradient::applyFalloff(t, static_cast<FitGradient::Falloff>(falloff));
    const QVector<quint8> lut = gradientLut(gradient, cs, reverse);

    const KoColor transparent = KoColor::createTransparent(cs);
    QVector<quint8> pixels(w * h * ps);
    for (int k = 0; k < w * h; ++k) {
        quint8 *dst = pixels.data() + size_t(k) * ps;
        if (t[k] < 0) {
            memcpy(dst, transparent.data(), ps);
            continue;
        }
        const int i = qBound(0, int(t[k] * (kLutSize - 1) + 0.5f), kLutSize - 1);
        memcpy(dst, lut.constData() + i * ps, ps);
    }
    if (!selection) {
        // sin selección la forma es la propia capa: su alfa recorta el degradado
        cs->applyAlphaU8Mask(pixels.data(), shape.alpha.constData(), w * h);
    }

    KisPaintDeviceSP fill = new KisPaintDevice(cs);
    fill->writeBytes(pixels.constData(), shape.rect);

    KisPainter painter(device, selection);
    resources->setupPainter(&painter);
    painter.beginTransaction();
    painter.bitBlt(shape.rect.topLeft(), fill, shape.rect);
    return painter.endAndTakeTransaction();
}

/*
 * KisGradientPainter::paintGradient cambió de firma entre 5.3 (último parámetro: bool de
 * dithering) y los encabezados 5.4 con los que se compila. Se resuelve en tiempo de ejecución
 * la versión 5.3 por su nombre exportado; en x64 una función miembro recibe `this` primero.
 */
using PaintGradient53 = bool (*)(KisGradientPainter *, const QPointF&, const QPointF&, int, double,
    bool, qint32, qint32, qint32, qint32, bool);

PaintGradient53 resolvePaintGradient()
{
    static const PaintGradient53 fn = []() -> PaintGradient53 {
        HMODULE image = GetModuleHandleW(L"libkritaimage.dll");
        if (!image) {
            return nullptr;
        }
        return reinterpret_cast<PaintGradient53>(GetProcAddress(image,
            "_ZN18KisGradientPainter13paintGradientERK7QPointFS2_NS_18enumGradientRepeatEdbiiiib"));
    }();
    return fn;
}

KUndo2Command *paintContour(KisResourcesSnapshotSP resources, QPointF start, QPointF end, bool reverse)
{
    KisNodeSP node = resources->currentNode();
    KisPaintDeviceSP device = node->paintDevice();
    if (!device) {
        return nullptr;
    }
    KisSelectionSP selection = resources->activeSelection();
    QRect rect;
    if (!selection) {
        // sin selección se usa la forma de la capa como selección temporal
        const ShapeMask shape = readShape(device, selection);
        if (shape.rect.width() < 3 || shape.rect.height() < 3) {
            return nullptr;
        }
        selection = new KisSelection();
        selection->pixelSelection()->writeBytes(shape.alpha.constData(), shape.rect);
        selection->updateProjection();
        rect = shape.rect;
    } else {
        rect = selection->selectedExactRect();
    }
    if (rect.width() < 3 || rect.height() < 3) {
        return nullptr;
    }

    const PaintGradient53 paintGradient = resolvePaintGradient();
    if (!paintGradient) {
        return nullptr;
    }
    KisGradientPainter painter(device, selection);
    resources->setupPainter(&painter);
    painter.beginTransaction();
    painter.setGradientShape(KisGradientPainter::GradientShapePolygonal);
    paintGradient(&painter, start, end, int(KisGradientPainter::GradientRepeatNone), 0.2, reverse,
        rect.x(), rect.y(), rect.width(), rect.height(), false);
    return painter.endAndTakeTransaction();
}

} // namespace

KisToolFitGradient::KisToolFitGradient(KoCanvasBase *canvas)
    : KisToolPaint(canvas, KisCursor::crossCursor())
{
    setObjectName("tool_fit_gradient");
}

KisToolFitGradient::~KisToolFitGradient() = default;

void KisToolFitGradient::activate(const QSet<KoShape *>& shapes)
{
    KisToolPaint::activate(shapes);
    m_configGroup = KSharedConfig::openConfig()->group(toolId());
}

double KisToolFitGradient::currentAngle() const
{
    const QPointF d = m_endPos - m_startPos;
    return qRadiansToDegrees(std::atan2(d.y(), d.x()));
}

void KisToolFitGradient::paint(QPainter& painter, const KoViewConverter& converter)
{
    if (mode() == KisTool::PAINT_MODE && m_mode == ModeRadial) {
        // cruz en el centro elegido
        const QPointF c = pixelToView(m_startPos);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        for (const auto& [color, width] : { std::pair<QColor, qreal>{ QColor(0, 0, 0, 160), 3 },
                 { Qt::white, 1.2 } }) {
            painter.setPen(QPen(color, width));
            painter.drawLine(c - QPointF(9, 0), c + QPointF(9, 0));
            painter.drawLine(c - QPointF(0, 9), c + QPointF(0, 9));
            painter.drawEllipse(c, 4, 4);
        }
        painter.restore();
    } else if (mode() == KisTool::PAINT_MODE && m_startPos != m_endPos) {
        const QPointF a = pixelToView(m_startPos);
        const QPointF b = pixelToView(m_endPos);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        QPen pen(QColor(0, 0, 0, 160), 3);
        painter.setPen(pen);
        painter.drawLine(a, b);
        pen.setColor(Qt::white);
        pen.setWidthF(1.2);
        painter.setPen(pen);
        painter.drawLine(a, b);
        // punta de flecha para que se lea la dirección del degradado
        const QLineF line(b, a);
        QLineF head1 = line;
        head1.setLength(12);
        head1.setAngle(line.angle() + 25);
        QLineF head2 = line;
        head2.setLength(12);
        head2.setAngle(line.angle() - 25);
        painter.drawLine(head1);
        painter.drawLine(head2);
        painter.drawText(b + QPointF(10, -10), QStringLiteral("%1°").arg(qRound(currentAngle())));
        painter.restore();
    }
    KisToolPaint::paint(painter, converter);
}

void KisToolFitGradient::updateGuideline()
{
    if (canvas()) {
        // margen amplio por la flecha y el texto del ángulo
        const QRectF bound = QRectF(m_startPos, m_endPos).normalized();
        const QRectF view = pixelToView(bound).adjusted(-20, -30, 70, 30);
        canvas()->updateCanvas(view);
    }
}

void KisToolFitGradient::beginPrimaryAction(KoPointerEvent *event)
{
    if (!nodeEditable()) {
        event->ignore();
        return;
    }
    setMode(KisTool::PAINT_MODE);
    m_startPos = convertToPixelCoordAndSnap(event, QPointF(), false);
    m_endPos = m_startPos;
}

void KisToolFitGradient::continuePrimaryAction(KoPointerEvent *event)
{
    updateGuideline();
    QPointF pos = convertToPixelCoordAndSnap(event, QPointF(), false);
    if (event->modifiers() & Qt::ShiftModifier) {
        // Shift: pasos de 15°
        const QPointF d = pos - m_startPos;
        const double len = std::hypot(d.x(), d.y());
        const double a = qDegreesToRadians(qRound(qRadiansToDegrees(std::atan2(d.y(), d.x())) / 15.0) * 15.0);
        pos = m_startPos + QPointF(std::cos(a), std::sin(a)) * len;
    }
    m_endPos = pos;
    updateGuideline();
}

void KisToolFitGradient::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
    CHECK_MODE_SANITY_OR_RETURN(KisTool::PAINT_MODE);
    setMode(KisTool::HOVER_MODE);
    updateGuideline();

    // en radial basta un clic (el centro); en los demás modos hace falta una dirección
    if (!currentNode() || (m_mode != ModeRadial && m_startPos == m_endPos)) {
        return;
    }
    KisImageSP image = this->image();
    KisResourcesSnapshotSP resources =
        new KisResourcesSnapshot(image, currentNode(), this->canvas()->resourceManager());
    if (!image || !resources->currentNode()->paintDevice()) {
        return;
    }

    KisProcessingApplicator applicator(image, resources->currentNode(), KisProcessingApplicator::NONE,
        KisImageSignalVector(), kundo2_i18n("Degradado ajustado"));

    const int mode = m_mode;
    const bool reverse = m_reverse;
    const int falloff = m_falloff;
    const double angle = currentAngle();
    const QPointF start = m_startPos;
    const QPointF end = m_endPos;
    applicator.applyCommand(new KisCommandUtils::LambdaCommand([=]() -> KUndo2Command * {
        if (mode == ModeContour) {
            return paintContour(resources, start, end, reverse);
        }
        return paintFit(resources, angle, mode, reverse, start, falloff);
    }));
    applicator.end();
}

QWidget *KisToolFitGradient::createOptionWidget()
{
    QWidget *widget = KisToolPaint::createOptionWidget();
    widget->setObjectName(toolId() + " option widget");

    QLabel *lbMode = new QLabel(i18n("Modo:"), widget);
    m_cmbMode = new KComboBox(widget);
    m_cmbMode->addItem(i18n("Cada tramo (sigue la forma)"));
    m_cmbMode->addItem(i18n("Línea completa (ignora huecos)"));
    m_cmbMode->addItem(i18n("Toda la forma (recto)"));
    m_cmbMode->addItem(i18n("Contorno (orilla → centro)"));
    m_cmbMode->addItem(i18n("Radial desde un punto (clic = centro)"));
    m_cmbMode->setToolTip(i18n(
        "Arrastra para dar la dirección; la longitud no importa, el degradado se ajusta a la "
        "selección o, sin selección, a la forma de la capa. En «Radial desde un punto» basta un "
        "clic: ahí queda el centro y cada rayo llega a la orilla con el degradado completo."));
    addOptionWidgetOption(m_cmbMode, lbMode);
    connect(m_cmbMode, SIGNAL(currentIndexChanged(int)), this, SLOT(slotSetMode(int)));

    QLabel *lbFalloff = new QLabel(i18n("Caída:"), widget);
    m_cmbFalloff = new KComboBox(widget);
    m_cmbFalloff->addItem(i18n("Lineal"));
    m_cmbFalloff->addItem(i18n("Suave"));
    m_cmbFalloff->addItem(i18n("Esfera"));
    m_cmbFalloff->addItem(i18n("Rápida"));
    m_cmbFalloff->addItem(i18n("Lenta"));
    m_cmbFalloff->setToolTip(i18n(
        "Cómo avanza el degradado en cada tramo o rayo. Esfera concentra el cambio en la orilla, "
        "como la luz sobre una superficie curva. No aplica al modo Contorno."));
    addOptionWidgetOption(m_cmbFalloff, lbFalloff);
    connect(m_cmbFalloff, SIGNAL(currentIndexChanged(int)), this, SLOT(slotSetFalloff(int)));

    m_ckReverse = new QCheckBox(i18n("Invertir"), widget);
    addOptionWidgetOption(m_ckReverse);
    connect(m_ckReverse, SIGNAL(toggled(bool)), this, SLOT(slotSetReverse(bool)));

    m_cmbMode->setCurrentIndex(qBound(0, m_configGroup.readEntry("mode", 0), int(ModeRadial)));
    m_ckReverse->setChecked(m_configGroup.readEntry("reverse", false));
    m_cmbFalloff->setCurrentIndex(qBound(0, m_configGroup.readEntry("falloff", 0), 4));
    slotSetMode(m_cmbMode->currentIndex());
    return widget;
}

void KisToolFitGradient::slotSetFalloff(int falloff)
{
    m_falloff = falloff;
    m_configGroup.writeEntry("falloff", falloff);
}

void KisToolFitGradient::slotSetMode(int mode)
{
    m_mode = mode;
    m_configGroup.writeEntry("mode", mode);
    if (m_cmbFalloff) {
        m_cmbFalloff->setEnabled(mode != ModeContour);
    }
}

void KisToolFitGradient::slotSetReverse(bool reverse)
{
    m_reverse = reverse;
    m_configGroup.writeEntry("reverse", reverse);
}
