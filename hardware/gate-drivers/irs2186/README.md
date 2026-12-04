
# Módulo gate driver de medio puente H con IRS2186

**Proyecto:** Puente H — prototipo SPWM "Isla del Sol" (inversor 48 V → 127 V / 60 Hz, 1000 W; modo cargador 1 kVA)
**Módulo:** gate driver de **medio puente H** (una rama: MOSFET alto + MOSFET bajo) con bootstrap. Es el **módulo principal de producción**: bajo costo y 500 ns de tiempo muerto
**Intercambiable con:** UCC21520DW y TLP250 de trinchera (misma interfaz J1/J5, mismo firmware)
**Versión del diseño:** **V.0.1.NOV.26.J.G** — la que va serigrafiada en la placa, junto a la leyenda del tiempo muerto. **Diseño de noviembre de 2026, montaje SMD.** Primera versión fabricable: se valida en banco antes de trabajarla a fondo
**Estado:** ✅ **Verificado el 2026-12-03: DRC sin infracciones, 0 elementos no conectados y paridad esquema ↔ placa corrida.** Separación del dominio HV **medida en 0.601 mm por fuera de KiCad**, cero traslapes entre redes y los **254 extremos de pista** (30 de ellas curvas) sobre cobre de su propia red (sección 10). **Listo para fabricar** (hacen falta **2 módulos**: J10 y J9); pendiente la validación en banco
**KiCad:** archivos en formato **10.0** (`20260206` / `20260306`). **No se abren con KiCad 9**

> 📌 **La versión no cambió en diciembre, y es a propósito.** El 2026-12-02 el proyecto se convirtió de KiCad 9 a 10 y se le agregaron la clase de red `HV`, el archivo de reglas y la separación de zona de 0.6 mm. **Nada de eso cambia el diseño: cambia el formato y agrega la verificación.** El montaje SMD, las huellas y el circuito son los de noviembre. Por eso la serigrafía dice NOV.26 y dice la verdad.
>
> **Deuda conocida de la V0.1, a propósito:** el aviso de huella de D5 (serigrafía de polaridad editada, sin guardar en biblioteca) y las huellas `HandSolder` de R1/R2 mezcladas con las estándar del resto. **Ninguna afecta la fabricación**; se resuelven cuando el módulo esté validado en banco.
**Documentos relacionados:** [`docs/identificacion_dt_pin9.md`](../../../docs/identificacion_dt_pin9.md), [`docs/compensacion_adaptativa_tiempo_muerto.md`](../../../docs/compensacion_adaptativa_tiempo_muerto.md), [módulo TLP250](../tlp250-trinchera/README.md)

> Verificar los valores marcados con *(verificar)* contra el esquemático de KiCad antes de fabricar.

| Cara de componentes | Cara de soldadura |
| --- | --- |
| ![Módulo IRS2186, vista 3D superior](img/irs2186_3d_superior.png) | ![Módulo IRS2186, vista 3D inferior](img/irs2186_3d_inferior.png) |

![Esquemático del módulo IRS2186 por bloques](img/esquematico_irs2186.png)

*Esquemático por bloques (KiCad 9, hoja A4): **A** entrada J1 con R1/R2 y P9 · **B** alimentación de 15 V · **C** IRS2186 · **D** bootstrap · **E** salida J5 y NT1 · **F** reglas de firmware y compras. Cada bloque lleva su nota de diseño.*

*Izquierda: arriba, la bornera J1 de entrada (**P**9 · GND · L · GND · H); en medio, el IRS2186 (SOIC-8) con su desacoplo de 15 V (1 µF + 10 µF), la red de bootstrap (2.2 Ω 1 W + ES1D), el zener D6 de 18 V (1SMA5931BT3G), los capacitores de bootstrap (2 × 10 µF) y el electrolítico de respaldo de 15 V; abajo, el header J5 hacia el puente H (HO · VS1 · · · Gk · LO · G · 15V · llave). Derecha: la leyenda de seguridad **"ATENCIÓN: DT 500 ns MIN — VALIDAR MOSFET Y SW"**, la versión V.0.1.NOV.26.J.G y la **X** de la llave en la posición 8 de J5.*

---

## 1. Qué maneja este módulo

Cada módulo maneja **una rama** del puente H: el **MOSFET del lado alto** (HO, referido a VS, alimentado por bootstrap) y el **MOSFET del lado bajo** (LO, referido a COM).

```
            +48 V
              │
     HA ──► [MOSFET alto]          [MOSFET alto] ◄── HB
              │                         │
              ├── VS1 ──► transformador ◄── VS2 ──┤
              │                         │
     LA ──► [MOSFET bajo]          [MOSFET bajo] ◄── LB
              │                         │
             GND ───────────────────── GND
         └── módulo rama A ──┘    └── módulo rama B ──┘
```

- **El puente completo usa dos módulos iguales:** rama A (VS1) y rama B (VS2). En la rama B, "H" y "L" de J1 manejan HB y LB, y el pin "VS1" de J5 va a VS2.
- **Inversor (modulación híbrida):** rama A a **24 kHz**, rama B a **60 Hz**.
- **Cargador (unipolar):** las dos ramas a **24 kHz**.
- **Alcance:** **1 IRF100P219 por posición** (o hasta 2 IRF540N) con 500 ns. Para más carga de compuerta hace falta tótem rápido o el módulo UCC21520 (ver sección 6).

### Por qué el IRS2186

| Criterio | IRS2186 (este) | UCC21520DW | TLP250 + tótem |
| --- | --- | --- | --- |
| Costo y número de componentes | **El menor** ✓ | Medio | El mayor |
| Tiempo muerto | **500 ns** ✓ | 500 ns | 1 µs |
| Corriente de salida | 4 A / 4 A | 4 A / 6 A | ~2 A (más con tótem) |
| Aislamiento entrada / potencia | **No** (lógica referida a COM) | Sí | Sí |
| Reparación a mano | SOIC-8 | SOIC-16 ancho | DIP y TO-220 |

---

## 2. Interfaz

### 2.1 J1 — entrada, hacia la tarjeta de control (bornera de 5 terminales)

| Terminal | Señal | En este módulo |
| --- | --- | --- |
| 1 | H | HIN del IRS2186 (con 10 kΩ a GND) |
| 2 | GND | Tierra lógica = COM (trenzar con H) |
| 3 | L | LIN del IRS2186 (con 10 kΩ a GND) |
| 4 | GND | Tierra lógica = COM (trenzar con L) |
| **5** | **P9 — ID DT** | **Unido a GND** → el MCU usa **500 ns** |

- Serigrafía: "TRENZAR H Y L CON GND", etiquetas H / GND / L / GND / P9. Recomendado agregar **"OPERACION DT IRS2186=500NS"**.
- Las resistencias de 10 kΩ de HIN y LIN a GND mantienen los MOSFET apagados si la tarjeta de control no está conectada o el MCU está en reset.
- Si P9 queda con soldadura fría o cable suelto, el MCU lee 1 → **1 µs** (falla segura: funciona con más armónicos).

### 2.2 J5 — salida, hacia la tarjeta del puente H (header de 9 posiciones, 2.54 mm)

| Pin | Señal | Nota |
| --- | --- | --- |
| 1 | HO | Compuerta lado alto |
| 2 | VS1 | Fuente lado alto (nodo de conmutación) |
| 3 | — | Libre (separación del nodo conmutado) |
| 4 | GND_K | Retorno Kelvin del lado bajo |
| 5 | LO | Compuerta lado bajo |
| 6 | GND | Tierra de potencia |
| 7 | 15 V | Alimentación |
| 8 | — | **Llave mecánica:** sin pad; **quitar el pin 8 del header**; "X" en serigrafía |
| 9 | GND | Reservado (no se lee) |

### 2.3 Tierras: la entrada comparte la tierra de potencia

En el IRS2186 la lógica (HIN, LIN) va referida a **COM**, que también es el retorno del lado bajo. Por eso **el GND de J1 es la misma tierra de potencia**: el módulo no aísla la tarjeta de control.

Consecuencias y cuidados:

1. **Lazo de tierra:** el GND del cable J1 es un camino más entre la tarjeta de control y la potencia; con dos módulos (rama A y B) ya hay dos. Parte de la corriente de conmutación puede circular por esos cables.
2. **Rebote de tierra:** el di/dt del MOSFET bajo puede mover COM unos cientos de mV respecto al GND del MCU. El IRS2186 tiene umbrales de entrada de ~0.8 V / ~2.5 V *(verificar en la hoja de datos)*; con MCU a 5 V el margen es mayor.
3. **Medidas:**
   - **Par trenzado H/GND y L/GND, lo más corto posible.**
   - **Un solo punto de unión** entre tierra de control y tierra de potencia en la tarjeta del puente H (estrella), cerca de la fuente del MOSFET bajo o del shunt.
   - **Retorno de LO hacia GND_K** (Kelvin) y lógica hacia GND, unidos en un solo punto: la corriente de compuerta no debe pasar por la tierra de las entradas.
4. Si en banco aparecen disparos falsos o ruido en las entradas, los módulos **UCC21520** o **TLP250** lo eliminan por diseño (entrada aislada).

---

## 3. Circuito

### 3.1 IRS2186 (SOIC-8)

| Pin | Señal | Conexión |
| --- | --- | --- |
| 1 | HIN | J1-H, 10 kΩ a GND |
| 2 | LIN | J1-L, 10 kΩ a GND |
| 3 | COM | GND (tierra lógica y retorno del lado bajo) |
| 4 | LO | J5-5 |
| 5 | VCC | 15 V, con desacoplo a COM |
| 6 | VS | J5-2 (VS1) |
| 7 | HO | J5-1 |
| 8 | VB | VB1, nodo del bootstrap |

Verificar contra la hoja de datos de la variante comprada (IRS2186S, SOIC-8).

**Datos de la hoja de datos (Infineon IRS2186):** salida 4 A / 4 A; retardo de propagación ~170 ns típ., 250 ns máx.; diferencia entre canales ≤ 35 ns; VCC 10–20 V; offset VS hasta 600 V *(verificar)*.

### 3.2 Alimentación de 15 V (lado bajo)

- 15 V desde J5-7 a VCC, con desacoplo **10 µF + 1 µF X7R** pegados a los pines 5 y 3, más capacitor electrolítico de respaldo en la línea de 15 V *(verificar valores)*.
- **¿Por qué 15 V y no 12 V?** Más voltaje de compuerta (menor R_DS(on) y más margen de UVLO en el bootstrap de la rama de 60 Hz) dentro del rango de VCC del IRS2186 y del ±20 V de V_GS del MOSFET.

### 3.3 Bootstrap (lado alto)

```
15 V ── D5 (ES1D / ES1J) ── R9 2.2 Ω 1 W ──┬── VB1 (pin 8)
                                           ├── C2 + C9: 2 × 10 µF X7R 50 V 1206 ── VS1
                                           └── D6 zener 18 V (1SMA5931BT3G), cátodo a VB1 ── VS1
```

| Componente | Valor | Por qué |
| --- | --- | --- |
| R9 | 2.2 Ω, 1 W, **después del diodo** (entre el cátodo de D5 y VB1) | Limita el pico de recarga del bootstrap cuando VS cae a 0 V y, en esta posición, también la corriente de recuperación inversa de D5 cuando VS sube (IR Design Tip DT98-2; TI SLUA887A; patente US5969964, ya expirada). La resistencia en serie con el diodo cumple igual antes o después de él |
| D5 | ES1D (200 V) o **ES1J (600 V)** | Diodo **ultrarrápido** (no Schottky). ES1D limita el bus del módulo a ~120 V; con ES1J el límite lo ponen las separaciones del PCB (≤ 150 V) |
| C2, C9 | 2 × 10 µF X7R 50 V 1206 | Sostiene VB durante los **8.3 ms** de encendido continuo de la rama de 60 Hz. El X7R pierde capacidad con el voltaje DC: por eso dos |
| D6 | Zener 18 V (1SMA5931BT3G), cátodo a VB1 | Protege VB–VS contra picos por encima del máximo del IRS2186 |

**Reglas de firmware para el bootstrap:**
- **Precarga** de 0.5–2 ms con los lados bajos encendidos antes de arrancar el PWM.
- **Ciclo de trabajo máximo ≤ 95 %** en la rama de 24 kHz, para dejar tiempo de recarga en cada periodo.

### 3.4 Red de compuerta

Las resistencias de compuerta de cada MOSFET (arreglo R1/R2/R3) y las **10 kΩ de compuerta a fuente** están en la **tarjeta del puente H**, junto a cada MOSFET. El módulo solo entrega HO y LO.

---

## 4. Tiempo muerto: 500 ns

| Concepto | Valor |
| --- | --- |
| Diferencia de retardo entre canales del IRS2186 | ≤ 35 ns |
| Apagado del IRF100P219 en el peor caso (con la red de compuerta) | ~390 ns |
| **Piso de tiempo muerto** | **~390–425 ns → se usa 500 ns** |

- **Por qué no 1 µs siempre:** con 500 ns el 3er armónico es ~0.58 % y el THD ~0.81 %; con 1 µs, ~1.17 % y ~1.62 % (híbrida, 24 kHz, 1000 W, sin compensación).
- El tiempo muerto se aplica en **ambos flancos**, por firmware. El IRS2186 **no tiene tiempo muerto interno ni interbloqueo**: si el firmware enciende HIN y LIN a la vez, enciende los dos MOSFET.
- El MCU elige 500 ns **solo si P9 de los dos módulos está a GND** (ver `identificacion_dt_pin9.md`).

---

## 5. Layout

- **Dominio HV** (VB, VS1, HO, bootstrap, zener): **0.6 mm** al resto (regla `HV_a_LV`, IPC-2221 B2 para ≤ 150 V):
  ```
  (rule "HV_a_LV" (constraint clearance (min 0.6mm)) (condition "A.NetClass == 'HV' && B.NetClass != 'HV'"))
  ```
- Capacitores de bootstrap y zener **pegados a los pines 8 y 6** del IRS2186; desacoplo de VCC pegado a los pines 5 y 3.
- J1: P9 y las dos GND unidos a la zona de GND. Recomendado: *Thermal reliefs* en esos pads para soldar la bornera a mano sin soldaduras frías.
- J5: sin pad 8 (llave) con "X" en serigrafía.

---

## 6. Alcance: cantidad de MOSFET por posición

### 6.1 Criterio

Con 500 ns de tiempo muerto y ≤ 35 ns de diferencia entre canales del IRS2186, el **apagado del MOSFET (o de los MOSFET en paralelo) debe quedar en ~400 ns como máximo**. El tiempo de apagado crece con la **carga de compuerta total** que el IRS2186 (4 A, ~3.75 Ω equivalentes a 15 V) tiene que sacar.

Referencia: **1 × IRF100P219 (~240 nC a 15 V) → ~390 ns**. Eso fija el presupuesto en **~250 nC por posición** sin ayuda externa.

| Carga de compuerta a 15 V | IRF100P219 | IRF540N | Sin ayuda (IRS2186 solo) | Con tótem rápido (D44H11/D45H11 o ZXTC2062E6) |
| --- | --- | --- | --- | --- |
| ~100 nC | — | 1 | ✓ amplio | ✓ |
| ~200 nC | — | 2 | ✓ | ✓ |
| ~240 nC | 1 | — | ✓ **(diseño actual)** | ✓ |
| ~300 nC | — | 3 | ⚠ ~490 ns: solo con Qg típica, validar en banco | ✓ |
| ~400 nC | — | 4 | ✗ | ✓ validar en banco |
| ~480 nC | 2 | — | ✗ ~590 ns | ✓ ~280–320 ns |

*Qg a 15 V estimada: IRF100P219 ~240 nC (180 nC típ. a 10 V); IRF540N ~100 nC máx. (71 nC máx. a 10 V). Los tiempos son estimaciones con modelo RC; confirmarlos en banco.*

### 6.2 Potencia aproximada por configuración (48 V)

| MOSFET por posición | Potencia | Módulo recomendado |
| --- | --- | --- |
| **1 × IRF100P219** | **1000 W** | **IRS2186 (este)** ✓ |
| 2 × IRF100P219 | 1000 W más frío (pérdida por conducción ÷ 2 en total) | UCC21520, o IRS2186 + tótem rápido |
| 1 × IRF540N | ~300 W (cargas pequeñas: módem, celular, laptop) | IRS2186 ✓ |
| 2 × IRF540N | ~500 W | IRS2186 ✓ |
| 4 × IRF540N | ~800–1000 W | IRS2186 + tótem rápido, o UCC21520 |

Los MOSFET en paralelo deben ser **del mismo número de parte** (idealmente del mismo lote), cada uno con **su propia resistencia de compuerta** y layout simétrico. **No mezclar** IRF540N con IRF100P219 en la misma posición: con 1.7 mΩ contra 44 mΩ, el IRF100P219 lleva casi toda la corriente.

### 6.3 Si se necesitan más MOSFET que los que el IRS2186 maneja solo

1. **Usar el módulo UCC21520** (6 A de apagado, R_OL ~0.55 Ω): maneja 2 × IRF100P219 con 500 ns.
2. **Agregar al IRS2186 un tótem rápido** por canal: **D44H11/D45H11** (TO-220, 20 A pico, f_T 40–50 MHz) o **ZXTC2062E6** (SOT23-6, 20 V, 10 A pico). **No usar TIP41/42** (f_T 3 MHz: no mejora a un driver de 4 A) ni el ZXTC2061 (V_CEO 12 V < 15–18 V).
3. **PNP de descarga local por MOSFET** (solo acelera el apagado, que es el flanco crítico): emisor a la compuerta, colector a la fuente.
4. **Marcar el módulo** en la serigrafía con su alcance: "IRS2186 · 1 MOSFET/POSICION". Un IRS2186 sin tótem en un equipo de 2 MOSFET por posición declararía 500 ns (P9 a GND) **sin margen**.

### 6.4 Consumo y bootstrap con más MOSFET

- **Potencia de compuerta por canal:** Qg × V × f. Con 1 × IRF100P219 a 24 kHz: 240 nC × 15 V × 24 kHz ≈ **0.09 W**; con 2, ≈ 0.17 W. Se reparte entre el IRS2186, la red de compuerta y la R_G interna; dentro de lo que disipa el SOIC-8.
- **Bootstrap:** por pulso, ΔV = Qg / C_boot. Con 2 × 10 µF (~10–14 µF efectivos): 1 MOSFET → ~20 mV; 2 MOSFET → ~40 mV ✓.
- **Rama de 60 Hz (8.3 ms encendido):** las 10 kΩ de compuerta a fuente de la tarjeta del puente H consumen ~1.4 mA por MOSFET; con 2 MOSFET (5 kΩ) ≈ 2.8 mA → ~1.7–2.3 V de caída en los 8.3 ms, más la corriente propia del IRS2186. Verificar en banco que VB–VS1 quede con margen sobre el UVLO.

---

## 7. Validación en banco

1. **Sin MOSFET:** alimentar 15 V, verificar HO y LO con HIN/LIN en alto y bajo. Confirmar que con J1 desconectado las salidas quedan en bajo (10 kΩ).
2. **P9:** confirmar que el MCU reporta **500 ns**. Desconectar el cable P9 → debe reportar **1 µs**.
3. **Bootstrap:** medir VB–VS1 al final de los 8.3 ms de la rama de 60 Hz; debe quedar con margen sobre el UVLO del IRS2186.
4. **Tiempo muerto real:** medir en la compuerta de cada MOSFET el intervalo entre la bajada de LO y la subida de HO (y viceversa) → ≥ 500 ns.
5. **Ruido de tierra:** con carga, medir con el osciloscopio la diferencia entre GND del MCU y COM del módulo durante la conmutación; buscar disparos falsos en HIN/LIN.
6. **Armónicos:** 3er armónico ≈ 0.58 % a 1000 W sin compensación.

---

## 8. Bitácora

| Fecha | Qué se hizo | Resultado | Siguiente paso |
| --- | --- | --- | --- |
| 2026-11-03 | P9 en J1-5 unido a GND; J5 sin pad 8 con "X"; J5-9 a GND (reservado) | Módulo declara 500 ns ✓ | Serigrafía "OPERACION DT IRS2186=500NS", thermal reliefs en J1, DRC, fabricar |
| 2026-11-12 | Esquemático reordenado por bloques A–F con notas de diseño; J2 → **J1**, zener 1SMA5931B1 → **D6**, red D5-K → **VB1**; D5 con símbolo de diodo rápido (no Schottky); valores con voltaje y dieléctrico; J5-3 y J5-8 marcados sin conexión; PWR_FLAG en 15V y GND para el ERC; README corregido: R9 va **después** de D5 | Conexiones idénticas a la versión anterior (comparadas pin por pin). Referencias y nombre de red sincronizados en el PCB | En KiCad: Actualizar PCB desde esquemático (F8) para traer los valores nuevos, ERC y DRC |
| 2026-12-02 | **Cambio de versión de KiCad: 9.0 → 10.0** (`20241229`/`20250114` → `20260206`/`20260306`). **El diseño no cambia:** se agregan la clase de red `HV` (VS1, VB1, HA_OUT, Net-(D5-K)), el archivo `GATE_DRIVER_IRS2186.kicad_dru` con la regla de 0.6 mm entre el dominio HV y el resto, y la separación de zona sube de 0.5 a 0.6 mm | **DRC: 0 infracciones, 0 no conectados.** **Paridad esquema ↔ placa corrida por primera vez:** 1 aviso, el pin 8 de J5, que es la llave mecánica a propósito. Antes de la regla había **4 parejas por debajo de los 0.6 mm**, las dos peores en 0.500; al rellenar con la regla puesta subieron a **0.600**. Medido con `herramientas/mide_separacion.py`, por fuera de KiCad. Lazo de compuerta intacto en 0.250 mm | Excluir con comentario el pin 8 de J5 y el aviso de huella de D5; fabricar (**2 módulos**: J10 y J9) y validar en banco |
| 2026-12-03 | **Reruteo con pistas curvas** (KiCad 10 lo permite desde el menú): 82 pistas rectas + **30 arcos**. `15V` se asignó a la clase `HV` y **se quitó el mismo día**: no pertenece al dominio flotante y su presencia eximía de la regla a `VS1↔15V` y `VB1↔15V`. La clase queda con los **cuatro** de la frontera. Separación de zona de 15V en 0.6 mm; `zonas.min_clearance` por omisión 0.25 → 0.5 | **DRC sin infracciones.** Medido por fuera: dominio HV **0.601 mm** (pad U1.6 contra la zona de 15V: el rellenador obedeciendo su 0.6), **cero traslapes** entre redes, **254/254** extremos sobre cobre propio. **Lazo de compuerta: 1.56–3.02 nH contra 2.23–7.35 nH del ruteo a 45°** — mejoró del 30 % al 60 %, porque el recorrido paralelo bajó de 9.2–30.3 mm a 3.3–6.4 mm | Se corrigió un juicio equivocado: se había dicho que las curvas costaban el lazo, razonando con la separación y sin medir el largo. Fabricar y validar en banco |
| 2026-12-02 | **Corrección de esta misma bitácora.** El renglón anterior decía «montaje pasado a SMD» con fecha de diciembre | **Falso: el SMD ya estaba en los archivos de noviembre** — 10 piezas SMD y 3 de agujero pasado, idénticas en los dos archivos, con la misma huella en R9. En diciembre sólo se cambió la versión de KiCad y se agregó la verificación. **La serigrafía `V.0.1.NOV.26.J.G` es correcta y se queda** | — |
| | | | |

---

## 9. Referencias

- Infineon, IRS2186(4)(S)PbF datasheet.
- International Rectifier, Design Tip DT98-2, "Bootstrap component selection for control ICs".
- International Rectifier, patente US5969964 (1999, expirada): resistencia en serie con el diodo de bootstrap.
- Texas Instruments, SLUA887A, "Bootstrap circuitry selection for half-bridge configurations".
- Infineon, IRF100P219 datasheet.
- IPC-2221 (separaciones eléctricas).

---

## 10. El dominio HV: la regla que lo vigila, y la medición

> **Un DRC limpio no prueba lo que el esquemático pide; prueba lo que la regla pregunta.** Hasta el 2026-12-02 este proyecto tenía **una sola clase de red con 0.2 mm** y ningún archivo de reglas, así que el DRC salía en cero **sin comprobar nunca** los 0.6 mm que la sección 5 pide entre el dominio HV y el resto.

### La regla

`GATE_DRIVER_IRS2186.kicad_dru`, que KiCad toma solo al correr el DRC:

```
(version 1)

(rule "dominio HV contra el resto"
   (constraint clearance (min 0.6mm))
   (condition "(A.NetClass == 'HV') && (B.NetClass != 'HV')"))
```

Y la clase **`HV`** en *Configuración de la placa → Clases de red*, con **`VS1`, `VB1`, `HA_OUT` y `Net-(D5-K)`** asignadas por patrón.

> ⚠️ **La clase `HV` lleva separación de 0.2 mm, igual que `Default`.** Los 0.6 los impone **sólo** la regla, que distingue "HV contra no-HV". Si se le pusieran 0.6 a la clase, aplicaría **también entre redes HV** y marcaría el lazo de compuerta —VS1 contra HA_OUT— como violación. El criterio es de **aislamiento entre dominios**, no de separación interna.

> 🛑 **Y en la clase van los CUATRO de la frontera, ni uno más.** `15V` estuvo asignado a `HV` un rato el 2026-12-03 y **se quitó**, porque no pertenece al dominio flotante: `C3` y `C4` van 15V→GND, `U1.5` (VCC) trabaja contra `U1.3` (COM = GND), y el ánodo de `D5` es 15V. **D5 es la frontera; 15V está del lado de tierra.** Con `15V` dentro de la clase, la condición `(A.NetClass == 'HV') && (B.NetClass != 'HV')` **exime** a los pares `VS1↔15V` y `VB1↔15V` — justo los que la regla existe para vigilar. Lo mismo valdría para `LA_OUT`, que es la salida del lado bajo referida a COM. **Meter una red a la clase para que deje de salir en el reporte es ajustar el termómetro.**

### La medición, hecha por fuera de KiCad

Con [`herramientas/mide_separacion.py`](../../../herramientas/mide_separacion.py), que mide cobre contra cobre sobre el `.kicad_pcb` —pads con su forma y giro, pistas **rectas y curvas** con su ancho, vías y los polígonos rellenos de las zonas:

| Pareja | Separación |
| --- | --- |
| VS1 ↔ 15V | **0.601 mm** |
| Net-(D5-K) ↔ 15V | 0.820 mm |
| VS1 ↔ J5-3 (sin conexión) | 0.840 mm |
| HA_OUT ↔ LA_OUT | 0.865 mm |
| VB1 ↔ LA_OUT | 0.865 mm |
| (B.Cu, lo más justo de la otra cara) | 0.840 mm |

**Peor del dominio HV: 0.601 mm. Cumple.**

> 📌 **Ese 0.601 no es un pelo de suerte.** Fuimos a ver qué cobre lo produce: es el **pad U1.6 (VS1) contra la ZONA de 15V**, cuya separación propia está en **0.6 mm**. O sea que el número es **el rellenador obedeciendo su objetivo**, y el 0.0005 restante es redondeo de polígono. Se reproduce idéntico en cada relleno. No es una pista ruteada a mano que quedó rozando.

### El lazo de compuerta: lo que la separación sola no dice

El lazo del lado alto son **HA_OUT y VS1**: la salida y su retorno flotante. Entre esas dos no hay voltaje de bus sino los ~15 V de VB−VS, y el lazo conviene **de poca inductancia**.

**La separación sola no basta para juzgarlo.** La inductancia de un par de conductores paralelos es `L' = (μ₀/π)·ln(d/w)` **por unidad de largo**, con *d* de centro a centro y *w* el ancho: depende de qué tan separados van **y de cuánto corren juntos**. Medido en las dos versiones del ruteo:

| Ruteo | Separación | Largo en paralelo | **L del tramo** |
| --- | --- | --- | --- |
| A 45°, noviembre | 0.250 mm | 9.2 – 30.3 mm | **2.23 – 7.35 nH** |
| Con curvas, 2026-12-03 | 0.670 mm | 3.3 – 6.4 mm | **1.56 – 3.02 nH** |

*(El largo en paralelo se mide con una banda de 0.10 / 0.15 / 0.30 / 0.50 mm alrededor del contacto; se reportan los extremos para que se vea que la conclusión no depende de la banda.)*

**El ruteo con curvas tiene MENOS inductancia de lazo, entre 30 % y 60 % menos**, aunque los conductores vayan más separados: acortó el recorrido paralelo a poco más de un tercio, y el largo gana. En volts, con 4 A en 20 ns: **0.33 V** contra **0.45 V**.

> ⚠️ **Esto corrigió un juicio equivocado.** El 2026-12-03 se dijo que las curvas "costaban el lazo de compuerta" y "casi triplicaban su área", razonando con la separación y **sin medir el largo**. Está mal: con el largo incluido, el lazo **mejoró**. Para juzgar un lazo hay que medir `ln(d/w) × largo`, no la separación.
>
> Lo que **no** cambia es que las curvas en sí no dan nada eléctricamente a esta placa (sección 5): el flanco más rápido abarca ~75 cm de pista contra una esquina de 0.3 mm. La mejora vino de **acortar el camino** al redibujar, no de que fuera curvo.

> 📌 **Por qué el DRC no reporta nada y aun así el criterio se cumple.** La separación de zona del proyecto subió de 0.5 a **0.6 mm**: al rellenar, las zonas **retroceden solas** y la violación deja de existir en vez de reportarse. La regla trabaja **previniendo**. Eso hace que el cero del DRC sea indistinguible de "la regla no está aplicando" — por eso la medición externa no es adorno: **es lo único que separa las dos lecturas.**

### Comprobación de que la regla está viva

Si alguien toca la clase o los patrones, la regla deja de aplicar **en silencio** y el DRC sigue en cero. La forma de comprobarlo: **borrar temporalmente una red de la clase `HV` y volver a correr el DRC.** Debe aparecer una infracción. Si no aparece, la regla no está conectada.

---

## 11. Exclusiones del DRC: 20, y por qué

Un DRC limpio **con exclusiones** está limpio **a condición de que esas exclusiones sean deliberadas**. Éstas son:

| Cuántas | Tipo | Razón |
| --- | --- | --- |
| 12 | `silk_overlap` | Serigrafía encima de serigrafía, alrededor de J5. Cosmético |
| 6 | `silk_over_copper` | Serigrafía encima de cobre, mismo sector. Cosmético |
| 1 | `lib_footprint_mismatch` en **J5** | **El pad 8 se quitó a propósito: es la llave mecánica** (sección 2.2). La huella tiene 8 pads de 9 |
| 1 | `lib_footprint_mismatch` en **D6** | Serigrafía editada para marcar la polaridad del zener |

### ⚠️ Dos avisos vivos, y ninguno es un defecto

**`No se encontró pad para el pin 8 en el esquema` — huella J5.** Es la **paridad esquema ↔ placa** haciendo su trabajo: el símbolo `Conn_01x09_Socket` tiene nueve pines y la huella ocho pads. El pin 8 es la llave y no lleva red, por eso "Elementos no conectados" sigue en 0.

> 🛑 **No se arregla agregando el pad.** Si alguien "limpia" este aviso poniendo el pad 8, mata el poka-yoke: el módulo empieza a entrar al revés en J10/J9 y se queman compuertas. **El aviso se excluye con comentario, no se corrige.**

**`lib_footprint_mismatch` en D5.** La serigrafía de D5 se editó para marcar la dirección del diodo. **Pendiente de decidir:** excluir con comentario, o guardar la huella con la marca en `Isla_del_Sol.pretty` como huella del proyecto. Para una pieza polarizada que va a soldar un trinchero, lo segundo es mejor: la marca deja de ser una excepción y la heredan los demás módulos.

---


---

## 12. Lista de componentes (montaje SMD, diseño de noviembre de 2026)

| Ref | Valor | Huella | Nota |
| --- | --- | --- | --- |
| U1 | IRS2186S | `SOIC-8_3.9x4.9mm_P1.27mm` | |
| D5 | ES1D | `D_SMA` | Rápido de bootstrap, **no Schottky**. Serigrafía editada: marca de polaridad |
| D6 | 1SMA5931BT3G 18 V | `D_SMA` | Zener, cátodo a VB1. Serigrafía editada: marca de polaridad |
| **R9** | **2.2 Ω 1 W** | `R_1210_3225Metric` | ⚠️ **Un 1210 de película gruesa estándar es de 0.5 W.** Hay que pedir expresamente uno de **1 W**; si la lista dice sólo "2.2 Ω 1210", va a llegar el de 0.5 W |
| R1, R2 | 10 kΩ | `R_1206_..._HandSolder` | Pulldowns de HIN y LIN. Huella con pads alargados para soldar a mano |
| C1 | 10 µF 25 V X7R | `C_1206_3216Metric` | Desacoplo de VCC |
| C2, C9 | 10 µF 50 V X7R | `C_1206_3216Metric` | Bootstrap. **Dos, porque el X7R pierde capacidad con el voltaje de CD** |
| C4 | 1 µF 25 V X7R | `C_1206_3216Metric` | |
| C3 | 47–100 µF 25 V | `CP_Radial_D8.0mm_P3.50mm` | **Agujero pasado** |
| J1 | Bornera 5 × 3.5 mm | `PhoenixContact_SPT_1.5_5-H-3.5` | **Agujero pasado.** H · GND · L · GND · P9 |
| J5 | Header 1×09, 2.54 mm | `PinHeader_1x09_P2.54mm_Vertical` | **Agujero pasado. Sin el pad 8: es la llave mecánica** |
| NT1 | GND_K – GND | `NetTie-2_SMD_Pad0.5mm` | Une el retorno Kelvin del lado bajo con GND en un solo punto |

**14 componentes: 10 SMD, 3 de agujero pasado y el net-tie.**

> ⚠️ **R1 y R2 llevan huella `HandSolder` y el resto no.** No está mal, pero es una mezcla: si la idea es soldar todo a mano conviene emparejarlo, y si va a ensamblaje automático los pads alargados sobran. **Pendiente de decidir** — por ahora queda anotado para que no parezca descuido.

---

↩ [Volver al índice del proyecto](../../../README.md)
