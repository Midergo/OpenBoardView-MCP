# MCP Smoke Test / Prueba de humo MCP

Python 3 smoke test (standard library only) for the OpenBoardView MCP server
over Streamable HTTP. It exercises `initialize`, `ping`, `tools/list`, all 8
tools, reference-designator hints (`refdes_class` / `refdes_hint`), pagination,
error cases, and HTTP security (405 on GET, 403 on foreign `Origin`).

Prueba de humo en Python 3 (solo biblioteca estándar) para el servidor MCP de
OpenBoardView vía Streamable HTTP. Evalúa `initialize`, `ping`, `tools/list`,
las 8 herramientas, paginación, casos de error y seguridad HTTP (405 en GET,
403 con `Origin` externo).

## Requirements / Requisitos

- The OpenBoardView app running with the MCP server enabled
  (default port `8737`, path `/mcp`).
- A fixture board loaded in the app whose filename contains the expected
  substring (default `Lenovo_T420.brd`), with the fixture data the test
  expects (4 pins, 3 nets, parts incl. `U1`/`R1`, net `VCC` with 2 pins).
- La aplicación OpenBoardView en ejecución con el servidor MCP activo
  (puerto `8737`, ruta `/mcp` por defecto) y una placa de prueba (fixture)
  cargada cuyo nombre contenga la subcadena esperada.

## Run / Ejecución

```bash
python tests/mcp/mcp_smoke_test.py [URL] [EXPECTED_BOARD_SUBSTRING]
```

Examples / Ejemplos:

```bash
# Defaults: http://127.0.0.1:8737/mcp and Lenovo_T420.brd
python tests/mcp/mcp_smoke_test.py

# Custom URL and fixture board filename
python tests/mcp/mcp_smoke_test.py http://127.0.0.1:8737/mcp My_Board.brd
```

Exit code 0 means every check passed (`ALL MCP SMOKE TESTS PASSED`);
any failure prints `FAIL:` lines and exits non-zero.
El código de salida 0 indica que todas las comprobaciones pasaron
(`ALL MCP SMOKE TESTS PASSED`); cualquier fallo imprime líneas `FAIL:` y
termina con código distinto de cero.