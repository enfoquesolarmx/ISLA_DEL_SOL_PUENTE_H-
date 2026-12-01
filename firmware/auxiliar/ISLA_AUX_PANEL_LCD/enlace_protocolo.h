/*
 * =============================================================================
 *  enlace_protocolo.h  -  Isla del Sol: protocolo I2C CRÍTICO <-> AUX
 *  ESTE ARCHIVO DEBE SER IDÉNTICO EN LOS DOS SKETCHES (CRÍTICO y AUX).
 * -----------------------------------------------------------------------------
 *  ⚠️ EN ESTE BANCO LOS PAPELES VAN AL REVÉS QUE EN PRODUCCIÓN.
 *
 *  Producción (DC-017): el CRÍTICO es ESCLAVO (0x20) y el AUX es el maestro.
 *  En ETAPA5A el CRÍTICO es el MAESTRO y EMPUJA la foto al AUX (0x21). Por eso
 *  existe `enlace_us_max()`: siendo maestro, el CRÍTICO se queda **ciego**
 *  durante toda la transferencia, y ésa es la ventana que hay que medir.
 *
 *  COMANDO del AUX al CRÍTICO (4 bytes):
 *    [0] tipo   [1] secuencia   [2] dato   [3] CRC-8 de 0..2
 *    tipos: 0x01 PING (dato 0)        0x02 PERFIL (dato = PerfilBateria)
 *
 *  Números de 16 bits: byte bajo primero.
 *  CRC-8 SMBus: polinomio 0x07, valor inicial 0x00.
 *
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */
#pragma once
#include <stdint.h>

constexpr uint8_t ENLACE_DIRECCION_CRITICO = 0x20;
constexpr uint8_t ENLACE_VERSION           = 4;
constexpr uint8_t ENLACE_LARGO_COMANDO     = 4;
constexpr uint8_t ENLACE_LARGO_ESTADO      = 30;

/*  LA FOTO, VERSIÓN 4 -- 29 bytes de datos y el CRC8 al final.
 *
 *    [0] version   [1] secuencia   [2] eco
 *    [3] banderas: b0 spwm activo  b1 detenido por P9  b2 50 Hz
 *                  b3 PINZA PRESENTE (v3)  b4-b5 perfil  b6 rechazado
 *    [4] estado P9    [5] dt
 *    [6..7] ciclos    [8..9] ADC de P9    [10..11] amplitud max
 *    [12..13] bateria, decivolts          [14] estado de bateria
 *    [15..16] RED, DECIVOLTS              <- v3
 *    [17..18] INVERSOR, CUENTAS CRUDAS    <- v3
 *    [19..20] CORRIENTE, mA               <- v3
 *    [21..22] ISR SOBREPASOS              <- v4
 *    [23..24] ISR LATENCIA MAX, CICLOS    <- v4
 *    [25..26] ADC PERDIDAS                <- v4
 *    [27..28] ENLACE US MAX               <- v4
 *    [29] CRC8 de [0..28]
 *
 *  LOS CUATRO CAMPOS DE LA v4 SON EL INSTRUMENTO DE LA CACERÍA
 *
 *    [21..22] SOBREPASOS. **Tiene que ser 0, exacto, sin umbral.** El AVR
 *      limpia TOV1 al entrar a la ISR; si al salir está puesto otra vez, hubo
 *      un segundo desborde mientras estábamos adentro y **se perdió una
 *      actualización de OCR**. Eso no es una estadística, es un defecto de la
 *      onda. Cualquier valor distinto de 0 condena la corrida.
 *
 *    [23..24] LATENCIA MÁXIMA de entrada a la ISR, en ciclos de CPU. Dos
 *      cosas sumadas: el piso fijo (vector + prólogo + traza = 43, medido y
 *      clavado) y la ESPERA, que es lo que tardó otro en soltar las
 *      interrupciones. El presupuesto del periodo es CICLOS_CPU_PERIODO =
 *      2 × TOP = **666 ciclos** a 24 kHz y 16 MHz:
 *          43        el piso, con el sistema en calma
 *          52        el PROMEDIO medido en banco el 1-dic (`entrada=43/52/…`)
 *          380-431   el peor caso DE CADA SEGUNDO, medido el 1-dic
 *          666       más que esto ES un sobrepaso, y lo cuenta [21..22]
 *      Se guarda DENTRO de la ISR a propósito: el histograma del lazo sólo
 *      recoge una muestra por vuelta y durante una transferencia de I2C el
 *      lazo está detenido, así que **no ve las ~108 ISR de esa ventana** --
 *      justo las peores. Por eso el histograma reporta `>220=0` mientras el
 *      máximo de adentro dice 431.
 *
 *      ⚠️ ARRIBA DE 333 ESTE NÚMERO ES UN PISO, NO UNA MEDICIÓN. TCNT1 vive
 *      en [0,333] y además BAJA; `SPWM_TCNT_DIR` desdobla la rampa leyéndolo
 *      dos veces, lo que lleva el alcance a 666, pero pasando 333 el
 *      desdoblado ya no se puede verificar contra un piso conocido. El
 *      firmware lo avisa solo: `!! entrada=387 cerca de TOP=333: el
 *      instrumento pierde margen`. Un 431 significa «al menos 431». Para el
 *      número real está el pin de traza y el analizador lógico, cuya base de
 *      tiempo no da la vuelta en 333. Para eso existe ese pin.
 *
 *      ⚠️ Y NO ES UN MÁXIMO DE POR VIDA EN SU ORIGEN: el reporte serial se
 *      lleva `isr_t0_max` y lo pone en cero cada segundo. Lo que viaja en la
 *      foto es un máximo propio que el lazo acumula y que nadie borra, para
 *      que el valor del LCD no dependa de si el monitor serial está abierto.
 *
 *    [25..26] PÉRDIDAS DE ADC. Disparos que cayeron con el ADC todavía
 *      ocupado. **Tiene que ser 0.** Y no es cosmético: las tres ventanas de
 *      RMS (red, inversor y pinza) cierran por CUENTA DE MUESTRAS y caen en
 *      un número entero de ciclos de línea. Una muestra perdida **corre la
 *      ventana** y el RMS deja de ser un RMS (lección de DC-026).
 *
 *    [27..28] LA VENTANA CIEGA, en µs: la transferencia de I2C más lenta que
 *      el CRÍTICO haya sufrido. Es la causa raíz candidata de los otros tres.
 *
 *  ⚠️ EL INSTRUMENTO PERTURBA LO QUE MIDE, Y HAY QUE DECIRLO.
 *     La foto pasó de 22 a 30 bytes, o sea que la ventana ciega **creció**
 *     ~0.7 ms. Eso empeora la latencia y acerca los sobrepasos. Es a
 *     propósito -- el objetivo de esta corrida es sumarle trabajo -- pero
 *     significa que estos números NO son comparables con los de la v3.
 *     El [27..28] dice exactamente cuánto creció.
 *
 *  ⚠️ LOS TRES PRIMEROS SON ACUMULADOS DESDE EL ARRANQUE y nunca se borran.
 *     Un contador que se reinicia esconde el evento que se está cazando. Para
 *     empezar una corrida limpia, se reinicia el CRÍTICO. Eso lo hace apto
 *     para dejarlo corriendo una hora y volver a ver.
 *
 *  ⚠️ POR QUÉ LA RED VA EN VOLTS Y EL INVERSOR EN CUENTAS. El canal de red
 *  está calibrado (MV_POR_CUENTA_X100_RED = 53100, contra el Handtek); el del
 *  inversor NO -- su constante sigue en 0, que es como este sketch marca "sin
 *  calibrar". Mandar volts inventados sería peor que mandar la cuenta honesta.
 *
 *  ⚠️ Cambiar de versión obliga a reprogramar LOS DOS micros: los campos se
 *  recorrieron, y leerlos con el mapa viejo da números creíbles. Para eso
 *  está el byte [0] -- el AUX debe NEGARSE si no coincide, no interpretar.
 */
constexpr uint8_t ENLACE_CMD_PING          = 0x01;
constexpr uint8_t ENLACE_CMD_PERFIL        = 0x02;

inline uint8_t enlace_crc8(const uint8_t *d, uint8_t n) {
  uint8_t crc = 0;
  while (n--) {
    crc ^= *d++;
    for (uint8_t i = 0; i < 8; i++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
  }
  return crc;
}
