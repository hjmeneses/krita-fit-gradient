/*
 * Registro de la herramienta. El plugin de Python (fit_gradient) carga esta DLL con ctypes
 * durante el arranque de Krita y llama load_fit_gradient_tool(), igual que Smart Select.
 */
#include "FitGradientTool.h"

#include <KoToolManager.h>
#include <KoToolManager_p.h>
#include <KoToolRegistry.h>

// fuera del bloque extern "C": Q_INIT_RESOURCE declara una función con nombre de C++
static void initIcons()
{
    Q_INIT_RESOURCE(fitgradient);
}

extern "C" {

Q_DECL_EXPORT void load_fit_gradient_tool()
{
    initIcons();

    KoToolRegistry *registry = KoToolRegistry::instance();
    const QString id = QStringLiteral("KritaFill/KisToolFitGradient");
    if (registry->contains(id)) {
        return;
    }
    KoToolFactoryBase *factory = new KisToolFitGradientFactory();
    registry->add(factory);
    KoToolManager::instance()->priv()->toolActionList.append(new KoToolAction(factory));
}

} // extern "C"
