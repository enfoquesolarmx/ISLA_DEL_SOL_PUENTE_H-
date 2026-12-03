# Firmware del AUX (A2)

**Proyecto:** Isla del Sol: inversor 48 V → 127 V / 60 Hz

**Micro:** AUX (A2) de la [tarjeta de control](../../hardware/control/README.md). Se encarga de la comunicación, la interfaz y la vigilancia. Es el **maestro I2C** del enlace con el CRÍTICO (DC-017).

**Licencia:** MIT ([LICENSE.md](../../LICENSE.md))

**Por qué existe el AUX:** un solo ATmega328P no puede con todo el inversor. El SPWM ya ocupa ~29 % del CPU del CRÍTICO y el AVR no tiene prioridades entre interrupciones: el LCD, el CAN y los mensajes en el mismo micro deformarían la onda. Además, 2 KB de RAM no alcanzan para los dos trabajos. Por eso el CRÍTICO **genera la onda y protege**, y el AUX **informa y conversa** ([DC-010](../../docs/decisiones_criticas.md), [DC-017](../../docs/decisiones_criticas.md)). El enlace I2C es lo que los coordina. Justificación completa: [firmware del CRÍTICO, sección 7.3](../critico/README.md#por-qué-dos-microcontroladores-y-un-enlace-entre-ellos).

| Sketch | Qué hace | Estado |
| --- | --- | --- |
| [`ISLA_AUX_PRUEBA_I2C`](ISLA_AUX_PRUEBA_I2C/ISLA_AUX_PRUEBA_I2C.ino) | Prueba del enlace: PING cada 100 ms, lee la foto de 16 bytes del CRÍTICO, revisa el CRC-8, avisa de enlace establecido, perdido, recuperado o congelado, y libera el bus si se traba | ✅ Validado en banco (protocolo v1; ya actualizado a v2) |
| [`ISLA_AUX_PANEL`](ISLA_AUX_PANEL/LEEME.md) | **Panel:** pantalla 16×2 con una perilla `LCD_TIPO` (1 = AIP31068 de SimulIDE, 0 = PCF8574 de tienda) en I2C por software (D4/D5), botonera de 4 botones en A7, pantallas de datos, **SETUP** (B4 sostenido 3 s) con la **tecnología de batería**, enlace con el CRÍTICO como maestro | ✅ Pantalla, botonera, SETUP y batería **validados en SimulIDE**; ⏳ físico pendiente |

- **Protocolo, resultados y advertencias:** [firmware del CRÍTICO, sección 7.3](../critico/README.md#73-prueba-de-banco-del-enlace-i2c-crítico--aux-validada-2026-11-13).
- **`enlace_protocolo.h` y `perfiles_bateria.h` deben ser idénticos** en el CRÍTICO y en el AUX.
- **La carpeta se llama `auxiliar`, no `aux`:** `AUX` es un nombre reservado de Windows y no se puede descomprimir ni clonar.
- **Pines del AUX:** [mapa de pines](../../hardware/control/README.md#11-mapa-de-pines). El sketch ya deja D7 (AUX_KILL) en alto y D10 como salida.

> ⚠ **Nunca monitorear con dos laptops a la vez** (lazo de tierra). Ver la advertencia en la sección 7.3.

---

## El watchdog del AUX

**El watchdog existe en el AUX. El CRÍTICO no tiene watchdog.** Eso no es un descuido a medias: son dos micros con trabajos distintos y consecuencias distintas si se cuelgan.

Cuando el AUX se cuelga, su perro guardián lo reinicia y, **como el AUX es el maestro del bus**, al volver reabre la conversación con el CRÍTICO por sí solo — nadie tiene que intervenir. **El SPWM no se entera:** la onda se genera en el `ISR(TIMER1_OVF_vect)` del CRÍTICO, que ni se reinició ni se detuvo. La carga tampoco lo nota.

Está en `watchdog_avr.h/.cpp`, y **no lleva un solo componente**: el watchdog vive dentro del ATmega328P con su propio oscilador de 128 kHz. No ocupa un pin, no ocupa una pista y no cambia el PCB. Y lo que hace falta para que su reinicio sea seguro ya está en la tarjeta desde el principio: **`R24`**, el pull-down de 10 kΩ de EN_HW. Con cualquier micro en reset, EN_HW cae a 0 y el 74HC08 bloquea las cuatro salidas del puente ([`corte_por_hardware.md`](../../docs/corte_por_hardware.md)). No se puso para esto, pero lo cubre.

### Dónde está armado

| Sketch | Archivos | ¿Lo arma? |
| --- | --- | --- |
| [`ISLA_AUX_PANEL`](ISLA_AUX_PANEL/LEEME.md) | sí | ⚠️ **no.** El `.ino` no incluye el encabezado y nadie llama `wdt_arrancar()`. Sólo corre el salvavidas de `.init3`. Pendiente decidir si es olvido o si quedó superado |
| `ISLA_AUX_PANEL_LCD` | sí | ✅ sí, completo: arma, patea una vez al principio de `loop()`, y reporta la causa del arranque |
| `ISLA_AUX_PRUEBA_I2C_ESCLAVO` | sí | ✅ sí |

### ⚠️ Lo que NO arregla, y es lo que más importa entender

**El watchdog no destraba el bus I2C.** Si el TWI se queda agarrado a SDA, el lazo principal sigue corriendo —la máquina de estados vive en la interrupción—, así que el lazo sigue pateando al perro y **el perro nunca vence**. Son **dos seguros para dos fallas distintas**:

| Falla | Qué la rescata |
| --- | --- |
| TWI agarrado al bus, **programa vivo** | `Wire.end()` + `Wire.begin()`: baja TWEN, deja los pines en alta impedancia y suelta el bus **sin reiniciar nada** (`enlace_aux.cpp`) |
| **Programa colgado**, ya nadie corre | este watchdog |

### El plazo: un segundo, y de dónde sale

Tiene que ser más largo que el bloqueo legítimo más largo del lazo, y en el AUX **ése no es el I2C: es la escritura de EEPROM, ~3.4 ms por byte.** Guardar un perfil de batería de varios bytes puede pasar de 30 ms. Con 1 s sobra; **con 15 ms te reinicias guardando un perfil.**

### ⚠️ La trampa del cargador de arranque viejo

Tras un reinicio por watchdog el AVR **deja el watchdog prendido**: `WDRF` mantiene puesto `WDE`, y además el plazo queda en el más corto. Optiboot lo apaga al arrancar; **`ATmegaBOOT` —el que traen muchos Nano clon, el que el IDE llama «Old Bootloader»— no.** Resultado: se reinicia, el plazo vence antes de llegar a `setup()`, y la tarjeta queda en bucle de reinicio, inservible hasta reprogramarla con un programador externo.

La defensa va **antes de `main()`**, en la sección `.init3`, y el orden no es estilo: **`MCUSR` se limpia PRIMERO**, porque mientras `WDRF` esté puesto, `WDE` no se puede bajar. Eso es la hoja de datos. Por eso el `MCUSR` guardado vive en `.noinit`: en `.bss`, `.init4` lo borraría antes de que nadie lo lea.

> 📌 **Nunca patear al perro desde una interrupción.** Se patea **una sola vez**, al principio de `loop()`. Ponerlo en varios lugares —y sobre todo dentro de una ISR— esconde justamente el cuelgue que se quiere detectar.

**Detalle completo, con el razonamiento línea por línea:** el encabezado de [`watchdog_avr.h`](ISLA_AUX_PANEL/watchdog_avr.h). Decisiones relacionadas: [DC-014](../../docs/decisiones_criticas.md) (el respaldo de hardware), [DC-027](../../docs/decisiones_criticas.md) (por qué el AUX necesitaba el suyo).

---

↩ [Volver al índice del proyecto](../../README.md)
