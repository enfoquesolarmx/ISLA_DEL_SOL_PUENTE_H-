/*
 * =============================================================================
 *  panel.h  -  Isla del Sol, AUX: la pantalla de 20x4, pintada por diferencia
 *
 *  POR QUE NO SE REPINTA LA PANTALLA ENTERA
 *
 *  Medido el 30-nov-2026: un caracter cuesta **1739 us** y la pantalla
 *  completa **149 584 us**. Repintar los 80 caracteres en cada actualizacion
 *  seria gastar 150 ms para cambiar tres digitos.
 *
 *  Asi que hay dos arreglos de 80 bytes: lo que la pantalla **ya muestra** y
 *  lo que **deberia** mostrar. Solo se escriben los caracteres que difieren.
 *  Una actualizacion tipica son tres o cuatro digitos: ~6 ms en vez de 150.
 *
 *  ⚠️ Y UNA PRECISION que evita una preocupacion equivocada: que el lazo del
 *  AUX se bloquee pintando **no le hace nada al enlace**. El AUX es esclavo
 *  del I2C y las dos interrupciones --`alRecibir` y `alPedir`-- se atienden
 *  solas; el comando va *servido de antemano*, asi que la interrupcion
 *  siempre tiene algo listo que entregar. El LCD solo se gasta tiempo del
 *  AUX, que es el micro que puede gastarlo ([DC-010]).
 *
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */
#pragma once
#include <Arduino.h>

#define PANEL_FILAS  4
#define PANEL_COLS  20

/*  Arranca el LCD. Devuelve false si no hay pantalla: el AUX sigue atendiendo
 *  el enlace igual, nada mas sin mostrar nada.
 */
bool panel_iniciar(void);

/*  Escribe en el BUFER, no en la pantalla. Recorta a los 20 caracteres y
 *  rellena con espacios hasta el final del renglon, para que no queden restos
 *  del texto anterior.
 */
void panel_linea(uint8_t fila, const char *s);

/*  Pinta las diferencias. Escribe a lo mas `tope` caracteres por llamada, asi
 *  que un repintado completo se reparte en varias vueltas del lazo en vez de
 *  bloquear de un jalon. Devuelve cuantos escribio.
 */
uint8_t panel_atender(uint8_t tope);

/*  El vigilante del HD44780, una vez cada `cada_ms`.
 *
 *  Un falso contacto deja el contador de mitad del controlador corrido, y a
 *  partir de ahi **escribe basura para siempre aunque el cable vuelva**. Esto
 *  lo detecta leyendo su contador de direccion y lo endereza solo.
 *
 *  No corre si el adaptador no se deja leer (clones con RW a tierra): un
 *  instrumento que grita siempre ensena a ignorarlo.
 */
void panel_vigila(uint16_t cada_ms);

uint16_t panel_perdio_el_paso(void);   // veces que hubo que resincronizar
uint16_t panel_caracteres(void);       // escritos en total, para el reporte

/*  Fija el texto al valor que la pantalla ya tiene: se usa despues de
 *  resincronizar, para forzar que todo se vuelva a pintar.
 */
void panel_invalidar(void);
