# Uso de PDFs de esquemáticos como apoyo

## 1. Cuándo y dónde buscar

- **Cuándo:** tras llegar a una conclusión por patrón del boardview, para confirmarla o corregirla (parte exacta, valores, población `DNI`/`No Stuff`/`Co-Lay`, nombres de pines y notas). Si no hay PDF del modelo/revisión exacta, triangular con el **más similar de la misma GPU/familia** (otra revisión o AIB de la misma arquitectura de referencia).
- **Dónde:** buscar primero en la carpeta del tablero abierto (`board.path`) y sus **carpetas circundantes** (carpeta padre y subcarpetas hermanas), o en la **ruta de esquemáticos entregada en el contexto del agente / por el usuario**. No asumir rutas absolutas fijas en el skill.
  ```powershell
  Get-ChildItem -LiteralPath $searchRoot -Recurse -File -Filter *.pdf | Where-Object { $_.Name -match '<modelo|revisión>' }
  ```
- **No confundir:** los archivos `Boardview(PDF)` / `BV.pdf` (2 páginas, silkscreen/placement, a menudo `Allegro Design Publisher`) **no son esquemáticos**; solo ubican componentes físicamente.

## 2. Extracción rápida (Python + PyMuPDF)

```python
import fitz
doc = fitz.open(pdf_path)
for i, page in enumerate(doc):
    if "Q351" in page.get_text("text"):
        print("p", i + 1)
```

Para ver el símbolo real (especialmente en PDFs Altium/ASUS donde el texto sale desordenado), localizar el refdes con `page.get_text("words")` y renderizar un recorte a PNG:

```python
pix = page.get_pixmap(matrix=fitz.Matrix(4, 4), clip=fitz.Rect(x0-200, y0-120, x1+320, y1+180), alpha=False)
pix.save("crop.png")
```

## 3. Convenciones vistas en la colección (AMD y NVIDIA: MSI, ASUS, Gigabyte, Colorful)

- **Población:** `DNI` / `Do Not Install` (AMD/MSI/ASUS/Gigabyte), `NO_STUFF` / `No Stuff` (NVIDIA), `DNP` (MSI), `OPTIONAL`, prefijo `X_` o sufijo `/X` = no montado u opción.
- **Huellas alternas / co-lay:** `Dual Footprint`, `Co-Lay` / `PCB CO-LAYOUT`, `Overlap`, `Share pad` aplican a ICs (`OVERLAP U300 AND MU300`), shunts (`R325`/`MR325`), bobinas (`L1002`/`ML1002`), osciladores (`Y2`/`NY2`/`MY2`) y capacitores de distinto tamaño. El esquema puede dibujarlos en paralelo aunque solo se monte uno.
- **Multi-unidad:** un mismo componente físico puede aparecer dividido en `U100A`/`U100B` (lógica + alimentación), `U1M`/`U1N` (bancos del BGA) o dos veces con el mismo refdes (`U10` poder y lógica). El boardview reúne todos los pines bajo el refdes base.
- **Símbolos de hoja:** `IN`/`OUT` con números de página son enlaces entre hojas, no componentes; `NS...` como círculo de 2 pines son net-ties.
- **Shunts Kelvin:** `R...` de 4 terminales (`5mR`, `1mR`, `50mR`, `2512_2PIN_KELVIN`) con notas `KELVIN SENSE ROUTING`.
- **`ALT` es ambiguo:** puede ser opción de montaje, pin de función alterna o strap (`SMB_ALT_ADDR` en NVIDIA).
- **Páginas útiles:** pág. 1 (`TABLE OF CONTENTS` / `SYMBOL LEGEND`), hojas de reguladores (en NVIDIA/MSI suelen llevar prefijo `PS:`: `PS: NVVDD`, `PS: FBVDD`, `PS: 5V, PEX_VDD`, `PS: Shutdown and Sequencing`, `PS: Inputs, Filtering, and Monitoring`, `PS: Dynamic Power Balance`), hojas auxiliares (`MISC1`: Fan/Thermal/JTAG/GPIO; `MISC2`: ROM/XTAL/Straps), `power-up sequence`, `block diagram` y `revision history` al final.
- **Detalles de texto:** `0R`/`OR`/`0ohm` = 0 Ω; `PWN` en LM96163 es typo de `PWM`.

## 4. Precauciones

- Un PDF de **otra placa o revisión** es solo pista de arquitectura: verificar revisión (`REV 1.0` vs `1.1`/`2.0`...) e indicar siempre cuando se triangula con un PDF similar; no transferir partes, valores ni población como prueba directa de la placa actual.
- Los sufijos de revisión en nets del PDF (`_OVR4`, `_OVR3`) pueden desaparecer en el boardview: emparejar por prefijo (`PS_FBVDD_PWM1` ↔ `PS_FBVDD_PWM1_OVR4`).
