# OpenBoardView-Library + `boardview-gpu-id`

> **Aviso de origen:** Este proyecto es un **fork modificado** del proyecto original [OpenBoardView](https://github.com/OpenBoardView/OpenBoardView) (Licencia MIT, Copyright © 2016 Chloridite y colaboradores). No es la versión oficial ni busca atribuirse el trabajo del visor base; todas las mejoras descritas aquí son extensiones añadidas sobre dicha base.

Visor de *boardview* enfocado en **reparación electrónica y diagnóstico asistido por IA** (especialmente **tarjetas gráficas / GPUs AMD y NVIDIA**), que combina una versión mejorada de OpenBoardView con un **servidor MCP local** y el skill especializado **`boardview-gpu-id`**.

![Resaltado visual de componentes por IA en OpenBoardView-Library](docs/ai-highlight-demo.jpg)

---

## ¿Para quién es este proyecto?

- **Técnicos en reparación electrónica** (GPUs, placas base, portátiles) que necesitan localizar rápido componentes, rieles y topologías sin perder tiempo saltando entre archivos.
- **Entusiastas y estudiantes de electrónica** que quieren entender cómo está estructurado un VRM, una etapa DrMOS, un regulador buck/LDO o una cadena de secuencia.
- **Desarrolladores de herramientas de diagnóstico / IA** interesados en cómo conectar un visor C++/ImGui en vivo con agentes mediante **MCP (Model Context Protocol)** de forma eficiente y sin volcar esquemas enteros al contexto.

---

## Principales novedades frente a OpenBoardView original

### 1. Biblioteca de esquemas con caché y vigilancia
- Asocia una o varias carpetas con escaneo recursivo en segundo plano (sin congelar la interfaz).
- Caché persistente junto al ejecutable (`obv_cache/library_cache.tsv`) con *fallback* automático a datos de usuario.
- Escaneo incremental: solo vuelve a leer archivos nuevos o modificados.
- Gestión de archivos movidos o borrados (`[no encontrado]` con **Buscar / Reubicar** o **Borrar del caché**).

### 2. Pestañas múltiples y comparación lado a lado
- Abre varios boardviews simultáneamente en pestañas independientes (cada una conserva zoom, rotación, cara, búsqueda, resaltados y anotaciones).
- **Bloqueo de pestañas** y **modo Comparar** lado a lado para contrastar revisiones o placas similares.

### 3. Interfaz moderna, multiidioma y manejo de huellas compartidas
- Interfaz completamente traducida (**Español / English**), cambiable al instante en **Archivo → Preferencias del programa**.
- Tema oscuro grafito moderno con esquinas redondeadas, mejor contraste de referencias (`#D0D6E0E6`) y atenuación automática de componentes `NOASSEMBLED`.
- **Huellas compartidas (*co-lay / dual footprint*):** apilado automático de etiquetas dentro del encapsulado, triángulo ámbar indicador en la esquina, aviso `Huellas compartidas` en el tooltip nativo y selector en el **menú contextual del clic derecho** (junto a `Anotaciones`).

### 4. Servidor MCP local y resaltado visual por IA
- Servidor MCP (Model Context Protocol) embebido en `127.0.0.1:8737/mcp` (Streamable HTTP, `POST /mcp`, solo lectura del tablero).
- Diseñado para **máxima economía de contexto**: devuelve respuestas compactas y paginadas (`get_context`, `get_selection`, `search_parts`, `search_nets`, `get_part`, `get_net`, `get_pin`, `get_annotations`).
- **Topología en una sola llamada:** `get_part_neighborhood` devuelve metadata, huellas alternas (`alternates`), redes globales filtradas y vecinos de todas las redes pequeñas (incluyendo `other_net` en pasivos de 2 pines para atravesar nets `UNNAMED_*`).
- **Consultas en lote:** `get_parts_batch` y `get_nets_batch` (hasta 10 elementos por llamada).
- **Resaltado visual bidireccional (`highlight_elements` / `clear_highlights` / `focus_part` / `focus_net`):**
  - Paleta de colores exclusiva de IA, distinta de la selección del usuario:
    - **Cian** (`target`): controlador u objetivo principal
    - **Ámbar** (`power`): DrMOS, inductores o rieles de potencia
    - **Magenta** (`control`): `EN`, `PGOOD`, lógica y secuencia
    - **Lima** (`signal`): datos, buses, I²C o relojes
    - **Coral** (`fault`): componentes sospechosos o de falla
    - **Lavanda** (`info`): referencias secundarias
  - Límite limpio (hasta 6 componentes y 4 nets por lote), anti-solapamiento de etiquetas, centrado opcional (`focus_first`), toggle **`[✓] IA`** en la barra superior (ocultar sin borrar) y **Ver → Limpiar resaltados de IA**.
- **Detección automática de `alternates` y `population` (GenCAD):** identifica huellas alternas solapadas y distingue componentes `assembled` vs `no_assembled` (optimizado con *sweep-and-prune*).
- **Seguridad local:** solo escucha en loopback (`127.0.0.1`), rechaza peticiones de navegador con cabecera `Origin` (`403`) y soporta token opcional vía variable de entorno `OBV_MCP_TOKEN`.

---

## Cómo funcionan juntos: Visor + MCP + `boardview-gpu-id`

El skill **`boardview-gpu-id`** (incluido en [`skills/boardview-gpu-id/`](skills/boardview-gpu-id/)) enseña a tu agente de IA (OpenCode, Antigravity u otro cliente compatible con MCP) a leer GPUs **por patrones** y no por referencias memorizadas:

1. **Seleccionas un elemento** en OpenBoardView (o preguntas directamente *"¿qué controla la tensión de PEX?"*).
2. El agente llama a **`get_context` / `get_selection`** y luego a **`get_part_neighborhood`** para obtener la topología inmediata en una sola consulta.
3. Si el `mfgcode` no basta, consulta las **referencias de patrones de GPU** del skill ([`patrones-pinout.md`](skills/boardview-gpu-id/references/patrones-pinout.md)) y, si hay PDF de esquemático cercano, lo verifica siguiendo [`uso-pdfs.md`](skills/boardview-gpu-id/references/uso-pdfs.md).
4. Finalmente, te entrega **qué es, qué función cumple y la evidencia pin→red→componente**, y puede **resaltarlo en vivo** en tu pantalla con **`highlight_elements`**.

### Filosofía de `boardview-gpu-id`
- **No memorizar `refdes`:** lo transferible entre placas es el patrón (topología, nets, encapsulado, relación de pines).
- **Evidencia sobre suposiciones:** `board.path`, `mfgcode`, nets y conectividad mandan sobre prefijos.
- **PDF como apoyo opcional y portable:** busca en carpetas circundantes al tablero abierto o en la ruta indicada por el usuario.
- **Compacto y extensible:** reglas generalizables nacidas de casos reales, sin catálogos gigantes.

---

## Descarga rápida (Windows x64)

Descarga **`openboardview.exe`** desde la sección **[Releases](../../releases)** de este repositorio.

1. Ejecuta `openboardview.exe`.
2. El servidor MCP arranca automáticamente en `http://127.0.0.1:8737/mcp` (se puede activar/desactivar o cambiar puerto en **Archivo → Preferencias del programa**).
3. Copia la carpeta [`skills/boardview-gpu-id/`](skills/boardview-gpu-id/) a la carpeta de skills de tu agente (por ejemplo `~/.agents/skills/` o `~/.config/opencode/skills/`).
4. Conecta el servidor MCP en la configuración de tu cliente (ejemplo `opencode.json`):

```json
{
  "mcp": {
    "servers": {
      "openboardview": {
        "type": "remote",
        "url": "http://127.0.0.1:8737/mcp",
        "oauth": false,
        "protocol": "legacy"
      }
    }
  }
}
```

---

## Documentación adicional

- Biblioteca, caché, pestañas e idiomas: [README_BIBLIOTECA.md](README_BIBLIOTECA.md)
- Arquitectura y seguridad del servidor MCP: [README_MCP.md](README_MCP.md)
- Skill especializado en GPUs: [skills/boardview-gpu-id/SKILL.md](skills/boardview-gpu-id/SKILL.md)

---

## Compilación (Windows, MSYS2 UCRT64)

```bash
pacman -S --needed make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-cmake
./build.sh --recompile
```

Pruebas:
```bash
bash tests/library/run_tests.sh
python tests/library/check_i18n.py
python tests/mcp/mcp_smoke_test.py
```

---

## Créditos y licencia

- **Proyecto original:** [OpenBoardView](https://github.com/OpenBoardView/OpenBoardView) — Copyright © 2016 Chloridite y colaboradores.
- Distribuido bajo la **[Licencia MIT](LICENSE)**.
