# OpenBoardView — Biblioteca de esquemas, caché/watch, pestañas e idiomas

Versión modificada de **OpenBoardView 10.0.0** (copia de `OpenBoardView-backup-2026-12-23/source/OpenBoardView`)
que añade una **biblioteca de esquemas** con carpetas asociadas, escaneo recursivo,
caché persistente junto al ejecutable, vigilancia de cambios, reubicación/borrado de
entradas no encontradas, **varias pestañas con comparación lado a lado** e **interfaz
multiidioma (Español / English)**.

Binario compilado (Windows x64, MSYS2 UCRT64): `bin/openboardview.exe`.

---

## Servidor MCP local (básico)

- OpenBoardView incluye un **servidor MCP (Model Context Protocol) local, solo lectura**, para
  que el harness OpenCode conozca el tablero cargado y la selección del visor y pueda responder
  preguntas focalizadas sobre componentes, pines y nets **sin** volcar el tablero entero al
  contexto del modelo (datos compactos y paginados).
- Corre en un hilo propio bound a `127.0.0.1` (solo loopback), URL por defecto
  **`http://127.0.0.1:8737/mcp`** (Streamable HTTP, `POST /mcp`). Habilitado por defecto; se
  activa/desactiva y cambia el puerto en **File → Program Preferences** («Enable MCP server» /
  «Activar servidor MCP» y «MCP port»), con aplicación en vivo; también en `obv.conf`
  (`mcpEnabled`, `mcpPort`).
- 8 herramientas de solo lectura: `get_context`, `get_selection`, `search_parts`, `search_nets`,
  `get_part`, `get_net`, `get_pin`, `get_annotations`. Incluyen pistas de designadores
  (`refdes_class` / `refdes_hint`) basadas en IEEE 315/ASME Y14.44 y dialectos ODM/Apple para
  orientar al modelo sobre el tipo de componente (con avisos de ambigüedad). Prueba de humo:
  `tests/mcp/mcp_smoke_test.py` (122/122 comprobaciones pasadas).
- Documentación completa (arquitectura, conexión desde OpenCode, seguridad, limitaciones):
  **[README_MCP.md](README_MCP.md)**.

---

## 0. Idioma de la interfaz (Español / English)

- Toda la interfaz (textos base de OpenBoardView y extensiones añadidas) pasa por una
  única capa de traducción (`I18n.h/.cpp`, función `Tr("texto en inglés")`). No hay textos
  fijos mezclados: la interfaz se muestra completamente en el idioma seleccionado.
- En **File → Program Preferences** (Preferencias del programa) hay una opción **Language /
  Idioma** con dos valores nativos: **English** y **Español**.
  - El cambio se previsualiza al instante en el propio diálogo; **Save** lo guarda y
    **Cancel**/cerrar restaura el idioma anterior (igual que el resto de preferencias).
  - Se guarda en `obv.conf` como `language = es` o `language = en`.
  - Valor por defecto: **Español** (`es`). Para dejarlo en inglés, selecciona English en
    Program Preferences y pulsa Save (o añade `language = en` en `obv.conf`).
- El idioma activo afecta a: menús, barra de herramientas, barra de pestañas, barra de
  estado, panel de información, panel de la biblioteca, diálogos de búsqueda, anotaciones,
  errores, ayuda/controles, preferencias (Programa, Color, Teclado, Aspecto del tablero,
  Ajustes del tablero/PDF/imagen de fondo), lista de partes/nets, comparación y mensajes de
  la biblioteca (carpetas, caché, reubicación, etc.).
- Para añadir o corregir traducciones solo hay que editar la tabla `kSpanishTranslations`
  en `src/openboardview/I18n.cpp`; `tests/library/check_i18n.py` comprueba que todas las
  claves usadas con `Tr(...)`/`RightAlignedText(...)`/etc. tengan traducción y que no haya
  claves duplicadas.

---

## 1. Biblioteca de esquemas

- **Carpetas asociadas (una o varias).** Se añaden con **Añadir carpeta...** o
  arrastrando una carpeta sobre la ventana. Se guardan en
  `%LOCALAPPDATA%\OpenBoardView\obv.library` (Linux/macOS: `<datos>/OpenBoardView/obv.library`),
  una ruta UTF-8 por línea.
- **Escaneo recursivo en segundo plano.** Recorre todas las subcarpetas, sin bloquear la
  interfaz, mostrando progreso. Se puede detener con **Detener** o relanzar con **Reescanear**.
- **Solo archivos válidos.** Filtra por extensión candidata (`.brd`, `.bdv`, `.bvr`, `.cad`,
  `.asc`, `.bom`, `.cst`, `.fz`, `.cae`, `.pcb`, `.pcbdoc`, `.lst`, `.gen`, `.gencad`, `.xzz`)
  y valida el contenido con la misma detección de formato que usa el cargador
  (`DetectBoardFormat`). Los formatos cifrados/de confianza por extensión (`.fz`, `.cae`,
  `.asc`, `.bom`, `.cst`) se aceptan igual que al abrirlos manualmente; si faltan las claves
  `FZKey`/`CAEKey` aparecerán en la lista pero fallarán al abrirlos, igual que con el diálogo
  normal. Los archivos Allegro (reconocidos pero no soportados) se excluyen.
- **Lista de esquemas.** Tabla con Esquema, Carpeta (subcarpeta relativa), Formato,
  Modificado y Tamaño. El esquema abierto en la pestaña activa se marca en verde con
  `[abierto]`.
- **Búsqueda y apertura rápida.**
  - Búsqueda insensible a mayúsculas/minúsculas por **nombre, subcarpeta, carpeta raíz,
    formato o extensión**; varias palabras = todas deben coincidir.
  - **Enter** abre el primer resultado (Ctrl+Enter lo abre en pestaña nueva).
  - **Doble clic** sobre una fila abre el seleccionado (Ctrl+doble clic lo abre en pestaña nueva).
  - Botones **Abrir** y **Abrir en pestaña nueva**.
  - Ordenación por Nombre, Carpeta, Formato, Modificado o Tamaño, ascendente o descendente.
- **Duplicados controlados.** Una carpeta repetida o carpetas solapadas (una dentro de otra)
  no duplican archivos.

### Cómo abrir la biblioteca

- Menú **File → Biblioteca de esquemas...**.
- Atajo **Ctrl+L** (acción `BoardLibrary`, reconfigurable en preferencias de teclado).
- Menú **View → Biblioteca de esquemas** (mostrar/ocultar).
- Línea de comandos: `openboardview.exe --library` (o `-b`).
- Arrastrar una carpeta a la ventana la asocia y abre el panel.

---

## 2. Caché persistente junto al ejecutable

- Al iniciar, la aplicación usa la carpeta **`obv_cache`** dentro de la carpeta del
  ejecutable (`<dir del exe>/obv_cache/`) y la **crea automáticamente si no existe**.
- El archivo es `library_cache.tsv` (formato de texto versionado; se escribe de forma segura
  con archivo temporal + reemplazo).
- **Si la carpeta del ejecutable no permite escritura** (p. ej. `Program Files` sin permisos
  de administrador), se usa automáticamente como alternativa
  `%LOCALAPPDATA%\OpenBoardView\obv_cache` (Linux/macOS: `<datos>/OpenBoardView/obv_cache`) y el
  panel lo indica en color ámbar en la línea `Caché:`.
- Se puede borrar la carpeta `obv_cache` en cualquier momento: la aplicación la vuelve a crear
  y regenera el contenido a partir de las carpetas asociadas.
- La lista de carpetas asociadas sigue guardándose en `obv.library` (datos de usuario), de modo
  que trasladar el ejecutable solo o junto con su caché no rompe nada.
- Al arrancar, la lista cacheada se muestra de inmediato y luego el escaneo incremental la
  actualiza.

### Entradas que ya no existen: Buscar / Reubicar / Borrar del caché

Si un archivo cacheado desaparece de su ubicación original (lo moviste o lo eliminaste):

- La entrada **no se borra automáticamente** del caché: se marca en rojo como
  `[no encontrado]` y el encabezado indica cuántas faltan.
- Si la carpeta asociada está desconectada, la entrada queda como no encontrada y vuelve a
  normal al reconectarla.
- Al seleccionar una entrada no encontrada (o al intentar abrirla con doble clic/Enter) se
  ofrecen dos acciones:
  - **Buscar / Reubicar...**: primero busca automáticamente en las carpetas asociadas otro
    archivo válido con el mismo nombre (prefiere el de igual tamaño). Si no lo encuentra,
    abre el diálogo de archivos para elegir la nueva ubicación. Si el archivo elegido es un
    esquema compatible, la entrada se actualiza (ruta, formato, tamaño, fecha y carpeta) y se
    guarda en el caché; si no es válido, se rechaza.
  - **Borrar del caché**: elimina la entrada de la lista y del archivo de caché.
- Si se quita una carpeta asociada con **Quitar**, también se eliminan del caché las entradas
  que pertenecían a esa carpeta.

---

## 3. Escaneo incremental y vigilancia de carpetas

- **Incremental:** cada archivo candidato se compara con la entrada en memoria/caché por ruta,
  tamaño y fecha de modificación. Si no cambió, **no se vuelve a leer ni analizar** (se reutiliza
  la metadata cacheada). Solo los archivos nuevos o modificados se leen y validan; los
  eliminados pasan a `missing`. El panel muestra cuántos se revisaron, cuántos se encontraron
  y cuántos se reutilizaron sin cambios.
- **Vigilancia (opcional, desactivada por defecto):** una vez generado el caché, la
  aplicación **no lo valida ni reescanea de forma periódica**. Solo se hace un escaneo
  incremental **una vez al iniciar** el programa y cuando el usuario lo pide explícitamente
  con **Reescanear** (o al añadir/quitar carpetas). Si se desea vigilancia automática, se
  puede activar manualmente la casilla **Vigilar cambios** (se guarda como
  `libraryAutoScan = true` en `obv.conf`, desactivada por defecto); entonces lanza un
  escaneo incremental cada **5 s** (sondeo periódico portable, también válido para unidades
  de red). Los archivos que desaparecen se conservan como `[no encontrado]` para reubicarlos
  o borrarlos del caché manualmente.
  - Por defecto está **desactivada**: el caché no se refresca solo; para detectar cambios se
    pulsa **Reescanear** (o se vuelve a abrir el programa, que valida una vez al inicio).
- El bucle principal se mantiene despierto mientras hay un escaneo en curso y aplica los
  resultados en cuanto terminan. El escaneo se cancela y une el hilo al cerrar, al quitar una
  carpeta o al pulsar **Detener**.

---

## 4. Varias pestañas y comparación lado a lado

- **Pestañas:** cada tablero abierto vive en su propia pestaña y conserva su estado: zoom/pan,
  rotación, cara visible, búsqueda escrita, partes/pines resaltados, pin seleccionado,
  anotaciones (conexión SQLite propia), PDF asociado e imagen de fondo.
- **Barra de pestañas** bajo el menú principal: muestra el nombre de cada archivo, botón `x`
  para cerrar, botón `+` para abrir otro archivo en pestaña nueva, y el control **Comparar**.
- **Cómo abrir en pestaña nueva:**
  - Botón **Abrir en pestaña nueva** en la biblioteca (o **Ctrl+Enter** / **Ctrl+doble clic**).
  - Menú **File → Abrir en pestaña nueva...** (`Ctrl+T`).
  - Botón `+` de la barra de pestañas.
- **Atajos:** `Ctrl+T` nueva pestaña (diálogo), `Ctrl+W` cerrar pestaña activa,
  `Ctrl+Tab` siguiente pestaña, `Ctrl+Shift+Tab` pestaña anterior. Todos reconfigurables.
- **Línea de comandos:** se puede repetir `-i` para abrir varios tableros en pestañas:
  ```
  openboardview.exe -i tableroA.brd -i tableroB.brd
  openboardview.exe --compare -i tableroA.brd -i tableroB.brd
  ```
  `--compare` abre el primer archivo en la pestaña activa (izquierda) y el segundo como
  referencia a la derecha.
- **Modo comparar:** botón **Comparar** de la barra de pestañas o
  **View → Comparar vistas (lado a lado)**.
  - La pestaña activa se muestra a la izquierda (interactiva: zoom, pan, selección, búsqueda,
    anotaciones).
  - La pestaña de referencia se elige con el desplegable junto a **Comparar: ON** y se dibuja
    a la derecha, ajustada al panel y en modo solo lectura (con su propio zoom/rotación/cara,
    resaltados y anotaciones guardados).
  - La barra de estado, el panel de información, las listas de net/partes y el título de la
    ventana siempre reflejan la pestaña activa.
  - Al entrar o salir del modo comparar (o cambiar de pestaña estando en él) la vista activa se
    reajusta al panel; después se puede hacer zoom/pan con normalidad. Al desactivar la
    comparación la vista vuelve a ajustarse al área completa.
  - Nota: la imagen de fondo (BackgroundImage) se dibuja solo en el panel de la pestaña activa,
    no en el panel de referencia.

---

## 5. Archivos nuevos / modificados

| Archivo | Rol |
|---|---|
| `src/openboardview/I18n.h/.cpp` | Capa de idioma: `Tr()`, `SetUiLanguage()`, tabla inglés→español con todas las cadenas de la interfaz. |
| `src/openboardview/GUI/widgets.cpp` | `RightAlignedText()` y `MenuItemWithCheckbox()` traducen automáticamente sus etiquetas. |
| `src/openboardview/GUI/Config.h/.cpp`, `GUI/Preferences/Program.cpp` | Preferencia `language` (`es` por defecto), selector **Language / Idioma** en Program Preferences con vista previa, Save/Cancel/Reset. |
| `src/openboardview/BoardLibrary.h/.cpp` | Modelo de la biblioteca: carpetas persistentes, caché de tableros junto al ejecutable con fallback, escaneo recursivo incremental en hilo worker, vigilancia periódica (`CheckWatch`), cancelación, `Poll()`, búsqueda/orden (`Query`), reubicación automática/manual y borrado de entradas cacheadas. |
| `src/openboardview/LibraryPanel.h/.cpp` | Panel ImGui: carpetas, progreso incremental, casilla de vigilancia, ruta del caché, buscador, tabla con entradas `[no encontrado]`, botones de abrir / abrir en pestaña nueva, diálogo de esquema no encontrado (Buscar/Reubicar o Borrar del caché). |
| `src/openboardview/FileFormats/BoardFormat.h/.cpp` | Detección de formato reutilizable extraída del cargador. |
| `src/openboardview/BoardView.h/.cpp` | Estado de pestañas (`BoardTab`), cambio/cierre de pestañas, barra de pestañas, render de referencia lado a lado, integración de la biblioteca, menús/atajos, `LoadFile` con modo pestaña nueva y carga segura (no destruye la pestaña actual si el nuevo archivo falla). |
| `src/openboardview/GUI/Image.h/.cpp`, `GUI/BackgroundImage.h/.cpp` | `reset()` para liberar correctamente la textura y recargar la imagen de fondo al cambiar de pestaña. |
| `src/openboardview/GUI/Config.h/.cpp` | Nueva preferencia `libraryAutoScan` (vigilancia periódica opcional), por defecto `false`. |
| `src/openboardview/UI/Keyboard/KeyBindings.h/.cpp` | Nuevas acciones: `BoardLibrary` (Ctrl+L), `NewTab` (Ctrl+T), `CloseTab` (Ctrl+W), `NextTab` (Ctrl+Tab), `PrevTab` (Ctrl+Shift+Tab). |
| `src/openboardview/main_opengl.cpp` | Configuración de `obv_cache` junto al ejecutable (con fallback), carga de caché, `CheckWatch()` en el bucle, título según pestaña activa, opciones `-b/--library`, `--compare` y `-i` repetible. |
| `src/openboardview/platform.h`, `win32.cpp`, `unix.cpp`, `osx.mm` | `show_folder_picker()` nativo (IFileOpenDialog en Windows, GTK en Linux, NSOpenPanel en macOS). |
| `src/openboardview/utils.h/.cpp` | `path_to_utf8()` / `path_from_utf8()` portables. |
| `src/openboardview/CMakeLists.txt` | Nuevos fuentes añadidos al target. |
| `tests/library/*` | `test_library.cpp`: pruebas unitarias del modelo (carpetas, creación/fallback de caché, carga/guardado de caché, escaneo incremental, archivos nuevos/modificados/eliminados, entradas `missing`, reubicación automática y manual, borrado del caché, búsqueda/orden, solapamiento, carpetas eliminadas, cancelación y vigilancia). `check_i18n.py`: valida que todas las claves de interfaz tengan traducción y sin duplicados. |
| `src/openboardview/MCP/McpBridge.h/.cpp`, `McpTools.h/.cpp`, `McpServer.h/.cpp`, `third_party/json.hpp` | Servidor MCP local solo lectura (snapshot en memoria, 8 herramientas JSON paginadas, HTTP en hilo propio en `127.0.0.1:8737`, nlohmann/json 3.11.3). Detalle en [README_MCP.md](README_MCP.md). |
| `tests/mcp/*` | `mcp_smoke_test.py`: prueba de humo del servidor MCP (initialize, tools/list, las 8 tools, paginación, errores y seguridad HTTP). |

---

## 6. Compilar (Windows, MSYS2 UCRT64)

Dependencias (las mismas que usa el CI oficial):

```bash
pacman -S --needed make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-cmake
```

Desde una shell MSYS2 UCRT64 (con Python 3 en el `PATH`):

```bash
./build.sh            # compila e instala bin/openboardview.exe
./build.sh --recompile
```

Pruebas unitarias:

```bash
bash tests/library/run_tests.sh    # -> ALL TESTS PASSED
```

---

## 7. Notas de uso

- El panel de la biblioteca se dibuja por encima del área de tablero, del panel de información
  y de las pestañas; se puede mover, redimensionar y cerrar con su botón `X` o con Ctrl+L.
- La carpeta `obv_cache` se crea en la primera ejecución si no existe; si se elimina, se
  regenera. En `bin/` del proyecto no se deja ninguna caché de prueba.
- Los archivos de prueba y la configuración usados durante la verificación no forman parte de
  esta carpeta.
