/*
 * =============================================================================
 *  enlace_protocolo.h  -  Isla del Sol: protocolo I2C CRÍTICO <-> AUX
 *  ESTE ARCHIVO DEBE SER IDÉNTICO EN LOS DOS SKETCHES (CRÍTICO y AUX).
 * -----------------------------------------------------------------------------
 *  DC-017: el CRÍTICO es ESCLAVO (dirección 0x20); el AUX es el MAESTRO.
 *  El CRÍTICO nunca espera al bus: sólo responde con una "foto" ya armada.
 *
 *  COMANDO del AUX al CRÍTICO (4 bytes):
 *    [0] tipo   [1] secuencia   [2] dato   [3] CRC-8 de 0..2
 *    tipos: 0x01 PING (dato 0), cada 100 ms: latido
 *           0x02 PERFIL (dato = PerfilBateria): cambiar la tecnología de
 *                batería. También cuenta como latido. El CRÍTICO lo revisa y,
 *                si lo acepta, se ve en la foto ([3] b4-b5).
 *  ESTADO del CRÍTICO al AUX (16 bytes):
 *    [0]  versión del protocolo        [1]  secuencia de la foto
 *    [2]  eco: secuencia del último comando válido
 *    [3]  banderas: b0 SPWM activa, b1 detenida por P9, b2 línea de 50 Hz,
 *         b4-b5 tecnología de batería activa (PerfilBateria),
 *         b6 último cambio de tecnología RECHAZADO
 *    [4]  estado de P9 (EstadoP9)       [5]  tiempo muerto en cuentas
 *    [6-7]   ciclos de línea            [8-9]   lectura de A7 (P9)
 *    [10-11] amplitud máxima            [12-13] batería en décimas de V
 *    [14] estado de la batería (EstadoBateria: 0 normal, 1 aviso,
 *         2 corte bajo, 3 corte alto, 4 fuera de rango)
 *    [15] CRC-8 de 0..14
 *  Versión 2 (2026-11-15): en la v1, [12-13] era "comandos con CRC malo"
 *  y [14] estaba reservado. Los comandos malos siguen en el serie del CRÍTICO.
 *  Números de 16 bits: byte bajo primero.
 *  CRC-8 SMBus: polinomio 0x07, valor inicial 0x00.
 *
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */
#pragma once
#include <stdint.h>

constexpr uint8_t ENLACE_DIRECCION_CRITICO = 0x20;
constexpr uint8_t ENLACE_VERSION           = 3;
constexpr uint8_t ENLACE_LARGO_COMANDO     = 4;
constexpr uint8_t ENLACE_LARGO_ESTADO      = 22;

/*  LA FOTO, VERSION 3 -- 21 bytes de datos y el CRC8 al final.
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
 *    [21] CRC8 de [0..20]
 *
 *  ⚠️ POR QUE LA RED VA EN VOLTS Y EL INVERSOR EN CUENTAS. El canal de red
 *  esta calibrado (MV_POR_CUENTA_X100_RED = 52954, contra un Fluke); el del
 *  inversor NO -- su constante sigue en 0, que es como este sketch marca "sin
 *  calibrar". Mandar volts inventados seria peor que mandar la cuenta
 *  honesta. El dia que se calibre, el campo pasa a decivolts y la version
 *  sube a 4.
 *
 *  ⚠️ Cambiar de version obliga a reprogramar LOS DOS micros: los campos se
 *  recorrieron, y leerlos con el mapa viejo da numeros creibles. Para eso
 *  esta el byte [0] -- el AUX debe NEGARSE si no coincide, no interpretar.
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
