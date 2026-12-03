# Pendientes de banco

**Qué es esto:** la lista de lo que **no se puede cerrar sin hardware encendido**, en orden de prioridad. Nació el 2 de diciembre de 2026, durante la revisión de documentación que se hizo sin banco —*«la naturaleza colapsó la trinchera»*— cuando quedó claro que los pendientes estaban repartidos en siete READMEs y nadie podía ver la lista completa.

**Regla de esta lista:** cada renglón dice **qué se mide**, **con qué**, y **qué queda cerrado al medirlo**. Un pendiente que no dice cómo se comprueba no es un pendiente: es un deseo.

---

## Prioridad

| | Qué | Por qué urge |
| --- | --- | --- |
| **🔴 1** | [Terminar DC-027: el CRÍTICO de maestro del bus](#-1-el-bloqueo-de-212-ciclos-sigue-vivo-en-producción) | **Hay un defecto medido vivo en `main`** |
| 🟠 2 | [La resistencia térmica de la bobina del relé](#-2-la-resistencia-térmica-de-la-bobina-10-minutos-y-un-multímetro) | Dos documentos afirman un margen que el cálculo no sostiene |
| 🟠 3 | [El 7805 y la calibración final de los tres canales](#-3-el-7805-y-la-calibración-final) | Toda la calibración de hoy es de prototipado, con predicción falsable escrita |
| 🟡 4 | [Medir K4](#-4-medir-k4) | Bloquea la resta de alineación de DC-039 |
| 🟡 5 | [El margen de 8 ciclos de la ISR](#-5-el-margen-de-8-ciclos-de-la-isr) | Se conoce por cálculo y por un solo número observado |
| 🟡 6 | [La batería en banco](#-6-la-batería-en-banco) | Validada en SimulIDE; nunca en físico |
| ⚪ 7 | [`ISLA_AUX_PANEL` no arma su watchdog](#-7-isla_aux_panel-no-arma-su-watchdog) | Decisión, no medición |

---

## 🔴 1. El bloqueo de 212 ciclos sigue vivo en producción

**Estado: defecto medido, presente en `main`, con el arreglo ya escrito y sin usar.**

[DC-027](decisiones_criticas.md) volteó los papeles del bus el 23 de noviembre de 2026 porque **la configuración de esclavo falló en banco: perdió pasos de la onda.** El mecanismo tiene número: de esclavo, la foto de 16 bytes vive en un búfer que la interrupción puede leer en cualquier momento, así que hay que copiarla con las interrupciones apagadas — **212 ciclos**, lo que DC-027 llamó *«el bloqueo más largo de todo el sistema»*. El margen de la ISR del SPWM son **8 ciclos**. Son **26 veces el margen**, y un **32 %** del periodo de portadora con las interrupciones cerradas.

De maestro desaparece: la foto se arma en una variable local y se manda en la misma llamada, nadie más la lee, no hay carrera que proteger.

**Lo que se midió después de voltear los papeles** ([`protocolo_banco_control.md`](protocolo_banco_control.md)):

| transferencias/s | bus ocupado | pasos perdidos |
| --- | --- | --- |
| 10 (producción) | 2.6 % | **0** en 45 reportes |
| 48.4 | 12.8 % | **0** en 19 reportes |
| 192 | 49.8 % | **0** en 22 reportes |

A 192 por segundo —20× el tráfico de producción, con la mitad del lazo bloqueado— son **~528 000 periodos de portadora sin perder uno**.

### ⚠️ Pero el `.ino` nunca migró

`firmware/critico/ISLA_CRITICO/ISLA_CRITICO.ino` incluye `enlace_i2c.h` y llama `enlace_iniciar()` como **esclavo en 0x20**. Y `enlace_i2c.cpp:88` conserva el bloqueo:

```c
ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {   // la interrupción nunca ve media foto
  for (uint8_t i = 0; i < ENLACE_LARGO_ESTADO; i++) tx[i] = f[i];
}
```

`enlace_maestro.{h,cpp}` —el arreglo— está escrito y en el árbol, pero **nadie lo usa**. Se agregó al CRÍTICO sin quitar el esclavo, y los dos módulos definen los mismos seis símbolos: por eso `main` no compila.

> ⚠️ **El PR #88 borra `enlace_maestro.{h,cpp}` para que compile.** Eso hace **permanente el defecto medido**. No se debe fusionar así. La deuda es de quien lo escribió: se eligió el archivo por lo que el `.ino` usaba, sin leer qué mandaba la bitácora.

### Las dos salidas

| | Qué hacer | Qué cuesta |
| --- | --- | --- |
| **A** | #88 **conserva** el maestro y el `.ino` migra. El CRÍTICO abre el bus; el AUX pasa a **esclavo en 0x21** | El código ya existe y ya se midió. Hay que corregir al revés las menciones de «el AUX es el maestro» en el README del AUX |
| **B** | Quedarse de esclavo y **matar los 212 ciclos** con doble búfer o un contador de secuencia, para copiar sin apagar interrupciones | Código nuevo en el micro del puente, y **hay que medirlo**: hasta entonces es hipótesis |

**Lo que no es opción** es revertir DC-027 y dejarlo así: sería anotar que se eligió a sabiendas la configuración que pierde pasos de onda.

### Qué se mide en banco

Repetir las tres corridas de carga de `protocolo_banco_control.md` con `ENLACE_MS_ENTRE_ENVIOS` en 100, 20 y 5 ms, y confirmar `pasos perdidos = 0`, `PERDIDAS = 0` en el ADC y `CRC malo = 0` en los dos micros. **Cierra:** la premisa de DC-027, el camino elegido, y desbloquea #88.

---

## 🟠 2. La resistencia térmica de la bobina: 10 minutos y un multímetro

**Dos documentos afirman esto, y el cálculo no lo sostiene:**

> *«El relé de 15 V cierra con 10.25 V como máximo. Con ~14 V en la bobina tiene **casi 4 V de margen, aunque esté caliente**.»*
> — `hardware/transferencia_reles/README.md` y su `auditoria/README.md`

El voltaje de cierre **no es fijo**: la bobina es cobre, su resistencia sube con la temperatura, y como el cierre pide amperios-vuelta fijos, el voltaje de cierre sube igual. TE Connectivity da la corrección: **V₁ = V₀ × (1 + 0.003929 × (T₁ − 20))**.

Con el PTRH-1C-15S (375 Ω, cierre ≤ 10.25 V a 20 °C, 14 V aplicados), a **35 °C de ambiente tropical**:

| Caso | Bobina | V de cierre | Margen real |
| --- | --- | --- | --- |
| Frío, tarjeta a 48 °C (800 W) | 48 °C | 11.38 V | 2.62 V (19 %) |
| **Caliente, tarjeta a 48 °C** | 62–70 °C | 11.9–12.3 V | **1.7–2.1 V** |
| **Caliente, tarjeta a 63 °C** (10 A) | 76–84 °C | 12.5–12.8 V | **1.2–1.5 V (8–11 %)** |

**Nunca son 4 V.** En el peor caso son **1.2 V**. Y si el riel de 15 V cae a 14 (bobina a 13 V), el margen a 63 °C baja a **+0.34 V**.

⚠️ **El supuesto frágil es mío:** la temperatura del devanado la calculé con una resistencia térmica de bobina de **30–50 °C/W**, tomada del ejemplo de TE, no de este relé.

### Qué se mide

**Energizar un relé hasta que se estabilice y medir la resistencia de la bobina en caliente.** De R sale la temperatura del devanado con la misma fórmula, y toda esa tabla pasa de estimación a dato. Multímetro y diez minutos.

**Cierra:** si la frase de los «casi 4 V» se corrige, y con qué número. **Y se cruza con [DC-039](decisiones_criticas.md):** el arranque en caliente es el peor caso de la tabla, y es exactamente lo que hace la política de transferencia cuando la red vuelve y el relé tiene que cerrar con el devanado todavía caliente.

---

## 🟠 3. El 7805 y la calibración final

**Toda la calibración de hoy se hizo con el Nano alimentado por USB**, donde el riel de 5 V está detrás de un Schottky desde VBUS. El canal de batería **no es razonométrico** —mide contra AVCC—, así que la constante se tragó el riel caído.

**Predicción falsable, ya escrita en `bateria.h`:**

| Constante | Hoy (USB) | Debe quedar con 7805 a 5.00 V |
| --- | --- | --- |
| `BAT_DV_TOPE` | 687 | **~730** (el teórico exacto del divisor) |
| `MV_POR_CUENTA_X100_RED` | 53100 | **~56400** (+6 %) |

> 687 implica AVCC = 5.00 × 687/730 = **4.705 V**, que es justo lo que da un Nano por USB. Y 687 × 5.00/4.705 = **730 exacto**.

⚠️ **El canal de CA no debería moverse tanto**, porque el bias sale del mismo 5 V y se cancela. **Eso también es falsable:** si en la tarjeta final el de CA se mueve como el de batería, la suposición razonométrica está mal.

`SCT_AVCC_MV` se queda en 5000 por decisión del usuario, documentado como intencional.

### Qué se mide

Con el 7805 montado: **AVCC en el pin**, y recalibrar los tres canales. **Cierra:** si la diferencia era el riel (a) o el divisor real (b) — se distinguen midiendo AVCC, y DC-029 deja las dos hipótesis escritas.

---

## 🟡 4. Medir K4

Bloquea la resta de alineación de [DC-039](decisiones_criticas.md) y el tiempo total de salida. Sin ese número, la política de transferencia no puede decir cuánto tarda de verdad en soltar la red.

---

## 🟡 5. El margen de 8 ciclos de la ISR

`666 − 431 (peor entrada) − 192 (cuerpo máximo) − 35 (epílogo) = 8`. Se observó directamente una vez: `OCUPA = 579 c = 86.9 %`, y el SOBREPASO ocurrió exactamente al engancharse el PLL, cuando el cuerpo creció de 148 a 177 de promedio.

### Qué se mide

El experimento de una línea: `ENLACE_MS_ENTRE_ENVIOS` de 100 a 1000. Y el analizador lógico en **PD4 / D5 / D13**, más **A4 / A5** (el bus) y **D1** (TX). **Cierra:** si los 8 ciclos son margen real o un artefacto del peor caso sumado.

---

## 🟡 6. La batería en banco

Lectura en A3 y límites de corte para tres tecnologías, escogidas desde el SETUP y guardadas en la EEPROM. **Validado en SimulIDE; nunca en físico.**

---

## ⚪ 7. `ISLA_AUX_PANEL` no arma su watchdog

Tiene `watchdog_avr.{h,cpp}` en la carpeta, pero el `.ino` no incluye el encabezado y nadie llama `wdt_arrancar()`: sólo corre el salvavidas de `.init3`. **Es decisión, no medición:** si ese sketch quedó superado por `ISLA_AUX_PANEL_LCD`, lo que corresponde es decirlo en su LEEME, no armarle el perro. El watchdog del AUX queda documentado en [el firmware del AUX](../firmware/auxiliar/README.md) cuando entre el PR #92.

---

## Sin banco, pero pendiente

- **`pcbcheck.py` no existe.** `hardware/transferencia_reles/README.md` lo cita como el instrumento que midió las separaciones de cobre contra cobre de la versión final. El script no está en ninguna rama, así que **las 5.11 mm y las 3.00 mm no se pueden volver a medir con lo que hay en el repositorio**. O se sube, o la tabla dice con qué se midió de verdad.
- **La leyenda de la auditoría térmica contra IPC-2221.** El mapa imprime *«1.35 A/mm ≈ +20 °C (IPC-2221)»* como referencia y la tabla reporta **2.6 A/mm** con una conclusión de **+8.3 °C**. La razón es legítima —IPC supone pista larga y uniforme; la longitud de difusión térmica en 1 oz con convección natural por las dos caras es **√(k·t / 2h) = 26 mm**, y el cuello junto a C7 es más corto que eso— pero **esa frase no está escrita**, y sin ella el número más alto de la tabla parece violar el estándar que el documento cita como aval.
- **Nueve sketches de banco sin ningún documento**, cada uno de los cuales midió algo que se decidió con él.

---

↩ [Volver al índice del proyecto](../README.md)
