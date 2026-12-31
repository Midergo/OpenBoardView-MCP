# Patrones de pinout y familias (referencia única)

## 1. Vocabulario de pines

| Señal | Significado | Pista de conexión |
|---|---|---|
| VIN / PVIN / VDD | Entrada de potencia | Riel principal (`+3.3V_BUS`, `+5V`, `+12V`) |
| SW / PHASE / LX | Nodo de conmutación | Va a inductor y a C de bootstrap |
| BST / BOOT | Bootstrap MOSFET alto | C (~0.1 µF) entre BST y SW |
| VCC / PVCC / VDRV | Polarización / driver | C (1 µF) a GND; a veces R de 1 Ω desde riel |
| FB / VSEN / FBG | Realimentación de tensión | Divisor desde VOUT o sensado diferencial remoto |
| CS / ILIM / TRIP | Límite de corriente | R a AGND |
| MODE / FREQ / RT / ROSC | Modo / frecuencia | R a AGND o VCC (en NCP5230: `ROSC/EN`, jalar a GND deshabilita) |
| EN | Habilitación | Pull-up/pull-down o net `*_EN` |
| PGOOD / PG / POK / PWROK | Estado de potencia (open-drain) | Pull-up a riel; `#` o `_L` = activo en bajo |
| TRK / REF / SS | Arranque suave / tracking | C a AGND/RGND |
| AGND / RGND vs PGND / GND | Tierra de control vs potencia | Redes separadas; PGND suele unir varios pines |
| COMP / CSCOMP / CSSUM / DROOP | Compensación / load-line | Red R/C; no hace falta trazarla para el rol |
| PWM1…PWMx | Salidas de fase (controlador) | Van a DrMOS/driver; si mueren en R/TP = fase no usada |
| SVD / SVC / SVT | SVI2 (VID dinámico) | Hacia GPU/CPU (`*_VR`) |
| SCL / SDA | I²C / SMBus | Pull-ups a 3.3 V |
| DRON | Habilitación de driver | Controlador → DrMOS |

## 2. ICs de potencia

- **Buck sincrónico integrado (monolítico):** SW/PHASE → L → VOUT; BST con C a SW; VCC con C a GND; FB con divisor; EN y PGOOD. En boardview genérico (`EU300`, `U303`, `U309`, 23 pines): pines repetidos de VIN, `_PHASE` (SW) hacia inductor externo y GND, más EN, PGOOD con pull-up y red R/C de control. Familias frecuentes para `PEX_VDD`/`5V`/`1V8`/`0.75V`: `AOZ2261`, `GS9230`, `GS7256`, `GS7260`, `RT7296`, `NCP5230`.
- **Buck-boost sincrónico (4 switches, 1 inductor):** el inductor va **entre SW1 y SW2** (no de SW a VOUT), con `BST1/BST2`, `VIN`, `OUT`, `EN`, `PGOOD`, `PSI`; integra los 4 MOSFETs y puede regular VOUT por encima o debajo de VIN (p. ej. MP28168, salida 5 V desde 12 V).
- **Controlador VRM (multi-rail/multifase):** sin SW ni inductor propio; tiene `PWMx`, SVI2 (`SVD/SVC`), I²C, `FB/CS/DROOP`, `PGOOD/OCP#/PWROK` (familias frecuentes: `uP9512`/`uP9529` en NVIDIA `NVVDD`/`MSVDD`; `MP2856`/`MP2857`, `IR35217`, `NCP81022` en AMD). Ruta exprés: seguir cada `PWMx` → DrMOS/driver → `SW/PHx` → inductor → riel. Fases activas: `PWMx` por R serie 0 Ω hacia `*_PWMIN`/driver; `PWMx` solo a R de terminación a GND o TP = fase no usada. Un mismo `PWMx` puede repartirse por varias R 0 Ω hacia dos drivers/MOSFETs en paralelo (sub-fases, p. ej. `PH1` y `PH1A`): contar etapas de potencia, no solo canales PWM. El nº de canales PWM del datasheet no equivale a fases montadas: confirmar con nets `*_PHn`/`*_GL_PHn`. En NVIDIA, los controladores OpenVReg (p. ej. uP1666Q, 2/1 fases) usan `PWMVID`/`VID`, `PSI`, `REFIN/VREF/REFADJ`, `FB/VSNS`, `GNDSNS`, `OCS` y `HGATE/LGATE/PHASE/BOOT` por fase; riel típico `FBVDDQ`. No consultar rieles de salida ni lazos de compensación.
- **DrMOS / etapa de potencia:** PWM de entrada, SW de salida hacia inductor, VIN y GND repetidos; integra MOSFETs, sin FB. Las etapas modernas (Smart Power Stage, p. ej. `MP8799x`, `TDA21472`) añaden pines de telemetría `IOUT`/`IMON` (corriente), `TOUT`/`TMON` (temperatura) y `ID`/fault hacia el controlador. En un VRM suele haber varios DrMOS idénticos (uno por fase); el orden de refdes no coincide necesariamente con el nº de fase: mapear por net `PWMx`/`PHx`. Fases de un mismo VRM pueden alimentarse de rieles de 12 V distintos (p. ej. `12V_F` y `12V_PEX6_8_F1`): revisar el VIN de cada DrMOS.
- **Driver de compuertas MOSFET (dual/doubler, ej. IR3598 QFN-16):** sin MOSFETs internos ni SW a inductor; recibe `PWMx` y saca `HG1/LG1/HG2/LG2` hacia MOSFETs externos, con `BOOT1/2`, `VDRV`/`VCC` y `FUNCTION`/`MODE`. 1 PWM + 2 pares de MOSFETs = modo doubler. Variante half-bridge simple (9 pines DFN): entrada `IN`/PWM → `DRVH`/`DRVL` a compuertas de MOSFETs externos, `SWN` al nodo de conmutación, `BST`, `EN`, `VCC`; tampoco integra MOSFETs.
- **LDO:** IN, OUT, EN, ajuste/NR, GND; **sin inductor**.
  - Alta corriente doble alimentación (ej. `APL5620QBITRG`, TDFN 3×3 10p; nets `APL5620A1`): VOUT (1–3) → a veces shunt Kelvin → riel; FB (4); POK (5) con pull-up; EN (6); VIN (7–9); VCNTL (10); GND (11–12).
  - Ajustable 4 pines (SOT-223/TO-252, tipo 1117-ADJ): VIN (3), VOUT (2 y tab 4), ADJ/FB (1) con R a VOUT y R a GND. Salida típica `+5V_LDO` → fuse → `+5V_VESA`.
- **Load switch / eFuse:** IN, OUT, EN, a veces PG/ILIM/SS; **sin inductor**. En boardview genérico: varios pines IN y OUT repetidos, GND/tab, C de SS, EN y PG con pull-up, a veces con un supervisor compañero. Típico en `+VPP` de memorias GDDR6 desde `+1.8V_S5`. En formato pequeño (SOT23-5/SC70-6) con `OC*/ISET` y salida `DP_PWR*`, `DDC_5V`, `5V_VESA` o `FP_FUSE*` es un switch de corriente limitada para raíl auxiliar (no LDO), p. ej. `GS7612`/`GS7615`/`GS7616`, `uP7561`, `TPS25221`. Si en cambio tiene `DRV1/DRV2`, `CPP/CPN` (charge pump), pares `P1P/N` y `P2P/N` y `OCP/SS`, es un **controlador eFuse/hot-swap de entrada** que maneja MOSFETs externos (típico en el 12 V de entrada), no un switch integrado.

## 3. Transistores discretos (`Q`, `PQ`)

| Encapsulado | Tipo | Pinout típico / modelos frecuentes |
|---|---|---|
| SOT-23 / SOT-323 | MOSFET N o P simple | 1=G, 2=S, 3=D (`2N7002W/L`, `BSS138`, `AO3415L` canal P) |
| SOT-523 / SOT-23 | BJT NPN/PNP simple | 1=B, 2=E, 3=C (`MMBT3904`/`3906`, `MMBT2222A`; los nets suelen indicar `NPN`/`PNP`) |
| SOT-363 / SC70-6 | MOSFET dual | 1=S1, 2=G1, 3=D2, 4=S2, 5=G2, 6=D1 (canales `1↔6`, `4↔3`; ej. `2N7002DW`, `BSS138DW`) |
| SOT-363 / SC70-6 | BJT NPN dual (`Q_NPN_SC70_6`) | Par NPN en 6 pines (ej. `MMBT3904D`); típico en buffers/inversores de enable o modo |
| SOT-23-6 | MOSFET dual | Verificar datasheet (habitualmente canales `1↔6`, `3↔4`; gates 2, 5) |
| DFN / DFET 5p / MLP08 / DPAK | MOSFET de potencia N o P | G, D (tab/múltiples pines), S (ej. `QM3016AM3`, `AON7534`, `Q_FET_N/P_ENH` 5p) |

**Topologías frecuentes:**
- **Level shifter / switch de bus I²C/DDC/AUX:** MOSFET N dual (`2N7002DW`); gates a riel fijo (`+3.3V_BUS`) = level shifter bidireccional (3.3 V ↔ `+5V_VESA`); gates a señal de control (`*_MODE*`, `*_EN`, `IFPx_MODE*`) = **bus switch/aislador conmutable** (p. ej. `IFPx_AUX_CONN` ↔ `IFPx_AUX_BYP` entre DisplayPort y HDMI).
- **BJT NPN/PNP de enable / secuencia / modo:** NPN con emisor a GND y colector a `EN`/`ROSC/EN`/`PG` o señal invertida (`IFPx_MODE*`). Un par NPN dual (SC70-6) en cascada forma **doble inversor/buffer de enable** (`PS_5V_EN_Q1/Q2`), **inversor de modo de video** (`IFPx_MODE` ↔ `IFPx_MODE*`) o **protección AUX** (`DP_AUX_PROT`). Un **par complementario NPN → PNP** (`MMBT3906`) actúa como **switch *high-side* de enable** (el NPN jala la base del PNP a bajo para levantar `*_EN` hacia un controlador).
- **Power steering / balance de 12 V:** MOSFET(s) P de potencia (5p DFET) entre entradas (`12V_F`, `12V_EXT8_F1/F2`) y salida común o fase VRM (`FBVDD_PHx_VIN`), gates por `*_STEER*` o `PS_FB_PH*_Q_G`; selecciona/reparte fuentes, no regula.
- **MOSFET externo de eFuse / RTD3 (`IPS`):** MOSFET N de potencia (5p DFET) con gate `PS_IPSx_DRV*_G` y riel `12V_EXT*`/`*_RTD3`; corta o protege la entrada de 12 V controlado por el IC eFuse/hot-swap.
- **Half-bridge de potencia discreto (dual N-MOSFET en DFET/SON, 10 pines):** `VIN` repetido, `PHASE`/`SW` repetido, `UGATE`/`HGATE`, `LGATE`, `GND`; forma una fase buck junto al controlador (MOSFETs de canal N externos, sin driver integrado).
- **Switch de terminación HDMI (`*_TERM_PD_ENABLE`):** MOSFET N (SOT-323) con S a GND, D a `HDMI_PD_*` y G a `IFPx_TERM_PD_ENABLE`; activa la terminación a GND en modo HDMI.
- **Detección de cable PCIe 6/8-pin (`INPUT_EXT*_DT*` / `INPUT_PRESENT`):** MOSFET N o BJT NPN con S/E a GND sensando la presencia del conector auxiliar de 12 V.
- **Descarga de salida (discharge switch):** MOSFET N con S a GND, D a `*_DIS`/`*_PD_DIS` del riel y G desde `*_DISCHARGE_CTRL`; descarga los capacitores del riel al deshabilitarlo.
- **Load switch / driver / inversor:** MOSFET con S en riel o GND, D a carga o señal con pull-up, G desde señal lógica. En MOSFET dual (`2N7002DW`) con ambos S a GND y ambos D unidos al cátodo de un LED (`SLED...`), actúa como **driver *wired-OR* de LED de alerta PCIe** (ej. `MCUPSU_SENSE_*` o `ITE_EXT*_ISSUE_LED`).

## 4. Analógicos, lógica y control

| Familia | Pistas de nets / encapsulado | Pinout / notas |
|---|---|---|
| Comparador 5p (LMV331, TSOP-5) | `*_HOT#`/`*_FAULT#`/`*_OC#`; 1 entrada divisor umbral, otra sensor NTC | 1=IN+, 2=GND, 3=IN−, 4=OUT (open-drain, pull-up), 5=VCC |
| Supervisor de voltaje / Reset IC (3–4p, ej. `RT9818E`) | Riel `3V3`/`1V8`/`5V` en `VDD`, salida `RESET#`/`POK`/`PWRGD` con pull-up | SOT-23 / SC-70; vigila umbral de tensión de un riel y habilita/resetea la secuencia siguiente |
| Op-amp 5p | Señales lineales, realimentación R/C | Suele ser 1=OUT, 2=V−, 3=IN+, 4=IN−, 5=V+ (verificar) |
| Compuerta TinyLogic / 74LVC1G / M74VHC1GT08 (5/6p) | `PERST#`, `PGOOD`, `PWRBRK#`, `PWROK`, `*_EN_AND`, `*_PGOOD_AND`, reloj/reset | 5p: 1=A, 2=B, 3=GND, 4=Y, 5=VCC. 6p DFN06: 1=A, 2=B, 3=GND, 4=Y, 5=NC, 6=VCC (ver notas abajo) |
| Monoestable / one-shot (74LVC1G123, 8p) | `REXT_CEXT` (R a VCC + C a GND), disparo A/B, salida Q a LED/reset | 1=A (bajada), 2=B, 3=CLR#, 4=GND, 5=Q, 6=Cext, 7=REXT/CEXT, 8=VCC |
| Flash SPI NOR / BIOS (SO8, 8p) | `*_FLASH_CE`/`*_CS#`, `ROMSI`/`ROMSO`/`ROMSCK`, `ROMWP#` | 1=CS#, 2=SO, 3=WP#, 4=GND, 5=SI, 6=SCK, 7=HOLD#, 8=VCC. Dos (`PR_`/`SR_`) + `SW` = doble BIOS |
| Sensor térmico remoto + fan (LM96163 QFN-10) o sin fan (XSOP08) | `D+`/`D−` o `THERM_DP/DN` al GPU, alertas `*_ALERT*`/`*_OVERT*`/`THERMAL_INT`, `PWM`/`TACH` opcional, SMBus/I²C | LM96163: 1=TCRIT, 2=VDD, 3=D+, 4=D−, 5=PWM(`PWN`), 6=GND, 7=ALERT, 8=TACH, 9=SMBData, 10=SMBClk, 11=THMPAD. Variante 8p sin fan: VCC, GND, THERM_DP/DN, OVERT*, ALERT*, SDA, SCL |
| Receptor/buffer de reloj diferencial→single-ended (SOT23-5, `U...`) | Entradas `CLKH`/`CLKL` (o `INH`/`INL`) → salida `CLK_OUT`/`CLK_BUF`; VCC/GND | Convierte reloj diferencial (LVDS) a single-ended (p. ej. `PI90LV02`, MIO_REFCLK_OUT → red XTALSSIN); no es un oscilador; puede ir seguido de buffer 3-state habilitado por reset |
| Controlador USB-C / PD (CYPD5137/CCG5, QFN-40) | `CC1/2`, `CSP/CSN` VBUS, `SBU1/2`, `AUX_P/N`, `HPD`, `SWD_CLK/DATA`, `XRES` | Negocia PD, mux USB2/SBU para DP Alt Mode, protege VBUS; lleva firmware |
| MCU iluminación / control auxiliar (ASUS `SEU...`/Aura; Holtek `HT32F52241`; ITE `IT8915`) | `ENE_SCLK/SDAT`, `ARGB_CMD`, `LED*`, `*_STATE_SWITCH`, `I2C`/`SMBus`, mayoría de pines NC o hacia LEDs/fans | **No es un switch** aunque `refdes_class` lo diga; controla LEDs RGB/ARGB o funciones auxiliares, lleva firmware. En ASUS Aura, `SER...` son resistencias y `SET...` test points |
| Monitor de potencia multicanal (NCP4548/4549 QFN-32; INA3221 QFN-16) | NCP: `SH_IN_P/N1..4`, `BS_IN1..4`, `ADC_IN_P/N`. INA3221: `VIN1P/N..VIN3P/N`, `SCL/SDA`, `WARN`, `THERM_ALERT` | Miden corriente y tensión de varios rieles de entrada (12 V, 3.3 V, auxiliares) y entregan telemetría al GPU/controlador por ADC/I²C; **no regulan potencia** |
| Oscilador activo diferencial (`Y`, 6p) | `100MHZ_OUTP/N`, `REFCLKP/N`, `OSCS...` | 1/6=VCC, 2=OE/NC, 3=GND, 4=OUTP, 5=OUTN → R serie ~50–62 Ω a `REFCLKP/N` del GPU (distinto de `PCIE_REFCLK` del slot) |

**Notas de lógica TinyLogic (5/6p):**
- **Sufijos:** `08`=AND push-pull (ej. `M74VHC1GT08DFT2G`), **`09`=AND open-drain** (ej. `SN74AHC1G09`, requiere pull-up — muy común en cadenas `PGOOD`/`EN`), `32`=OR, `00`=NAND, `02`=NOR, `04`=NOT, `86`=XOR, `125`=buffer. Entradas 1/2 unidas = buffer. En 14 pines, **`74LCX11`/`MC74HC11A`** es triple AND de 3 entradas usada como agregador de `PWRGD` (`ALL_RAILS_PWR_OK`).
- **Secuencia / nivel:** en NVIDIA encadenan habilitaciones (AND exige todas; OR habilita con cualquiera, ej. `FBVDD_EN = PEXVDD_EN OR GPIO1_GC6_FB_EN`). Si `VCC` es 1V8 y la entrada viene de 3V3 actúan como **adaptador de nivel** (ej. reset PEX).
- **Variantes de buffer:** `SN74LVC1G126` (DFN6: 1=OE, 2=A, 3=GND, 4=O, 5=NC, 6=VCC) es buffer 3-state con OE activo alto (compuerta reloj con reset); `74AUP1G57GM` (DFN6 configurable) acondiciona señales como `FAN_TACH` fijando pines de config a GND/VCC.

## 5. Conectores, protección y no-IC

| Interfaz | Pares / datos | Control | Alimentación |
|---|---|---|---|
| DisplayPort | `DPx_0P/N…3P/N`, `AUXP/N_DPx` | `HPD_DPx`, `*_DONGLE_DET` | `+3.3V_DP...` (pin 20), GND entre pares |
| HDMI | `TMDS` / `CTX0…2P/N` + `CTXCP/N` | `DDC..._HDMI`, `HPD_HDMI` | `+5V_VESA` (pin 18) |
| USB-C | `TX/RX`, `DP/DM_USBC0` | `CC1/2`, `SBU1/2` | `+USBC0_VBUS` |
| PCIe power 6/8p | 3×`+12V_EXT...` | `6P_SENSE`/`8P_SENSE` (0 Ω a `SENSE_GND`), `MECn` | 2–3×GND; fuse/inductor o shunt 1 mΩ Kelvin |
| PCIe x16 edge (`MPCIE1`) | 16 lanes `PET/PER` | `PERST#` A11, `REFCLK±` A13/14, `WAKE#` B11, `CLKREQ#` B12, SMBus B5/6, `PRESENCE` | `+12V_BUS` (A2,A3,B1–B3), `+3.3V_PI` (A9,A10,B8), `+3.3V_AUX` (B10) |

- **Arreglos ESD/TVS de alta velocidad:** 10 pines en flujo (`1=10, 2=9, 4=7, 5=6`, GND `3, 8`; ej. `TPD4E05U06`/`PUSB3AB4`) sobre 2 pares diferenciales; variante USB-C D+/D− de 6 pines (`MD...`: 1=D+, 2=GND, 3=D−, 4–6=NC); y protectores individuales de **2 pines** en líneas HDMI/DP/I²C/USB (DFN1006, ej. `AZ5725`).
- **Otros elementos:**
  - `F`/`FB`: en serie en riel; `L`: en serie (en buck: SW → riel).
  - `R` de 4 pines (`mR`/`mOhm`): shunt de corriente Kelvin (`_RES+`/`_RES-`), pines 1/3 corriente, 2/4 sensado.
  - `SW`: pads `M1…` a GND; si conmuta `PR_FLASH_CE`/`SR_FLASH_CE` con `*_ROMCS#` = selector de doble BIOS.
  - `NS...`: net-tie (2 pines) o no montado; `MR/ML/MU/MY/NY` + gemelo sin prefijo = huella alterna co-localizada.
  - `MT`/`MH`/`H` (`MTG...`, pads a GND) = agujero de montaje; `FID` = fiducial; `TP`/`PAD` = punto de prueba.

## 6. Errores comunes

- Creer a ciegas en `refdes_class` (`MJ`/`ML`/`MD`/`MT` como `motor`, `EU` como `ferrite_bead`, `SQ`/`SEU` como `switch`, `PGL`/`PML` como `connector`).
- Contar huellas alternas co-localizadas (`L1002`/`ML1002`, `R325`/`MR325`, `U300`/`MU300`, `Y2`/`NY2`/`MY2`) como dos componentes en paralelo.
- Interpretar `ALT` como huella alterna sin contexto (en NVIDIA es strap `SMB_ALT_ADDR` o pin alterno).
- Tratar `AGND` como `GND` de potencia o asumir función de un net `UNNAMED...` sin ver los vecinos.
- Analizar lazos completos de FB/COMP/CS cuando solo se pide tipo y función.
- Listar rieles globales (>50 pines) o lanzar una llamada/comando separado por red.
