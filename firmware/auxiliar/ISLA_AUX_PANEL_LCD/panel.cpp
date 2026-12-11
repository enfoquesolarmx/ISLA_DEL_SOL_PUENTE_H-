/*
 * =============================================================================
 *  panel.cpp  -  Isla del Sol, AUX
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */
#include "panel.h"
#include "lcd_hd44780.h"

static char quiere[PANEL_FILAS][PANEL_COLS];   /* lo que deberia mostrar */
static char muestra[PANEL_FILAS][PANEL_COLS];  /* lo que ya muestra      */

static uint16_t nPerdio = 0;
static uint16_t nChars  = 0;

/*  Donde se quedo el barrido, para repartir el trabajo entre llamadas sin
 *  empezar siempre desde arriba.
 */
static uint8_t barrF = 0, barrC = 0;

bool panel_iniciar(void)
{
  for (uint8_t f = 0; f < PANEL_FILAS; f++)
    for (uint8_t c = 0; c < PANEL_COLS; c++) { quiere[f][c] = ' '; muestra[f][c] = ' '; }

  if (!lcd_iniciar()) return false;
  lcd_limpia();          /* la pantalla queda en blanco = igual que `muestra` */
  lcd_luz(true);
  return true;
}

void panel_linea(uint8_t fila, const char *s)
{
  if (fila >= PANEL_FILAS) return;
  uint8_t c = 0;
  while (c < PANEL_COLS && s[c]) { quiere[fila][c] = s[c]; c++; }
  while (c < PANEL_COLS)         { quiere[fila][c] = ' ';  c++; }
}

void panel_invalidar(void)
{
  /*  Se ensucia el espejo con un valor imposible para que TODO se repinte.
   *  Se usa tras resincronizar: lo que la pantalla muestra ya no se sabe.
   */
  for (uint8_t f = 0; f < PANEL_FILAS; f++)
    for (uint8_t c = 0; c < PANEL_COLS; c++) muestra[f][c] = '\0';
}

uint8_t panel_atender(uint8_t tope)
{
  if (!lcd_direccion() || tope == 0) return 0;

  uint8_t escritos = 0;
  /*  Se recorren las 80 posiciones empezando donde quedo la vez pasada, para
   *  que ningun renglon se quede sin su turno si siempre hay cambios arriba.
   */
  int8_t ultF = -1;
  int8_t ultC = -1;

  for (uint16_t k = 0; k < (uint16_t)PANEL_FILAS * PANEL_COLS; k++) {
    const uint8_t f = barrF, c = barrC;

    if (++barrC >= PANEL_COLS) { barrC = 0; if (++barrF >= PANEL_FILAS) barrF = 0; }

    if (quiere[f][c] == muestra[f][c]) continue;

    /*  Sólo se reposiciona el cursor si el caracter no sigue al anterior:
     *  el HD44780 avanza solo, y cada posicionamiento cuesta otro caracter.
     */
    if (!((int8_t)f == ultF && (int8_t)c == ultC + 1)) lcd_cursor(f, c);
    lcd_dato((uint8_t)quiere[f][c]);
    muestra[f][c] = quiere[f][c];
    ultF = (int8_t)f;
    ultC = (int8_t)c;
    nChars++;

    if (++escritos >= tope) break;
  }
  return escritos;
}

void panel_vigila(uint16_t cada_ms)
{
  if (!lcd_direccion() || !lcd_sonda_sirve()) return;

  static uint32_t t = 0;
  if (millis() - t < cada_ms) return;
  t = millis();

  if (lcd_sano()) return;

  nPerdio++;
  lcd_resincroniza();
  panel_invalidar();     /* lo que la pantalla muestra ya no se sabe */
}

uint16_t panel_perdio_el_paso(void) { return nPerdio; }
uint16_t panel_caracteres(void)     { return nChars; }
