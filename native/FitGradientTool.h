/*
 * Herramienta "Degradado ajustado" para Krita.
 *
 * Se usa como la herramienta Degradado: se arrastra una línea y su dirección da el ángulo.
 * La longitud no importa: el degradado siempre se ajusta a la forma (selección activa o, sin
 * selección, los pixeles no transparentes de la capa).
 */
#ifndef FIT_GRADIENT_TOOL_H_
#define FIT_GRADIENT_TOOL_H_

#include <KisToolPaintFactoryBase.h>
#include <kconfiggroup.h>
#include <kis_icon.h>
#include <kis_tool_paint.h>
#include <klocalizedstring.h>

class QCheckBox;
class QLabel;
class KComboBox;

class KisToolFitGradient : public KisToolPaint
{
    Q_OBJECT

public:
    explicit KisToolFitGradient(KoCanvasBase *canvas);
    ~KisToolFitGradient() override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;

    void paint(QPainter& painter, const KoViewConverter& converter) override;
    QWidget *createOptionWidget() override;

    // modos de la herramienta; los tres primeros coinciden con FitGradient::Mode
    enum Mode
    {
        ModeSpan = 0,
        ModeLine = 1,
        ModeShape = 2,
        ModeContour = 3,
        ModeRadial = 4, // radial ajustado: el clic marca el centro
    };

public Q_SLOTS:
    void activate(const QSet<KoShape *>& shapes) override;

private Q_SLOTS:
    void slotSetMode(int mode);
    void slotSetReverse(bool reverse);
    void slotSetFalloff(int falloff);

private:
    void updateGuideline();
    double currentAngle() const;

    QPointF m_startPos;
    QPointF m_endPos;
    int m_mode { ModeSpan };
    bool m_reverse { false };
    int m_falloff { 0 };

    KComboBox *m_cmbMode { nullptr };
    KComboBox *m_cmbFalloff { nullptr };
    QCheckBox *m_ckReverse { nullptr };
    KConfigGroup m_configGroup;
};

class KisToolFitGradientFactory : public KisToolPaintFactoryBase
{
public:
    KisToolFitGradientFactory()
        : KisToolPaintFactoryBase("KritaFill/KisToolFitGradient")
    {
        setToolTip(i18n("Degradado ajustado: sigue la forma a cualquier ángulo"));
        setSection(ToolBoxSection::Fill);
        setIconName(koIconNameCStr("tool_fit_gradient"));
        setPriority(2);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    KoToolBase *createTool(KoCanvasBase *canvas) override
    {
        return new KisToolFitGradient(canvas);
    }
};

#endif // FIT_GRADIENT_TOOL_H_
