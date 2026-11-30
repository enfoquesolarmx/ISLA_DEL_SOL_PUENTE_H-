/*
 * =============================================================================
 *  ISLA DEL SOL - AUX - Prueba de un LCD 20x4 con adaptador I2C
 *  Para saber si un modulo guardado cinco anos todavia sirve
 * -----------------------------------------------------------------------------
 *  QUE HACE, en orden:
 *
 *    1. **Rastrea el bus I2C** y reporta TODAS las direcciones que contesten.
 *       Con un adaptador viejo nunca se sabe cual trae: los PCF8574 salen en
 *       0x27 y los PCF8574A en 0x3F, y hay clones en todo el rango 0x20..0x27
 *       y 0x38..0x3F segun como vengan puenteados A0, A1 y A2.
 *    2. Arranca el HD44780 en modo de 4 bits por el PCF8574.
 *    3. Corre cuatro pruebas en ciclo, para que cada una descarte una cosa.
 *
 *  SIN BIBLIOTECAS. Solo `Wire`, que viene con el nucleo. Asi lo que se prueba
 *  es el fierro y no la capa de alguien mas -- y de paso queda el codigo que
 *  despues se adapta al bus por software del AUX.
 *
 * -----------------------------------------------------------------------------
 *  ANTES DE CULPAR AL MODULO
 *
 *  📌 **El primer indicio de vida no necesita codigo.** Con 5 V puestos y el
 *  contraste bien, el renglon de arriba muestra **bloques oscuros** aunque el
 *  micro no haga nada. Si ve esos bloques, el vidrio y la alimentacion estan
 *  bien y todo lo demas es software.
 *
 *  | lo que ve                   | donde esta el problema                     |
 *  | nada, pantalla limpia       | **el potenciometro de contraste** -- girelo |
 *  |                             | de tope a tope. Es la causa numero uno      |
 *  | cuadros negros y nada mas   | contraste pasado al otro lado; el vidrio OK |
 *  | ni cuadros ni luz           | alimentacion, o el adaptador                |
 *
 *  Dos cosas del adaptador: el **jumper de la luz de fondo** puesto, y que
 *  vaya a **5 V** -- a 3.3 V el contraste de un 20x4 casi nunca alcanza.
 *
 * -----------------------------------------------------------------------------
 *  CABLEADO -- en un Nano suelto, con el I2C de hardware
 *
 *      LCD/adaptador   GND   VCC   SDA   SCL
 *      Nano            GND    5V    A4    A5
 *
 *  ⚠️ Esto es SOLO para probar el modulo. En el AUX de verdad el LCD va en un
 *     **bus aparte, D4/D5 por I2C de software** (DC-010), justo para que si el
 *     LCD se cuelga o tiene un falso contacto **no tumbe el enlace entre los
 *     dos ATmega**. Una vez que sepamos que el fierro sirve, se migra.
 * =============================================================================
 */

#include <Wire.h>

/*  Mapeo del adaptador LCM1602 / PCF8574, que es el de practicamente todos:
 *      P0=RS  P1=RW  P2=EN  P3=luz  P4..P7 = D4..D7
 */
#define LCD_RS    0x01
#define LCD_RW    0x02
#define LCD_EN    0x04
#define LCD_LUZ   0x08

static uint8_t dirLcd = 0;        /* 0 = no se encontro */
static uint8_t luz    = LCD_LUZ;

/*  A4 y A5 del Nano, por numero, para poder leerlos como pines comunes
 *  ANTES de entregarlos al periferico de I2C.
 */
#define SDA_PIN  18
#define SCL_PIN  19

/*  Direcciones de las cuatro lineas de un 20x4 (HD44780 con dos mitades). */
static const uint8_t FILA[4] = { 0x00, 0x40, 0x14, 0x54 };

/* =========================================================================
 *  Capa baja
 * ========================================================================= */

static void pcf(uint8_t v)
{
  Wire.beginTransmission(dirLcd);
  Wire.write((uint8_t)(v | luz));
  Wire.endTransmission();
}

static void pulso(uint8_t v)
{
  pcf((uint8_t)(v | LCD_EN));
  delayMicroseconds(2);
  pcf((uint8_t)(v & ~LCD_EN));
  delayMicroseconds(50);
}

/*  Manda el nibble que ya viene en la parte alta del byte. */
static void nibble(uint8_t alto, uint8_t rs)
{
  const uint8_t v = (uint8_t)((alto & 0xF0) | rs);
  pcf(v);
  pulso(v);
}

static void lcd_envia(uint8_t b, uint8_t rs)
{
  nibble((uint8_t)(b & 0xF0), rs);
  nibble((uint8_t)(b << 4), rs);
}

static void lcd_orden(uint8_t c) { lcd_envia(c, 0); }
static void lcd_dato(uint8_t c)  { lcd_envia(c, LCD_RS); }

static void lcd_limpia(void) { lcd_orden(0x01); delay(2); }

static void lcd_cursor(uint8_t fila, uint8_t col)
{
  if (fila > 3) fila = 3;
  lcd_orden((uint8_t)(0x80 | (FILA[fila] + col)));
}

static void lcd_texto(const char *s)
{
  while (*s) lcd_dato((uint8_t)*s++);
}

static void lcd_texto_f(const __FlashStringHelper *s)
{
  const char *p = (const char *)s;
  char c;
  while ((c = pgm_read_byte(p++)) != 0) lcd_dato((uint8_t)c);
}

/*  La secuencia de arranque de 4 bits del HD44780. No se puede saltar ni
 *  acortar: la hoja de datos pide estos tiempos exactos porque el controlador
 *  no sabe todavia en que modo esta.
 */
static void lcd_arranca(void)
{
  delay(50);                  /* la pantalla necesita >40 ms tras el encendido */

  pcf(0x00);
  delay(10);

  nibble(0x30, 0); delay(5);      /* intento de 8 bits, 1 */
  nibble(0x30, 0); delay(5);      /* intento de 8 bits, 2 */
  nibble(0x30, 0); delay(1);      /* intento de 8 bits, 3 */
  nibble(0x20, 0); delay(1);      /* ahora si: 4 bits */

  lcd_orden(0x28);   /* 4 bits, 2 lineas logicas, matriz 5x8 */
  lcd_orden(0x08);   /* pantalla apagada */
  lcd_limpia();
  lcd_orden(0x06);   /* el cursor avanza, la pantalla no se desplaza */
  lcd_orden(0x0C);   /* pantalla encendida, sin cursor */
}

/* =========================================================================
 *  PASO 0 -- ¿HAY BUS, ANTES DE PREGUNTAR QUIEN LO HABITA?
 *
 *  Un rastreo vacio no distingue dos cosas muy distintas: que no haya modulo
 *  conectado, o que haya un modulo conectado y mudo. Esta prueba las separa,
 *  y no necesita multimetro.
 *
 *  LA IDEA: el adaptador trae sus propios resistores de subida a VCC (4.7 k
 *  tipico). El ATmega tiene los suyos, pero flojos (~30 k) y apagables. Asi
 *  que se lee cada linea DOS veces:
 *
 *    - **sin** subida interna: si la linea esta alta, la unica explicacion es
 *      que algo externo la sube -> el adaptador esta puesto Y alimentado.
 *    - **con** subida interna: si ahora sube, la linea esta libre pero sola.
 *      Si NI ASI sube, la linea esta aterrizada o en corto.
 *
 *  Tres respuestas posibles y cada una apunta a un sitio distinto:
 *
 *  | sin sub. | con sub. | donde esta el problema                            |
 *  |   alta   |   alta   | el bus esta sano: el adaptador esta ahi, con VCC. |
 *  |          |          | Si el rastreo falla, el chip es el sospechoso     |
 *  |   BAJA   |   alta   | nada externo sube la linea: el adaptador NO esta  |
 *  |          |          | alimentado, o ese hilo no llega                   |
 *  |   BAJA   |   BAJA   | la linea esta en corto a GND                      |
 * ========================================================================= */

static void diagnostico_bus(void)
{
  Serial.println(F("\n[0] Estado electrico de las dos lineas"));

  /*  Sin subida interna: lo unico que puede levantar la linea son los
   *  resistores del adaptador.
   */
  pinMode(SDA_PIN, INPUT);
  pinMode(SCL_PIN, INPUT);
  delay(5);
  const uint8_t sdaSolo = (uint8_t)digitalRead(SDA_PIN);
  const uint8_t sclSolo = (uint8_t)digitalRead(SCL_PIN);

  /*  Con subida interna (~30 k): levanta la linea aunque no haya nada
   *  conectado, salvo que este aterrizada.
   */
  pinMode(SDA_PIN, INPUT_PULLUP);
  pinMode(SCL_PIN, INPUT_PULLUP);
  delay(5);
  const uint8_t sdaInt = (uint8_t)digitalRead(SDA_PIN);
  const uint8_t sclInt = (uint8_t)digitalRead(SCL_PIN);

  Serial.print(F("    SDA (A4):  sin subida = "));
  Serial.print(sdaSolo ? F("ALTA") : F("baja"));
  Serial.print(F("   con subida = "));
  Serial.println(sdaInt ? F("ALTA") : F("baja"));

  Serial.print(F("    SCL (A5):  sin subida = "));
  Serial.print(sclSolo ? F("ALTA") : F("baja"));
  Serial.print(F("   con subida = "));
  Serial.println(sclInt ? F("ALTA") : F("baja"));

  Serial.print(F("\n    VEREDICTO: "));

  if (!sdaInt || !sclInt) {
    Serial.println(F("UNA LINEA ESTA EN CORTO A GND"));
    Serial.println(F("      Ni la subida interna la levanta. Revise si un"));
    Serial.println(F("      hilo de SDA o SCL se fue al pin de GND, y si el"));
    Serial.println(F("      adaptador no tiene una soldadura puenteada."));
    Serial.println(F("      Desconecte el modulo: si la linea sube sola,"));
    Serial.println(F("      el corto esta en el modulo o en el cable."));
  }
  else if (sdaSolo && sclSolo) {
    Serial.println(F("EL BUS ESTA SANO -- hay subidas externas"));
    Serial.println(F("      Las dos lineas estan altas sin ayuda del micro,"));
    Serial.println(F("      asi que el adaptador esta puesto y CON VCC."));
    Serial.println(F("      Si el rastreo de abajo no encuentra a nadie, el"));
    Serial.println(F("      sospechoso es el PCF8574 mismo, no el cableado."));
  }
  else if (!sdaSolo && !sclSolo) {
    Serial.println(F("NO HAY NADA EXTERNO EN EL BUS"));
    Serial.println(F("      Ninguna de las dos lineas sube sola, y el"));
    Serial.println(F("      adaptador deberia subirlas con sus 4.7 k. Lo"));
    Serial.println(F("      mas probable, en este orden:"));
    Serial.println(F("        1. el adaptador NO tiene 5 V -- mida entre su"));
    Serial.println(F("           VCC y su GND; si ahi no hay 5 V, nada mas"));
    Serial.println(F("           importa"));
    Serial.println(F("        2. el GND no es comun entre Nano y adaptador"));
    Serial.println(F("        3. la tablilla I2C viene SUELTA del LCD -- en"));
    Serial.println(F("           muchos modulos viejos hay que soldar sus 16"));
    Serial.println(F("           pines, y apoyada no hace contacto"));
    Serial.println(F("        4. los hilos de SDA y SCL no llegan"));
  }
  else {
    Serial.println(F("SOLO UNA LINEA TIENE SUBIDA EXTERNA"));
    Serial.print(F("      La que falta es "));
    Serial.println(sdaSolo ? F("SCL (A5)") : F("SDA (A4)"));
    Serial.println(F("      Un hilo llega y el otro no. Casi siempre es ese"));
    Serial.println(F("      hilo flojo, o SDA y SCL cruzados con otro pin."));
  }

  /*  Se sueltan los dos pines antes de entregarlos al periferico de I2C:
   *  dejar la subida interna puesta no estorba, pero es mejor que el bus
   *  quede exactamente como lo espera `Wire`.
   */
  pinMode(SDA_PIN, INPUT);
  pinMode(SCL_PIN, INPUT);
}

/* =========================================================================
 *  Rastreo del bus
 * ========================================================================= */

static uint8_t rastrea(void)
{
  uint8_t hallada = 0, cuantas = 0;

  Serial.println(F("\n[1] Rastreo del bus I2C"));

  for (uint8_t d = 1; d < 127; d++) {
    Wire.beginTransmission(d);
    if (Wire.endTransmission() == 0) {
      cuantas++;
      Serial.print(F("    contesta 0x"));
      if (d < 0x10) Serial.print('0');
      Serial.print(d, HEX);

      if (d >= 0x20 && d <= 0x27) {
        Serial.print(F("   <- PCF8574, tipico de estos adaptadores"));
        if (!hallada) hallada = d;
      } else if (d >= 0x38 && d <= 0x3F) {
        Serial.print(F("   <- PCF8574A, tipico de estos adaptadores"));
        if (!hallada) hallada = d;
      }
      Serial.println();
    }
  }

  if (cuantas == 0) {
    Serial.println(F("    NADIE CONTESTA."));
    Serial.println(F("      - 5 V y GND al adaptador (no 3.3 V)"));
    Serial.println(F("      - SDA al A4, SCL al A5"));
    Serial.println(F("      - si el cable tiene 5 anos, reasiente los cuatro"));
    Serial.println(F("        hilos: el falso contacto se ve igual que un modulo"));
    Serial.println(F("        muerto, y es mucho mas comun"));
  }
  return hallada;
}

/* =========================================================================
 *  Las cuatro pruebas
 * ========================================================================= */

/*  1. Regla de columnas: para contar que de verdad hay 20 y que la cuarta
 *     linea cae donde debe. Las direcciones de fila de un 20x4 no son
 *     consecutivas (0x00, 0x40, 0x14, 0x54) y es el error clasico.
 */
static void prueba_reglas(void)
{
  lcd_limpia();
  lcd_cursor(0, 0); lcd_texto_f(F("12345678901234567890"));
  lcd_cursor(1, 0); lcd_texto_f(F("ISLA DEL SOL - LCD  "));
  lcd_cursor(2, 0); lcd_texto_f(F("20x4 por I2C        "));
  lcd_cursor(3, 0); lcd_texto_f(F("linea 4 - hasta aqui"));
}

/*  2. Bloques solidos: enciende TODOS los pixeles. Si hay una fila de pixeles
 *     muerta o el contraste esta al limite, aqui se ve.
 */
static void prueba_bloques(void)
{
  lcd_limpia();
  for (uint8_t f = 0; f < 4; f++) {
    lcd_cursor(f, 0);
    for (uint8_t c = 0; c < 20; c++) lcd_dato(0xFF);
  }
}

/*  3. Todos los caracteres: barre el juego del HD44780. Un bit pegado en el
 *     bus de datos se ve como letras equivocadas de forma sistematica.
 */
static void prueba_caracteres(uint8_t desde)
{
  lcd_limpia();
  for (uint8_t f = 0; f < 4; f++) {
    lcd_cursor(f, 0);
    for (uint8_t c = 0; c < 20; c++) lcd_dato((uint8_t)(desde + f * 20 + c));
  }
}

/*  4. Contador: prueba que refresca sin basura. Si se ensucia despues de un
 *     rato, es ruido en el bus o alimentacion floja.
 */
static void prueba_contador(uint32_t n)
{
  lcd_cursor(3, 0);
  lcd_texto_f(F("vueltas: "));
  char buf[11];
  ultoa(n, buf, 10);
  lcd_texto(buf);
  lcd_texto_f(F("      "));
}

/* ========================================================================= */

void setup()
{
  Serial.begin(115200);
  while (!Serial) { }
  delay(200);

  Serial.println(F("\n================================================================"));
  Serial.println(F("  ISLA DEL SOL - AUX - Prueba de LCD 20x4 por I2C"));
  Serial.println(F("================================================================"));
  Serial.println(F("  Nano:  SDA=A4  SCL=A5  VCC=5V  GND=GND"));
  Serial.println(F("  (esto es solo para probar el modulo; en el AUX el LCD va"));
  Serial.println(F("   en bus aparte D4/D5 por software, segun DC-010)"));

  /*  Primero el estado electrico de las lineas, DESPUES quien las habita.
   *  Si el bus esta muerto, la lista de direcciones no dice nada.
   */
  diagnostico_bus();

  Wire.begin();
  Wire.setClock(100000);

  dirLcd = rastrea();

  if (!dirLcd) {
    Serial.println(F("\n  Sin direccion util. No se puede seguir."));
    Serial.println(F("  Revise lo de arriba y oprima reset."));
    while (1) { delay(1000); }
  }

  Serial.print(F("\n[2] Usando la direccion 0x"));
  Serial.println(dirLcd, HEX);
  Serial.println(F("    Arrancando el HD44780 en 4 bits..."));

  lcd_arranca();

  Serial.println(F("\n[3] Cuatro pruebas, cambiando cada 4 s:"));
  Serial.println(F("      A  regla de columnas y las cuatro lineas"));
  Serial.println(F("      B  bloques solidos (todos los pixeles)"));
  Serial.println(F("      C  juego de caracteres"));
  Serial.println(F("      D  contador, y la luz parpadea"));
  Serial.println(F("\n  !! Si no ve NADA: el potenciometro del adaptador, de"));
  Serial.println(F("     tope a tope. Es la causa numero uno, y mas en un"));
  Serial.println(F("     modulo que lleva anos guardado."));
  Serial.println(F("     Con el contraste bien se ven bloques aunque no haya"));
  Serial.println(F("     codigo corriendo.\n"));
}

void loop()
{
  static uint8_t paso = 0;
  static uint32_t n = 0;

  switch (paso) {
    case 0:
      Serial.println(F("  A - regla de columnas"));
      prueba_reglas();
      break;

    case 1:
      Serial.println(F("  B - bloques solidos"));
      prueba_bloques();
      break;

    case 2:
      Serial.println(F("  C - juego de caracteres (0x20 en adelante)"));
      prueba_caracteres(0x20);
      break;

    default:
      Serial.println(F("  D - contador y luz de fondo"));
      lcd_limpia();
      lcd_cursor(0, 0); lcd_texto_f(F("ISLA DEL SOL        "));
      lcd_cursor(1, 0); lcd_texto_f(F("LCD 20x4 por I2C    "));
      lcd_cursor(2, 0); lcd_texto_f(F("direccion 0x"));
      {
        char b[4];
        utoa(dirLcd, b, 16);
        lcd_texto(b);
      }
      for (uint8_t i = 0; i < 8; i++) {
        prueba_contador(n++);
        /*  Apaga y prende la luz: prueba el bit P3 del PCF8574, que es el
         *  unico que las otras pruebas no tocan.
         */
        luz = (i & 1) ? LCD_LUZ : 0;
        pcf(0x00);
        delay(500);
      }
      luz = LCD_LUZ;
      pcf(0x00);
      paso = 0;
      return;
  }

  paso++;
  delay(4000);
}
