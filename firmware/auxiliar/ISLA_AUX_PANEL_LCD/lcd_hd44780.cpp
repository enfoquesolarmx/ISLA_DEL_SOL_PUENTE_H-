/*
 * =============================================================================
 *  lcd_hd44780.cpp  -  Isla del Sol, AUX
 *  Sacado del sketch de banco ISLA_AUX_PRUEBA_LCD, ya validado el 30-nov-2026.
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */
#include "lcd_hd44780.h"

/*  Mapeo del adaptador LCM1602 / PCF8574:
 *      P0=RS  P1=RW  P2=EN  P3=luz  P4..P7 = D4..D7
 */
#define LCD_RS    0x01
#define LCD_RW    0x02
#define LCD_EN    0x04
#define LCD_LUZ   0x08

static uint8_t dir  = 0;
static uint8_t luz  = LCD_LUZ;
static bool    sonda = false;

static const uint8_t FILA[4] = { 0x00, 0x40, 0x14, 0x54 };

/* ===========================================================================
 *  I2C POR SOFTWARE, COLECTOR ABIERTO DE VERDAD
 *
 *  Soltar = DDR entrada con PORT en 0: alta impedancia, la sube el pull-up del
 *  adaptador. Bajar = PORT en 0 y DDR salida.
 *
 *  El orden dentro de cada macro importa: al bajar se pone PORT en 0 ANTES de
 *  volver el pin salida, y al soltar se quita DDR ANTES de tocar PORT. Al
 *  reves el pin pasaria un instante por «salida en alto», que es justo lo que
 *  un bus de colector abierto no debe hacer nunca.
 * =========================================================================== */
#define SDA_SUELTA()  do { DDRD &= (uint8_t)~_BV(LCD_SDA_BIT); PORTD &= (uint8_t)~_BV(LCD_SDA_BIT); } while (0)
#define SDA_BAJA()    do { PORTD &= (uint8_t)~_BV(LCD_SDA_BIT); DDRD |= _BV(LCD_SDA_BIT); } while (0)
#define SDA_LEE()     ((PIND & _BV(LCD_SDA_BIT)) != 0)
#define SCL_SUELTA()  do { DDRD &= (uint8_t)~_BV(LCD_SCL_BIT); PORTD &= (uint8_t)~_BV(LCD_SCL_BIT); } while (0)
#define SCL_BAJA()    do { PORTD &= (uint8_t)~_BV(LCD_SCL_BIT); DDRD |= _BV(LCD_SCL_BIT); } while (0)
#define SCL_LEE()     ((PIND & _BV(LCD_SCL_BIT)) != 0)
#define MEDIO()       delayMicroseconds(5)

static bool scl_espera(void)
{
  for (uint8_t t = 0; t < 100; t++) { if (SCL_LEE()) return true; delayMicroseconds(1); }
  return false;   /* alguien tiene el reloj clavado */
}

static void i2c_inicia(void)
{
  SDA_SUELTA(); SCL_SUELTA(); MEDIO();
  SDA_BAJA();   MEDIO();
  SCL_BAJA();   MEDIO();
}

static void i2c_termina(void)
{
  SDA_BAJA();   MEDIO();
  SCL_SUELTA(); (void)scl_espera(); MEDIO();
  SDA_SUELTA(); MEDIO();
}

static void i2c_bit(bool b)
{
  if (b) SDA_SUELTA(); else SDA_BAJA();
  MEDIO();
  SCL_SUELTA(); (void)scl_espera(); MEDIO();
  SCL_BAJA();   MEDIO();
}

static bool i2c_escribe(uint8_t b)
{
  for (uint8_t i = 0; i < 8; i++) { i2c_bit((b & 0x80) != 0); b = (uint8_t)(b << 1); }
  SDA_SUELTA(); MEDIO();
  SCL_SUELTA(); (void)scl_espera(); MEDIO();
  const bool ack = !SDA_LEE();
  SCL_BAJA();   MEDIO();
  return ack;
}

static bool i2c_manda(uint8_t d7, uint8_t dato)
{
  i2c_inicia();
  bool ok = i2c_escribe((uint8_t)(d7 << 1));
  if (ok) ok = i2c_escribe(dato);
  i2c_termina();
  return ok;
}

static bool i2c_lee(uint8_t d7, uint8_t *dato)
{
  i2c_inicia();
  if (!i2c_escribe((uint8_t)((d7 << 1) | 1u))) { i2c_termina(); return false; }
  uint8_t b = 0;
  SDA_SUELTA();
  for (uint8_t i = 0; i < 8; i++) {
    MEDIO();
    SCL_SUELTA(); (void)scl_espera(); MEDIO();
    b = (uint8_t)((b << 1) | (SDA_LEE() ? 1u : 0u));
    SCL_BAJA();
  }
  SDA_SUELTA(); MEDIO();                 /* NACK: no queremos otro byte */
  SCL_SUELTA(); (void)scl_espera(); MEDIO();
  SCL_BAJA();   MEDIO();
  i2c_termina();
  *dato = b;
  return true;
}

/* =========================== EL HD44780 ================================== */

static void pcf(uint8_t v) { if (dir) (void)i2c_manda(dir, (uint8_t)(v | luz)); }

static void pulso(uint8_t v)
{
  pcf((uint8_t)(v | LCD_EN));
  delayMicroseconds(2);
  pcf((uint8_t)(v & (uint8_t)~LCD_EN));
  delayMicroseconds(50);
}

static void nibble(uint8_t alto, uint8_t rs)
{
  const uint8_t v = (uint8_t)((alto & 0xF0) | rs);
  pcf(v);
  pulso(v);
}

static void envia(uint8_t b, uint8_t rs)
{
  nibble((uint8_t)(b & 0xF0), rs);
  nibble((uint8_t)(b << 4), rs);
}

static void orden(uint8_t c) { envia(c, 0); }

void lcd_dato(uint8_t c) { envia(c, LCD_RS); }

void lcd_limpia(void) { orden(0x01); delay(2); }

void lcd_cursor(uint8_t fila, uint8_t col)
{
  if (fila > 3) fila = 3;
  orden((uint8_t)(0x80 | (FILA[fila] + col)));
}

void lcd_luz(bool encendida)
{
  luz = encendida ? LCD_LUZ : 0;
  pcf(0x00);
}

void lcd_resincroniza(void)
{
  nibble(0x30, 0); delay(5);
  nibble(0x30, 0); delay(5);
  nibble(0x30, 0); delay(1);
  nibble(0x20, 0); delay(1);
  orden(0x28);   /* 4 bits, 2 lineas logicas, 5x8 */
  orden(0x06);   /* el cursor avanza */
  orden(0x0C);   /* encendida, sin cursor */
}

static uint8_t lee_nibble(uint8_t rs)
{
  const uint8_t base = (uint8_t)(0xF0 | LCD_RW | rs);   /* 0xF0 suelta los datos */
  pcf(base);
  pcf((uint8_t)(base | LCD_EN));
  delayMicroseconds(2);
  uint8_t p = 0;
  (void)i2c_lee(dir, &p);
  pcf(base);
  delayMicroseconds(2);
  return (uint8_t)(p & 0xF0);
}

#define LCD_SONDA  0x07           /* fila 0, columna 7 */

bool lcd_sano(void)
{
  if (!dir) return false;
  lcd_cursor(0, LCD_SONDA);
  const uint8_t alto = lee_nibble(0);
  const uint8_t bajo = lee_nibble(0);
  const uint8_t r = (uint8_t)(alto | (bajo >> 4));
  return ((uint8_t)(r & 0x7F) == LCD_SONDA);
}

bool    lcd_sonda_sirve(void) { return sonda; }
uint8_t lcd_direccion(void)   { return dir; }

uint8_t lcd_iniciar(void)
{
  SDA_SUELTA();
  SCL_SUELTA();

  /*  Destraba un esclavo que se quedo a media palabra: nueve pulsos y stop.
   *  Si SDA sigue abajo despues, la linea esta en corto y de ahi no lo saca
   *  el software.
   */
  if (!SDA_LEE()) {
    for (uint8_t i = 0; i < 9; i++) { SCL_BAJA(); MEDIO(); SCL_SUELTA(); MEDIO(); }
    SDA_BAJA(); MEDIO(); SCL_SUELTA(); MEDIO(); SDA_SUELTA(); MEDIO();
  }

  /*  Los PCF8574 salen en 0x20..0x27 y los PCF8574A en 0x38..0x3F. */
  dir = 0;
  for (uint8_t d = 0x20; d <= 0x3F && !dir; d++) {
    if (d > 0x27 && d < 0x38) continue;
    i2c_inicia();
    const bool ack = i2c_escribe((uint8_t)(d << 1));
    i2c_termina();
    if (ack) dir = d;
  }
  if (!dir) return 0;

  delay(50);                 /* la pantalla necesita >40 ms tras el encendido */
  pcf(0x00);
  delay(10);
  lcd_resincroniza();
  lcd_limpia();

  /*  La pantalla acaba de arrancar, o sea que esta sana por construccion. Si
   *  la sonda falla AQUI, el que no sirve es el metodo de lectura -- hay
   *  clones con RW amarrado a tierra. Dos intentos, por si un tiempo apretado.
   */
  sonda = (lcd_sano() || lcd_sano());
  return dir;
}
