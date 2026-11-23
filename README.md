# Degradado ajustado (Fit Gradient) para Krita

Un degradado que **sigue la forma** que rellena, como el relleno "Fit" de los programas de dibujo
de los 90 (Deluxe Paint y compañía). En vez de recortar un degradado recto con la forma, cada línea
en la dirección del ángulo recorre el degradado completo de orilla a orilla. En un círculo el
resultado parece una esfera iluminada; en letras y botones, volumen.

![Hoja de prueba: gota con hueco a 0°, 90° y 35° en los distintos modos](docs/preview.png)

## Modos

| Modo | Qué hace |
|---|---|
| **Cada tramo (sigue la forma)** | Cada línea va de orilla a orilla y vuelve a empezar después de cada hueco. |
| **Línea completa (ignora huecos)** | De la primera a la última orilla de la línea; el volumen sigue continuo sobre los huecos. |
| **Toda la forma (recto)** | Un degradado recto ajustado de extremo a extremo de la forma. |
| **Contorno (orilla → centro)** | El degradado "Con forma" de Krita, en la misma herramienta. |
| **Radial desde un punto (clic = centro)** | Un clic marca el centro; cada rayo desde ahí recorre el degradado completo hasta la orilla de la forma. Con el centro descentrado da brillos tipo esfera o metal. Solo en la herramienta nativa. |

En **Radial desde un punto**, un rayo que sale por una muesca y vuelve a entrar estira el degradado
hasta la orilla más lejana; el rayo vecino que no vuelve a entrar termina antes, y entre los dos
queda un filo recto que sale del centro, como facetas.

## Caída

Cómo avanza el degradado a lo largo de cada tramo o rayo, sin cambiar sus colores (todos los
modos menos Contorno, que pinta el motor de Krita):

| Caída | Curva | Efecto |
|---|---|---|
| **Lineal** | t | Avance parejo. |
| **Suave** | smoothstep | Arranca y termina despacio; transiciones más redondas. |
| **Esfera** | 1 − √(1 − t²) | El primer color ocupa más y el cambio se junta en la orilla, como la luz sobre una esfera. |
| **Rápida** | √t | Sale rápido del primer color: brillo pequeño y duro. |
| **Lenta** | t² | Se queda en el primer color: brillo grande. |

## Instalación (Windows, Krita 5.3.x)

1. Descarga `krita-fit-gradient-windows-x64-<versión>.zip` de [Releases](../../releases/latest).
2. En Krita: **Herramientas → Scripts → Importar plugin de Python desde archivo…** y elige el zip.
3. Activa **Degradado ajustado** en **Configuración → Configurar Krita → Administrador de plugins de Python** y reinicia Krita.

En otros sistemas, o sin la DLL, el plugin funciona igual como diálogo (ver abajo); solo falta la
herramienta en la caja de herramientas.

## Uso

**Herramienta** (caja de herramientas, sección de relleno, ícono de gota):

1. Haz una selección, o deja la forma sola en la capa activa sin seleccionar nada.
2. Arrastra una línea: su dirección es el ángulo (Shift = pasos de 15°). La longitud no importa.
3. Pinta en la capa activa con el degradado activo, la opacidad y el modo de fusión actuales; se
   deshace con Ctrl+Z.

**Diálogo** (**Herramientas → Scripts → Degradado ajustado…**): ángulo con rueda, vista previa en
vivo en una capa nueva, colores de frente/fondo o el degradado activo (`.ggr` y `.svg`).

## Estructura

```
fit_gradient.desktop       descriptor del plugin de Python
fit_gradient/              plugin de Python: diálogo + carga de lib/kritafitgradient.dll
  core.py, gradients.py    algoritmo con PyQt5 y lectura de degradados
native/                    herramienta nativa en C++
  FitGradientCore.*        algoritmo (solo Qt Core)
  FitGradientTool.*        herramienta de Krita (KisToolPaint)
  FitGradientPlugin.cpp    registro de la herramienta, llamado desde Python con ctypes
scripts/build_windows.py   compila la DLL sin recompilar Krita
```

## Compilar la herramienta nativa

Necesita el mismo entorno que [krita-smart-select](https://github.com/hjmeneses/krita-smart-select):
código fuente de Krita configurado con CMake (`compile_commands.json`), las dependencias de KDE CI y
LLVM-MinGW. El script toma las banderas de compilación de un plugin de herramienta de ese build,
compila solo `native/` y enlaza contra las DLL del Krita instalado.

```powershell
$env:KRITA_BUILD   = "F:\krita-work\build-windows"
$env:KRITA_INSTALL = "F:\krita-work\krita\_install"
$env:LLVM_MINGW    = "F:\krita-work\llvm-mingw\llvm-mingw-<fecha>-ucrt-x86_64"
$env:KRITA_BIN     = "C:\Program Files\Krita (x64)\bin"
python scripts\build_windows.py --test   # prueba del núcleo + DLL + copia al plugin instalado
```

Los encabezados son de Krita 5.4 y la DLL se usa en 5.3.x: `KisGradientPainter::paintGradient`
cambió de firma, así que el modo Contorno resuelve la versión 5.3 en tiempo de ejecución; si no la
encuentra, ese modo no pinta y los otros tres siguen funcionando.

## Licencia

GPL-2.0-or-later, como Krita.
