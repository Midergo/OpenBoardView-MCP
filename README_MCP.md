# OpenBoardView — Servidor MCP local (versión básica)

## Propósito

Puente **MCP (Model Context Protocol) local, solo lectura**, embebido en OpenBoardView, para
que el harness **OpenCode** sepa qué tablero está cargado y qué hay seleccionado en el visor,
y pueda responder preguntas focalizadas sobre componentes, pines y nets. El tablero completo
**nunca** se vuelca al contexto del modelo: cada herramienta devuelve datos compactos y,
cuando hacen falta listas largas (pinouts, conexiones de net), **paginadas**.

## Arquitectura

- El hilo de la UI construye un *snapshot* en memoria del tablero activo y del estado en vivo
  (selección, partes/pines resaltados, cara activa/rotación, pestañas, términos de búsqueda
  activos, anotaciones) en `MCP/McpBridge.*` (código real en `src/openboardview/MCP/`).
- El servidor MCP (`MCP/McpServer.*`) corre en **su propio hilo en segundo plano**, bound a
  `127.0.0.1:8737`, sirviendo **Streamable HTTP** con `POST /mcp` (solo loopback, sin CORS).
- La capa de herramientas (`MCP/McpTools.*`) define el catálogo de 8 tools (esquemas JSON
  `inputSchema` y despacho de `tools/call`) sobre el bridge.
- El JSON se serializa/parsa con `third_party/json.hpp` (nlohmann/json 3.11.3), sin dependencias
  externas adicionales.
- El handshake implementado es el **clásico de MCP**: `initialize` → `notifications/initialized`
  → `tools/list` → `tools/call` (más `ping`), en una sola conexión HTTP por petición.

## Configuración

- Habilitado **por defecto**: `mcpEnabled = true` y `mcpPort = 8737` en `obv.conf`
  (`GUI/Config.h/.cpp`).
- En **File → Program Preferences** hay:
  - **Enable MCP server** / **Activar servidor MCP** (casilla).
  - **MCP port** (puerto, 1024–65535).
  - Los cambios se aplican **en vivo** (el servidor se reconfigura/reinicia al guardar);
    **Cancel** restaura los valores anteriores.
- URL por defecto: `http://127.0.0.1:8737/mcp`.
- Si el puerto ya está en uso, la **línea de estado** muestra el error y se puede cambiar el
  puerto desde Program Preferences (o `mcpPort` en `obv.conf`) y volver a activar.

## Conexión desde OpenCode

Ya existe una configuración **local al workspace** en
`C:\Users\Midergo\OpenCode\Open Boardview\opencode.json`:

```json
{
  "$schema": "https://opencode.ai/config.json",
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

- Se usa `"protocol": "legacy"` porque el servidor implementa el **handshake MCP clásico**
  (`initialize` / `notifications/initialized` / `tools/list` / `tools/call`) y no el modo
  stateless `2026-07-28`; con `legacy` OpenCode habla directamente el protocolo que el servidor
  entiende, sin probing.
- Alternativa **global** (si se quiere disponible en todos los projects), en
  `~/.config/opencode/opencode.json`:

  ```json
  {
    "$schema": "https://opencode.ai/config.json",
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

- Verificación: `opencode mcp list` debe mostrar `openboardview connected`. Si OpenCode ya
  estaba abierto, usar `/reload` para que tome la configuración nueva.
- El servidor **solo acepta conexiones mientras OpenBoardView está en ejecución**; al cerrar la
  app, el puerto deja de responder.

## Herramientas (8, solo lectura)

Todas devuelven JSON compacto; las que pueden crecer devuelven listas **paginadas** con
`has_more` / `next_offset` (o `total` para saber el tamaño real).

| Herramienta | Argumentos | Devuelve |
|---|---|---|
| `get_context` | — | Ruta/tamaño del tablero cargado, conteos (partes, pines, nets), cara activa/rotación/pestañas, pin seleccionado (con `part_refdes_class`), partes resaltadas (con `refdes_class`)/pines resaltados, términos de búsqueda activos y cantidad de anotaciones. Snapshot compacto de "qué está pasando ahora". |
| `get_selection` | — | Snapshot **solo de la selección** actual (pin/parte seleccionados, resaltados con `refdes_class`, búsqueda activa). |
| `search_parts` | `query` (obligatorio), `limit` (≤50, por defecto 15) | Coincidencias de refdes/mfgcode (incluye la descripción de parte resuelta de GenCAD; cada resultado incluye `refdes_class`, `population` y `has_alternates`) + `total` de coincidencias reales. |
| `search_nets` | `query` (obligatorio), `limit` (≤50, por defecto 15) | Coincidencias de nombres de net + `total`. |
| `get_part` | `refdes` (obligatorio), `pin_offset`, `pin_limit` (≤200, por defecto 60) | Metadata de la parte (incluye `mfgcode` resuelto, `population`: `unknown`/`assembled`/`no_assembled`, `position_mm`, `bbox_mm` y `alternates`), `refdes_hint` inferido del prefijo, lista **agregada y única** de `nets` a las que está conectada, y pines **paginados** (`pin`, `number`, `net`, `type`) con `has_more`/`next_offset`. Cada alterno incluye `refdes`, `side`, `population`, `mfgcode`, `overlap`, `shared_nets` y `relation` (`alternate_footprint`, `alternate_unpopulated`, `alternate_candidate`, `overlap_candidate` o `same_side_overlap`). |
| `get_net` | `name` (obligatorio), `offset`, `limit` (≤200, por defecto 60) | Metadata de la net + pines conectados **paginados** (`part`, `pin`, `number`, `type`). |
| `get_pin` | `refdes` (obligatorio), pin por **nombre o número** (obligatorio) | Detalles del pin: net, tipo, `position_mm`, mfgcode/population/montaje/tipo de componente de la parte, `part_refdes_hint`, cantidad de pines de la net y hasta 12 conexiones de muestra. |
| `get_annotations` | `part?`, `net?` (filtros opcionales), `limit` (≤100, por defecto 20) | Anotaciones guardadas para el tablero activo, opcionalmente filtradas por parte o net. |

### Pistas de designadores de referencia (`refdes_hint` / `refdes_class`)

OpenBoardView incorpora una tabla interna condensada de prefijos de designadores (IEEE 315 /
ASME Y14.44 + dialectos de portátiles/GPU y Apple) para que el modelo interprete mejor lo que
está viendo aunque `component_type` sea `unknown`:

- **`refdes_class`** (cadena compacta en `search_parts`, partes resaltadas de `get_context`/`get_selection` y pin seleccionado): clase inferida del prefijo, p. ej. `ic`, `power_ic`, `power_transistor`, `resistor`, `capacitor`, `inductor`, `ferrite_bead`, `diode`, `zener_tvs`, `transistor`, `connector`, `crystal`, `test_point`, `unknown`.
- **`refdes_hint`** (objeto en `get_part` y `part_refdes_hint` en `get_pin`): `prefix`, `class`, `label` y, cuando aplica, `power_section: true`, `ambiguous: true`, `unknown: true` y `note` con la convención/ambigüedad (p. ej. `CN` conector vs red de condensadores IEEE; `X` cristal vs zócalo; `DZ`/`FL`/`XW` en Apple; `PU`/`PQ`/`PL`/`PC`/`PR`/`PD`/`PF`/`PJ` de potencia en ODM).
- Son **pistas**, no certeza: el formato `.brd` clásico solo guarda nombre y geometría, no la clase eléctrica. El servidor MCP indica al modelo que contraste la pista con `pin_count`, encapsulado/montaje y las nets (p. ej. 2 pines entre riel y `GND` → condensador de desacople/TVS; nets `PWM`/`PHASE`/`VCC_DRV` → etapa de potencia; 3 pines con gate/drain/source → MOSFET).
- Las instrucciones del servidor MCP (`initialize`) incluyen el resumen de estas convenciones para capacitar al modelo desde el inicio de la sesión.

- Las instrucciones del servidor MCP (`initialize`) incluyen el resumen de estas convenciones para capacitar al modelo desde el inicio de la sesión.

### Huellas alternas por geometría

`get_part` calcula el bbox de pines de cada componente y lo compara con los demás. Se reportan como `alternates` los componentes cuyo bbox se solapa al menos un 50% respecto al menor y que comparten redes útiles (excluyendo `GND` y nets globales de >50 pines; umbral 3 nets o 1 en pasivos de ≤3 pines, y ≥50% de las nets del menor). La relación se clasifica con `population` y `side`: `alternate_footprint` (uno `no_assembled` + otro `assembled`, aunque estén en caras opuestas), `alternate_unpopulated`, `alternate_candidate`, `overlap_candidate` o `same_side_overlap`. `has_alternates` se incluye en `search_parts` y partes resaltadas.

### GenCAD: descripción de parte y población

En archivos GenCAD, el parser resuelve `COMPONENT → DEVICE → PART` del bloque `$DEVICES` y usa la descripción `PART` como `mfgcode` (p. ej. `PWM CONTROLLER MP2856GUT-007A-Z//MPS TQFN-40(5MMX5MM)`), en lugar de mostrar solo `DEVICE SHAPE`. Un `PART NOASSEMBLED` se expone como `mfgcode: "NOASSEMBLED"` y `population: "no_assembled"`; los demás `PART` se marcan `assembled` y, si no hay `PART`, se conserva el fallback anterior con `population: "unknown"`.

## Economía de contexto y flujo de uso

- El modelo llama **primero a `get_context`** (una sola llamada pequeña) y a continuación usa
  herramientas **focalizadas** (`get_part`, `get_pin`, `search_nets`, `get_net`, …), nunca
  pide el tablero entero.
- Para el **comportamiento eléctrico** (función de cada pin, voltajes esperados, datasheets) el
  modelo usa su **propia búsqueda web / conocimiento de datasheets** y luego **contrasta** con
  los datos locales de pines/nets que devuelven las herramientas. OpenBoardView no hace búsqueda
  web por sí mismo.
- Ejemplos de prompts típicos:
  - «¿qué es U1 y qué espero en el pin 1?»
  - «¿qué componentes comparten la net VCC?»
  - «obtén el pinout de U7 paginado»

## Seguridad

- Bind **solo a loopback** (`127.0.0.1`): nada desde la red.
- Se **rechaza cualquier petición con cabecera `Origin`** (HTTP `403`): defensa contra
  navegadores/CORS (no se emite ningún header CORS).
- Token opcional: si se define la variable de entorno **`OBV_MCP_TOKEN`**, toda petición debe
  incluir `Authorization: Bearer <token>`; si no, `401`.
- Herramientas **solo lectura**: no hay ninguna tool de escritura; el servidor nunca modifica el
  tablero ni las anotaciones.
- `GET /mcp` devuelve `405` (solo se aceptan `POST`).

## Limitaciones (versión básica)

- Solo handshake MCP **clásico**; no hay modo stateless `2026-07-28` ni `server/discover`
  (devuelve error `-32601` → OpenCode hace fallback automáticamente; aun así se recomienda
  configurar `protocol: "legacy"` explícitamente).
- Sin **resources** ni **prompts** MCP (los listados se devuelven vacíos).
- La aplicación **no hace búsqueda web** por sí misma; la búsqueda la hace el modelo del harness.
- El snapshot de selección/estado se refresca mientras la UI renderiza frames; puede haber un
  pequeño retardo entre un cambio visual y lo que devuelve el servidor.
- Las anotaciones y la selección son **solo lectura** desde MCP.

## Pruebas

`tests/mcp/mcp_smoke_test.py` (Python 3, solo biblioteca estándar) ejercita `initialize`,
`ping`, `tools/list`, las 8 herramientas, paginación, casos de error y seguridad HTTP (405 en
GET, 403 con `Origin` externo):

```bash
# Con OpenBoardView en ejecución y una placa de prueba cargada (fixture):
python tests/mcp/mcp_smoke_test.py [URL] [EXPECTED_BOARD_SUBSTRING]
# Por defecto: http://127.0.0.1:8737/mcp y Lenovo_T420.brd
```

Resultado de la última ejecución: **122/122 comprobaciones pasadas**
(`ALL MCP SMOKE TESTS PASSED`), incluyendo `refdes_class`/`refdes_hint` para `U1` y `R1`.

## Archivos añadidos / modificados

| Archivo | Rol |
|---|---|
| `src/openboardview/MCP/McpBridge.h/.cpp` | Snapshot en memoria del tablero y estado vivo (selección, resaltados, cara/rotación, pestañas, búsqueda, anotaciones). |
| `src/openboardview/MCP/McpTools.h/.cpp` | Catálogo y despacho de las 8 herramientas MCP (esquemas y salidas JSON compactas/paginadas). |
| `src/openboardview/MCP/McpServer.h/.cpp` | Servidor HTTP en hilo propio, Streamable HTTP `POST /mcp`, seguridad (loopback, `Origin`, `OBV_MCP_TOKEN`). |
| `src/openboardview/third_party/json.hpp` | nlohmann/json 3.11.3 (serialización JSON). |
| `Config` / `GUI/Preferences/Program.cpp` / `I18n` / `BoardView` / `main_opengl.cpp` / `CMakeLists.txt` | Preferencias `mcpEnabled`/`mcpPort` (con toggle y puerto en Program Preferences), textos traducidos, integración del ciclo de vida del servidor, nuevos fuentes en CMake. |
| `tests/mcp/*` | `mcp_smoke_test.py` + README de la prueba de humo. |
| `opencode.json` (workspace, `C:\Users\Midergo\OpenCode\Open Boardview\`) | Configuración local de OpenCode apuntando al servidor (`protocol: "legacy"`). |