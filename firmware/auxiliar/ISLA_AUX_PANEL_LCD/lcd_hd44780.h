/*
 * =============================================================================
 *  lcd_hd44780.h  -  Isla del Sol, AUX: LCD 20x4 por I2C de SOFTWARE
 *
 *  Vive en D4/D5, en un bus aparte del enlace entre los dos ATmega ([DC-010]).
 *  Y no es por falta de pines: **si el LCD se cuelga, se desconecta o tiene un
 *  falso contacto, no tumba el enlace con el CRITICO.** Un periferico de
 *  adorno no puede tener el poder de callar al que protege el puente.
 *
 *  Eso obliga a escribir el I2C a mano: `Wire` solo sabe manejar el periferico
 *  de A4/A5, que aqui esta ocupado por el enlace.
 *
 *  ⚠️ QUE FALTA AUTORIZAR: DC-010 dice «D4/D5» pero no dice cual es cual. Aqui
 *     va D4 = SDA y D5 = SCL, nomas por quedar igual que A4 = SDA / A5 = SCL.
 *     Si se quiere al reves son las dos lineas de abajo.
 *
 *  MEDIDO EN BANCO el 30-nov-2026 con el adaptador PCF8574 en 0x27:
 *      un caracter            1739 us
 *      una revision de salud  3856 us
 *      una pantalla completa  149 584 us   <- 30 % del latido de 500 ms
 *
 *  Por eso el panel **nunca repinta la pantalla entera**: escribe solo los
 *  caracteres que cambiaron. Ver `panel.h`.
 *
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */
#pragma once
#include <Arduino.h>

#define LCD_SDA_BIT   4      /* D4 = PD4 */
#define LCD_SCL_BIT   5      /* D5 = PD5 */

/*  Arranca el bus, busca el adaptador y prepara el HD44780 en 4 bits.
 *  Devuelve la direccion hallada, o 0 si no contesto nadie.
 */
uint8_t lcd_iniciar(void);

/*  Direccion en uso, 0 si no hay pantalla. Con 0, todo lo demas no hace nada:
 *  el AUX tiene que seguir atendiendo el enlace aunque el LCD no exista.
 */
uint8_t lcd_direccion(void);

void lcd_limpia(void);
void lcd_cursor(uint8_t fila, uint8_t col);
void lcd_dato(uint8_t c);
void lcd_luz(bool encendida);

/*  Vuelve a poner el HD44780 en 4 bits desde cualquier estado.
 *
 *  Los tres intentos de 8 bits de la hoja de datos existen para esto: el
 *  controlador puede estar a media palabra y 0x30 lo devuelve a 8 bits desde
 *  cualquiera de los dos estados. Lo mismo que endereza un arranque endereza
 *  un tropiezo -- y un dupont flojo deja el contador de mitad corrido, con lo
 *  que la pantalla escribe basura PARA SIEMPRE aunque el contacto vuelva.
 *
 *  No limpia la pantalla a proposito: no parpadea.
 */
void lcd_resincroniza(void);

/*  Le pregunta a la pantalla si sigue en sus cinco, leyendo su contador de
 *  direccion con RW en 1. Devuelve false si perdio el paso o si el bus murio.
 *
 *  ⚠️ El ACK del I2C NO sirve para esto: quien reconoce en el bus es el
 *  PCF8574 y quien pierde el paso es el HD44780 que esta detras. El adaptador
 *  contesta perfecto mientras la pantalla escribe basura.
 */
bool lcd_sano(void);

/*  true si este adaptador se deja leer. Hay clones con RW amarrado a tierra:
 *  ahi `lcd_sano()` siempre diria que no, y el vigilante resincronizaria sin
 *  parar una pantalla perfecta. Un instrumento que grita siempre ensena a
 *  ignorarlo, asi que se valida una vez al arrancar y si falla se apaga solo.
 */
bool lcd_sonda_sirve(void);
