---
name: boardview-gpu-id
description: Identifica rápida y eficientemente cualquier elemento en tarjetas gráficas (GPUs AMD y NVIDIA) usando OpenBoardView MCP (ICs, transistores, conectores, pasivos, montaje) —tipo, función en la placa y evidencia clave— con el mínimo de consultas. Usar cuando el usuario pregunte "qué tengo seleccionado", "qué es este integrado/elemento", "qué hace Uxxx/Qxxx/Jxxx" o pida diagnosticar/resaltar bloques de una GPU.
---

# Identificación exprés de componentes en GPUs (OpenBoardView MCP)

Objetivo: pasar de la selección actual a **"qué es + qué hace en esta placa"** con la menor cantidad de llamadas posible, sin sacrificar la evidencia que sostiene la conclusión.

## 0. Filosofía y mantenimiento

**Filosofía:**
- **Rápido y basado en patrones:** determinar qué es un elemento y qué función cumple con el mínimo de consultas (y guiar visualmente en el visor con `highlight_elements`/`clear_highlights` dentro de límites sobrios cuando el usuario busque un bloque o falla).
- **No memorizar `refdes`:** lo transferible es el patrón (topología, nets, encapsulado, relaciones de pines); un mismo `refdes` en otra placa es otro componente.
- **Evidencia sobre suposiciones:** `board.path`, `mfgcode`, nets y conectividad mandan sobre prefijos o `refdes_class`.
- **PDF como apoyo opcional y portable:** confirmar con PDF exacto o similar de la misma familia buscando en carpetas circundantes a `board.path` o en la ruta del contexto (sin rutas absolutas fijas); si no hay PDF, sostener la conclusión en el boardview.
- **Mejora continua y ligera:** afinar solo con reglas generalizables nacidas de casos reales, sin catálogos de referencias y manteniendo el skill compacto.

**Mantenimiento:**
- Esta skill evoluciona con la retroalimentación del usuario y las lecciones de cada prueba.
- **Consultar siempre al usuario antes de editarla**, salvo autorización explícita en la sesión actual (no asumir autorización permanente para otras sesiones).
- Al proponer un cambio, indicar qué caso real lo motivó y qué regla se añade, corrige o elimina.

## 1. Regla de decisión y marco

| Pregunta del usuario | Qué consultar | Costo típico |
|---|---|---|
| "¿Qué es / qué tipo es?" | `get_context` (+ 1 búsqueda web si el `mfgcode` no es obvio) | 1–2 pasos |
| "¿Qué hace en esta placa?" (IC) | Lo anterior + `get_part_neighborhood` (+ `get_parts_batch`/`get_nets_batch` si falta 1 salto) | 2–3 pasos |
| "¿Qué hace este controlador VRM?" | `get_context` + `get_part_neighborhood` + `get_nets_batch` de `PWMx` → etapa → L → riel | 2–3 pasos |
| "¿Qué es este Q / transistor?" | `get_context`/`get_selection` + `get_part_neighborhood` (topología + `other_net` de pasivos) | 1–2 pasos |
| "¿Qué es este conector / F / D / L / SW…?" | `get_context`/`get_selection` + `get_part_neighborhood` (sin rieles globales) | 1–2 pasos |
| Agujero de montaje / fiducial / test pad | `get_context` (+ `get_part` si hay duda) → responder en 1 frase y parar | 1–2 pasos |
| Componente `no_assembled` / huella alterna | `get_context`/`get_selection` + `get_part` (ver `alternates` y su `relation`) → indicar que no está montado; señalar contraparte `assembled` si existe, o la función prevista de la huella si es DNI/opcional | 2 pasos |
| Diagnóstico / falta voltaje | Sumar EN, PGOOD, alimentación de control y realimentación | 5–7 pasos |

**Elegir el marco antes de investigar:**
- `U`, `PU`, `IC` → integrado (chip).
- `Q`, `PQ`, `QD` → transistor discreto (analizar por S/G/D o B/E/C y topología, no como IC).
- `J`, `P`, `CN`, `CON`, `MJ`/`PJ` (potencia) → conector; `F`/`FB` → fuse/ferrita; `D`/`ZD`/`TVS`/`MD` → diodo/ESD; `L` → inductor; `R`/`C` → pasivos; `SW` → interruptor/selector; `Y`/`X` → oscilador/cristal. **No llamar "integrado" a ninguno de estos.**
- `MT`, `MH`, `H` (`MTG...`), `FID`/`FD`, `TP`/`PAD` → mecánico/prueba, sin función eléctrica.

## 2. Flujo exprés

1. **Selección y tablero** — `tools.openboardview.get_context()` (o `POST http://127.0.0.1:8737/mcp` vía JSON-RPC si el entorno no tiene herramientas MCP nativas, agrupando varias llamadas en un solo comando). Extraer `board.path`, `refdes`, `mfgcode`, `pin_count`, `side` y `population`. En preguntas seguidas sobre la misma placa puede usarse `get_selection` (más compacto; igual verificar `board_path`). **Si `board.path` cambió, descartar toda conclusión previa.**
2. **Clasificar tipo** — usar `mfgcode` (p. ej. `PARTNUMBER SHAPE ...`).
   - Si solo trae encapsulado (`QFN050_10_3X3`, `SOT-523F_3PIN`), revisar los nombres de nets: a menudo incrustan el modelo (`..._LM96163_...`, `..._CYPD513740LQXIT_...`).
   - Si es muy corto (2–4 caracteres, p. ej. `2V`), suele ser el **código de marcaje** superior, no un número de parte: inferir tipo por pines/nets/encapsulado y confirmar modelo con PDF o marcaje físico.
   - Tampoco es número de parte una **etiqueta funcional o de tensión** del CAD (`u_drmos`, `u_pwrmtr_ncp4549`, `u_sw_load`, `u_and_2in`, `0.6v`, `3.3v`): son pistas (a veces incluyen el modelo, p. ej. `ncp4549`) y se confirman con pines/nets/PDF.
   - Si el `mfgcode` es un **código interno numérico/de BOM** sin prefijo de fabricante reconocible (p. ej. `2480152600G`, `2020046000G` en placas MSI/ODM), no buscarlo en web: revisar primero `get_part_neighborhood`; el modelo puede aparecer en cualquier pin/net con patrones del tipo `UNNAMED_*_<MODELO>_<instancia>_<pin>` (p. ej. `UNNAMED_19_74AUP1G57_I199_Y`, `UNNAMED_46_MPQ8633A_I71_BST`, `UNNAMED_33_DMN5L06K_I923_D`, incluso en MOSFETs). Confirmar el pinout con `get_part`/`get_pin` antes de concluir.
   - Si el `mfgcode` es genérico igual al refdes (`U10 SHAPE U10`), no buscar datasheet por ese texto: clasificar por pines, nets y vecinos, sin inventar modelo.
   - Si hace falta datasheet, lanzar **una** búsqueda web dirigida; si la familia es conocida, saltarla.
3. **Leer topología y nets decisivas** — preferir **`get_part_neighborhood(refdes)`** (devuelve en 1 llamada metadata, `alternates`, `global_nets` y los vecinos de todas las nets pequeñas, incluyendo `other_net` en pasivos de 2 pines para atravesar `UNNAMED_*`). En ICs de ≥16 pines o conectores/through-hole grandes (p. ej. DVI, DisplayPort, PCIe) donde falten pines/canales/nets (el tope por defecto `max_neighbors: 30` corta alfabéticamente sin avisar), pasar `max_neighbors: 80` o consultar `get_part` para ver la lista completa de `nets`; si una net desaparece por superar `max_net_pins`, consultarla con `get_net`. Si hace falta profundizar en varios vecinos o redes (o en un servidor sin `get_part_neighborhood`), agrupar `get_parts_batch`/`get_nets_batch` (o `get_part`/`get_net` con `limit: 12–25`) en **un solo paso/comando**.
   - En regulación de potencia, priorizar: **entrada (VIN) → SW/PWM → etapa/inductor → riel de salida → carga**; luego EN y PGOOD. Si en un driver/etapa la red PWM de entrada ya nombra explícitamente el riel (`VDDC_PWMx`, `MVDD_PWMx`), no perseguir nodos `UNNAMED_*` hasta el inductor salvo que se necesite ubicar la bobina o diagnosticar una falla.
   - Si el usuario pide señalar o ubicar un componente/red en pantalla (p. ej. *"¿cuál es la controladora de PEX?"*), usar **`highlight_elements`** (hasta 6 partes y 4 nets por color de rol: `target`=cian, `power`=ámbar, `control`=magenta, `signal`=lima, `fault`=coral, `info`=lavanda; con `focus_first: true` para centrar la vista; cada llamada reemplaza el lote anterior) y **`clear_highlights`** para limpiar los resaltados de IA cuando ya no hagan falta. También existen `focus_part` / `focus_net`.
4. **Reforzar con PDF si existe** — si hay PDF de esquemático del **mismo modelo/revisión** (no `Boardview(PDF)`/`BV.pdf`), confirmar o corregir tipo, pinout, población (`DNI`/`No Stuff`/`Co-Lay`), valores y notas. Si no existe del modelo/revisión exacta, usar el **PDF más similar disponible de la misma GPU/familia** (otra revisión o AIB con la misma arquitectura de referencia) para triangular modelo, pinout y patrón, indicando que es similar; sus valores/población no son prueba directa de la placa actual. Si no hay ningún PDF, indicarlo brevemente y sostener la conclusión en el patrón del boardview. En ASUS sin PDF exacto, buscar primero en los PDFs locales de ASUS de la misma familia por nets únicos (`ARGB_CMD`, `SEU001`, `6K582_STATE_SWITCH`): bloques propietarios como Aura se repiten idénticos.
5. **Responder** directo y sin periféricos irrelevantes.

## 3. Reglas de evidencia

- **Enfoque en patrones, no en referencias:** lo transferible entre placas es el patrón (topología, nets, encapsulado, relaciones de pines), no el `refdes`. El mismo `refdes` en otro `.cad` es otro componente.
- **`mfgcode` y nets mandan sobre el prefijo/`refdes_class`:** `MJ1000`, `ML1002`, `MD1523`, `MT206` pueden aparecer como `motor`, `EU300` como `ferrite_bead`, y prefijos compuestos de potencia por dominio (`P<dominio>L/C/R`, p. ej. `PGL4` = `P` power + `G` GFX + `L` inductor) pueden clasificarse como `connector` por coincidir con `P`; verificar siempre con `mfgcode` y conectividad.
- **Mismo modelo ≠ misma función:** un mismo chip puede repetirse para rieles distintos (p. ej. tres `NCP5230` para `+1.8V`, `+0.8V` y `+VDDCI_MEM`); seguir siempre hasta el riel de salida y su carga.
- **Nets de alta fanout (>50 pines):** son rieles globales (`GND`, `+3.3V_BUS`, etc.). No listarlos; consultar solo nets pequeñas (2–15 pines) que definen topología.
- **Huellas alternas / población:** `DNI`, `Do Not Install`, `DNP`, `No Stuff`/`NO_STUFF`, `OPTIONAL` = no montado u opción. Pares con prefijo `M`/`N` y mismo net/huella (`R325`/`MR325`, `L1002`/`ML1002`, `U300`/`MU300`, `Y2`/`NY2`/`MY2`) suelen ser **huellas alternas co-localizadas** (`Dual Footprint`, `Co-Lay`, `Overlap`, `Share pad`), no dos componentes en paralelo; también dos refdes normales sin prefijo M/N pueden ser huellas alternas si comparten el mismo conjunto de nets con distinto encapsulado (p. ej. `U503` DFN08 y `U504` XSOP08; `U507` DFN06 y `U508` SC70-5); o soluciones alternas de BOM si comparten el nodo de conmutación/inductor/riel aunque sus pines de control tengan nets distintos (p. ej. reguladores `U18` QFN23 y `U501` SOT23-8 en `PS_1V8_MAIN`). Verificar cuál está montado: si `get_part` devuelve `alternates` con `relation: alternate_footprint` (bbox solapado + nets compartidas + `no_assembled`/`assembled`, incluso en caras opuestas), es evidencia directa de huella alterna; si no, no afirmarla sin comprobar `population`/geometría. `has_alternates` en `search_parts`/selección solo indica que `alternates` no está vacío: confirmar siempre `relation` con `get_part`; `overlap_candidate`/`same_side_overlap` son avisos geométricos y pueden ser ruido (p. ej. conector through-hole grande solapado con una pieza pequeña de la cara opuesta como `J1800`/`Q1803`), no huella alterna. `NS...` suele ser net-tie. `ALT` es ambiguo (puede ser strap o pin alterno).
- **Shunt Kelvin de 4 pines:** `mfgcode` en `mR`/`mOhm` entre dos rieles con nets `_RES+`/`_RES-`; no es fuse ni 0 Ω común.
- **Multi-unidad en PDFs:** `U100A`/`U100B` o `U1M`/`U1N` son unidades del mismo componente físico que el boardview agrupa bajo el refdes base.
- **Refdes partido con punto final (`PU8101.`, `U100.`):** en algunos `.cad`/GenCAD (especialmente ASUS), el sufijo `.` corresponde a pads térmicos/de potencia o la cara opuesta del mismo componente físico y puede devolver `small_nets: []`; quitar el `.` y consultar también el refdes base (`PU8101`).
- **Nunca** pedir el tablero completo ni lanzar una llamada/comando separado por red.

## 4. Formato de respuesta (idioma del usuario, directo)

Responder siempre en el mismo idioma en que pregunte el usuario (p. ej. inglés si escribe en inglés, español si escribe en español).

1. **Qué es:** refdes, tipo (y modelo si consta), encapsulado/pines.
2. **Qué hace aquí:** entrada → salida → carga (o función lógica/interfaz), más EN/PGOOD si aplica.
3. **Evidencia:** 3–6 viñetas cortas `pin → red → componente`.
4. *(Opcional)* notas breves de diagnóstico o si se confirmó/no hubo PDF.

## 5. Referencias bajo demanda

- Patrones por familia, pinouts, interfaces y errores comunes: `references/patrones-pinout.md`
- Uso de PDFs de esquemáticos (búsqueda, extracción con Python, convenciones por fabricante): `references/uso-pdfs.md`

## 6. Checklist rápido

- [ ] ¿Verifiqué `board.path` y descarté datos si cambió el tablero?
- [ ] ¿Elegí el marco correcto (IC vs. Q vs. conector/pasivo vs. montaje) sin creer a ciegas en `refdes_class`?
- [ ] ¿Agrupé las llamadas MCP en un solo paso/comando y evité listar rieles globales?
- [ ] ¿Consulté solo las redes que cambian la conclusión (sin analizar lazos FB/COMP innecesarios)?
- [ ] ¿Distinguí huellas alternas (`M`/`N`, co-lay) de componentes en paralelo?
- [ ] ¿Comprobé si hay PDF del mismo modelo para reforzar, o indiqué que la conclusión es por patrón?
