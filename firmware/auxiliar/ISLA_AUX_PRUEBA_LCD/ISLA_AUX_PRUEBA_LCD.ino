/*
 * =============================================================================
 *  ISLA DEL SOL - AUX - Prueba de un LCD 20x4 con adaptador I2C
 *  En los pines donde el LCD va a vivir de verdad: D4 y D5, I2C por software
 * -----------------------------------------------------------------------------
 *  POR QUE AQUI Y NO EN A4/A5
 *
 *  **A4 y A5 estan reservados** para el enlace entre los dos ATmega: el
 *  CRITICO es maestro y el AUX esclavo en 0x21 ([DC-027](docs)), con los
 *  pull-ups R10 y R11 de 4.7 k que sirven a todo ese bus. Ahi no se prueba
 *  nada: ya tiene dueno.
 *
 *  DC-010 pone el LCD en un **bus aparte, D4/D5 por I2C de software**, y la
 *  razon no es falta de pines: si el LCD se cuelga, se desconecta o tiene un
 *  falso contacto, **no tumba el enlace entre los dos ATmega**. Un periferico
 *  de adorno no puede tener el poder de callar al que protege el puente.
 *
 *  Probarlo en A4/A5 habria sido probar un pin que nunca va a usar. Asi que
 *  esto corre donde va a correr, y el I2C va **a mano**: `Wire` solo sabe
 *  manejar el periferico de A4/A5, no estos dos.
 *
 *  ⚠️ **QUE FALTA AUTORIZAR:** DC-010 dice «D4/D5» pero no dice cual es cual.
 *     Aqui va **D4 = SDA y D5 = SCL**, nomas por quedar igual que A4 = SDA /
 *     A5 = SCL, para que no haya que recordar dos convenciones. Si lo quiere
 *     al revés son las dos lineas del #define de abajo, nada mas.
 *
 * -----------------------------------------------------------------------------
 *  QUE HACE, en orden:
 *
 *    0. **Mide las dos lineas** antes de preguntar quien las habita. Un
 *       rastreo vacio no distingue «no hay modulo» de «hay modulo y esta
 *       mudo», y esas dos cosas se arreglan en sitios distintos.
 *    1. **Rastrea el bus** y reporta TODAS las direcciones que contesten. Con
 *       un adaptador viejo nunca se sabe cual trae: los PCF8574 salen en 0x27
 *       y los PCF8574A en 0x3F, y hay clones en todo el rango 0x20..0x27 y
 *       0x38..0x3F segun como vengan puenteados A0, A1 y A2.
 *    2. Arranca el HD44780 en modo de 4 bits por el PCF8574.
 *    3. Corre cuatro pruebas en ciclo, cada una descartando una cosa.
 *
 *  SIN BIBLIOTECAS, y ahora por obligacion y no por gusto: asi lo que se
 *  prueba es el fierro, y el I2C de software que sale de aqui es el que el
 *  AUX va a usar en serio.
 *
 * -----------------------------------------------------------------------------
 *  CABLEADO -- en un Nano suelto
 *
 *      LCD/adaptador   GND   VCC   SDA   SCL
 *      Nano            GND    5V    D4    D5
 *
 *  Los 5 V no son negociables: a 3.3 V el contraste de un 20x4 casi nunca
 *  alcanza, y se ve igual que un modulo muerto.
 *
 *  **Pull-ups:** los trae el adaptador (4.7 k a VCC) y con eso basta. Este
 *  codigo **nunca** levanta una linea a la fuerza -- las suelta en alta
 *  impedancia, como manda el colector abierto del I2C. Un maestro que empuja
 *  la linea a 5 V pelea contra cualquier esclavo que quiera bajarla, y en el
 *  mejor de los casos nomas calienta.
 *
 * -----------------------------------------------------------------------------
 *  ANTES DE CULPAR AL MODULO
 *
 *  📌 **El primer indicio de vida no necesita codigo.** Con 5 V puestos y el
 *  contraste bien, el renglon de arriba muestra **bloques oscuros** aunque el
 *  micro no haga nada. Si ve esos bloques, el vidrio y la alimentacion estan
 *  bien y todo lo demas es software.
 *
 *  | lo que ve                   | donde esta el problema                      |
 *  | nada, pantalla limpia       | **el potenciometro de contraste** -- girelo |
 *  |                             | de tope a tope. Es la causa numero uno      |
 *  | cuadros negros y nada mas   | contraste pasado al otro lado; el vidrio OK |
 *  | ni cuadros ni luz           | alimentacion, o el adaptador                |
 *
 *  Y el jumper de la luz de fondo, puesto.
 *
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */

#include <Arduino.h>

/* ===========================================================================
 *  LOS DOS PINES. Las unicas dos lineas que cambian si se voltea la
 *  convencion -- y tienen que quedar en PORTD para que las macros sirvan.
 * =========================================================================== */
#define SDA_BIT   4      /* D4 = PD4 */
#define SCL_BIT   5      /* D5 = PD5 */

/*  Numeros de pin de Arduino, para el diagnostico del paso 0, que lee las
 *  lineas como pines comunes antes de que el I2C exista.
 */
#define SDA_PIN   4
#define SCL_PIN   5

/* ===========================================================================
 *  I2C POR SOFTWARE, COLECTOR ABIERTO DE VERDAD
 *
 *  Soltar = DDR en entrada con PORT en 0: alta impedancia, la sube el pull-up
 *  del adaptador. Bajar = PORT en 0 y DDR en salida: tierra firme.
 *
 *  El orden dentro de cada macro importa. Al bajar se pone PORT en 0 **antes**
 *  de volver el pin salida, y al soltar se quita DDR **antes** de tocar PORT;
 *  al revés el pin pasaria un instante por «salida en alto», que es justo lo
 *  que un bus de colector abierto no debe hacer nunca.
 * =========================================================================== */

#define SDA_SUELTA()  do { DDRD &= (uint8_t)~_BV(SDA_BIT); PORTD &= (uint8_t)~_BV(SDA_BIT); } while (0)
#define SDA_BAJA()    do { PORTD &= (uint8_t)~_BV(SDA_BIT); DDRD |= _BV(SDA_BIT); } while (0)
#define SDA_LEE()     ((PIND & _BV(SDA_BIT)) != 0)

#define SCL_SUELTA()  do { DDRD &= (uint8_t)~_BV(SCL_BIT); PORTD &= (uint8_t)~_BV(SCL_BIT); } while (0)
#define SCL_BAJA()    do { PORTD &= (uint8_t)~_BV(SCL_BIT); DDRD |= _BV(SCL_BIT); } while (0)
#define SCL_LEE()     ((PIND & _BV(SCL_BIT)) != 0)

/*  Medio periodo. Con el retardo de 5 us mas lo que cuestan las macros, el
 *  reloj sale alrededor de 70-80 kHz: por debajo de los 100 kHz del estandar,
 *  que es el lado correcto del que equivocarse.
 */
#define I2C_MEDIO()   delayMicroseconds(5)

/*  Espera a que SCL de verdad se lea alto. No es ceremonia: un esclavo puede
 *  estirar el reloj clavandolo en bajo, y si el maestro sigue de largo manda
 *  bits que nadie recoge. El PCF8574 no estira, pero el que se lee aqui es el
 *  codigo que despues va a hablar con otras cosas.
 *
 *  Devuelve false si nadie la suelta en 100 us -> bus trabado.
 */
static bool scl_espera(void)
{
  for (uint8_t t = 0; t < 100; t++) {
    if (SCL_LEE()) return true;
    delayMicroseconds(1);
  }
  return false;
}

static void i2c_prepara(void)
{
  SDA_SUELTA();
  SCL_SUELTA();
}

/*  Destraba un esclavo que se quedo a media palabra con SDA en bajo: nueve
 *  pulsos de reloj y un stop, como pide la especificacion de NXP.
 *
 *  ⚠️ Esto solo funciona si el esclavo esta esperando reloj. Si SDA sigue
 *  abajo despues de los nueve pulsos, la linea esta en corto o el esclavo
 *  esta colgado de otra forma, y de ahi no lo saca el software -- es la misma
 *  leccion que DC-027 aprendio en banco por el otro lado.
 */
static bool i2c_destraba(void)
{
  if (SDA_LEE()) return true;          /* no hay nada que destrabar */

  SDA_SUELTA();
  for (uint8_t i = 0; i < 9; i++) {
    SCL_BAJA();   I2C_MEDIO();
    SCL_SUELTA(); I2C_MEDIO();
  }
  /*  Stop, para dejar el bus en reposo. */
  SDA_BAJA();   I2C_MEDIO();
  SCL_SUELTA(); I2C_MEDIO();
  SDA_SUELTA(); I2C_MEDIO();

  return SDA_LEE();
}

static void i2c_inicia(void)
{
  SDA_SUELTA(); SCL_SUELTA(); I2C_MEDIO();
  SDA_BAJA();   I2C_MEDIO();
  SCL_BAJA();   I2C_MEDIO();
}

static void i2c_termina(void)
{
  SDA_BAJA();   I2C_MEDIO();
  SCL_SUELTA(); (void)scl_espera(); I2C_MEDIO();
  SDA_SUELTA(); I2C_MEDIO();
}

static void i2c_bit(bool b)
{
  if (b) SDA_SUELTA(); else SDA_BAJA();
  I2C_MEDIO();
  SCL_SUELTA(); (void)scl_espera(); I2C_MEDIO();
  SCL_BAJA();   I2C_MEDIO();
}

/*  Manda un byte y devuelve true si el esclavo lo reconocio (ACK = SDA en
 *  bajo durante el noveno pulso).
 */
static bool i2c_escribe(uint8_t b)
{
  for (uint8_t i = 0; i < 8; i++) {
    i2c_bit((b & 0x80) != 0);
    b = (uint8_t)(b << 1);
  }
  SDA_SUELTA();  I2C_MEDIO();                  /* el esclavo toma la linea */
  SCL_SUELTA();  (void)scl_espera(); I2C_MEDIO();
  const bool ack = !SDA_LEE();
  SCL_BAJA();    I2C_MEDIO();
  return ack;
}

/*  Escribe un byte en un esclavo de 7 bits. true si hubo ACK en los dos. */
static bool i2c_manda(uint8_t dir7, uint8_t dato)
{
  i2c_inicia();
  bool ok = i2c_escribe((uint8_t)(dir7 << 1));   /* bit 0 en 0 = escritura */
  if (ok) ok = i2c_escribe(dato);
  i2c_termina();
  return ok;
}

/*  Nomas pregunta si alguien vive en esa direccion. */
static bool i2c_contesta(uint8_t dir7)
{
  i2c_inicia();
  const bool ack = i2c_escribe((uint8_t)(dir7 << 1));
  i2c_termina();
  return ack;
}

/* ===========================================================================
 *  EL ADAPTADOR
 *
 *  Mapeo del LCM1602 / PCF8574, que es el de practicamente todos:
 *      P0=RS  P1=RW  P2=EN  P3=luz  P4..P7 = D4..D7
 * =========================================================================== */
#define LCD_RS    0x01
#define LCD_RW    0x02
#define LCD_EN    0x04
#define LCD_LUZ   0x08

static uint8_t dirLcd = 0;        /* 0 = no se encontro */
static uint8_t luz    = LCD_LUZ;

/*  Direcciones de las cuatro lineas de un 20x4. NO son consecutivas: el
 *  HD44780 maneja el 20x4 como dos renglones de 40 partidos a la mitad, asi
 *  que la 3 continua a la 1 y la 4 a la 2. Es el error clasico de estos
 *  modulos, y por eso la prueba A las escribe las cuatro.
 */
static const uint8_t FILA[4] = { 0x00, 0x40, 0x14, 0x54 };

static void pcf(uint8_t v)
{
  (void)i2c_manda(dirLcd, (uint8_t)(v | luz));
}

static void pulso(uint8_t v)
{
  pcf((uint8_t)(v | LCD_EN));
  delayMicroseconds(2);
  pcf((uint8_t)(v & (uint8_t)~LCD_EN));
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
  while ((c = (char)pgm_read_byte(p++)) != 0) lcd_dato((uint8_t)c);
}

/*  La secuencia de arranque de 4 bits del HD44780. No se puede saltar ni
 *  acortar: la hoja de datos pide estos tiempos exactos porque el controlador
 *  no sabe todavia en que modo esta, y hay que hablarle en 8 bits tres veces
 *  para que haga caso al cambio.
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
 *  conectado, o que haya un modulo conectado y mudo. Esas dos cosas se
 *  arreglan en sitios distintos, asi que un rastreo solo es un instrumento
 *  incompleto.
 *
 *  LA IDEA: el adaptador trae sus propios resistores de subida a VCC (4.7 k
 *  tipico). El ATmega tiene los suyos, pero flojos (20-50 k) y apagables. Asi
 *  que se lee cada linea DOS veces:
 *
 *    - **sin** subida interna: si la linea esta alta, la unica explicacion es
 *      que algo externo la sube -> el adaptador esta puesto Y alimentado.
 *    - **con** subida interna: si ahora sube, la linea esta libre pero sola.
 *      Si NI ASI sube, la linea esta aterrizada o en corto.
 *
 *  | sin sub. | con sub. | donde esta el problema                            |
 *  |   alta   |   alta   | el bus esta sano: el adaptador esta ahi, con VCC. |
 *  |          |          | Si el rastreo falla, el chip es el sospechoso     |
 *  |   BAJA   |   alta   | nada externo sube la linea: el adaptador NO esta  |
 *  |          |          | alimentado, o ese hilo no llega                   |
 *  |   BAJA   |   BAJA   | la linea esta en corto a GND                      |
 *  |  mixto   |          | dice CUAL de los dos hilos falta                  |
 * ========================================================================= */

static void diagnostico_bus(void)
{
  Serial.println(F("\n[0] Estado electrico de D4 y D5"));

  /*  Sin subida interna: lo unico que puede levantar la linea son los
   *  resistores del adaptador.
   */
  pinMode(SDA_PIN, INPUT);
  pinMode(SCL_PIN, INPUT);
  delay(5);
  const uint8_t sdaSolo = (uint8_t)digitalRead(SDA_PIN);
  const uint8_t sclSolo = (uint8_t)digitalRead(SCL_PIN);

  /*  Con subida interna: levanta la linea aunque no haya nada conectado,
   *  salvo que este aterrizada.
   */
  pinMode(SDA_PIN, INPUT_PULLUP);
  pinMode(SCL_PIN, INPUT_PULLUP);
  delay(5);
  const uint8_t sdaInt = (uint8_t)digitalRead(SDA_PIN);
  const uint8_t sclInt = (uint8_t)digitalRead(SCL_PIN);

  Serial.print(F("    SDA (D4):  sin subida = "));
  Serial.print(sdaSolo ? F("ALTA") : F("baja"));
  Serial.print(F("   con subida = "));
  Serial.println(sdaInt ? F("ALTA") : F("baja"));

  Serial.print(F("    SCL (D5):  sin subida = "));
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
    Serial.println(F("        4. los hilos de SDA y SCL no llegan a D4 y D5"));
  }
  else {
    Serial.println(F("SOLO UNA LINEA TIENE SUBIDA EXTERNA"));
    Serial.print(F("      La que falta es "));
    Serial.println(sdaSolo ? F("SCL (D5)") : F("SDA (D4)"));
    Serial.println(F("      Un hilo llega y el otro no. Casi siempre es ese"));
    Serial.println(F("      hilo flojo, o SDA y SCL cruzados con otro pin."));
  }

  /*  Se sueltan los dos pines, que es el reposo del I2C: alta impedancia y
   *  sin subida interna, porque la del adaptador es la que manda.
   */
  i2c_prepara();

  if (!i2c_destraba()) {
    Serial.println(F("\n    AVISO: SDA sigue en bajo despues de nueve pulsos"));
    Serial.println(F("    de reloj. El bus esta trabado y de ahi no lo saca"));
    Serial.println(F("    el software."));
  }
}

/* =========================================================================
 *  Rastreo del bus
 * ========================================================================= */

static uint8_t rastrea(void)
{
  uint8_t hallada = 0, cuantas = 0;

  Serial.println(F("\n[1] Rastreo del bus I2C de software (D4/D5)"));

  for (uint8_t d = 1; d < 127; d++) {
    if (!i2c_contesta(d)) continue;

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

  if (cuantas == 0) {
    Serial.println(F("    NADIE CONTESTA. Vuelva al veredicto del paso 0:"));
    Serial.println(F("    ahi dice si hay que buscar en el cableado o si el"));
    Serial.println(F("    sospechoso es el chip."));
  }
  return hallada;
}

/* =========================================================================
 *  Las cuatro pruebas
 * ========================================================================= */

/*  A. Regla de columnas: para contar que de verdad hay 20 y que la cuarta
 *     linea cae donde debe.
 */
static void prueba_reglas(void)
{
  lcd_limpia();
  lcd_cursor(0, 0); lcd_texto_f(F("12345678901234567890"));
  lcd_cursor(1, 0); lcd_texto_f(F("ISLA DEL SOL - LCD  "));
  lcd_cursor(2, 0); lcd_texto_f(F("D4/D5 por software  "));
  lcd_cursor(3, 0); lcd_texto_f(F("linea 4 - hasta aqui"));
}

/*  B. Bloques solidos: enciende TODOS los pixeles. Si hay una fila de pixeles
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

/*  C. Todos los caracteres: barre el juego del HD44780. Un bit pegado en el
 *     bus de datos se ve como letras equivocadas de forma sistematica, no
 *     aleatoria -- y eso lo delata.
 */
static void prueba_caracteres(uint8_t desde)
{
  lcd_limpia();
  for (uint8_t f = 0; f < 4; f++) {
    lcd_cursor(f, 0);
    for (uint8_t c = 0; c < 20; c++) lcd_dato((uint8_t)(desde + f * 20 + c));
  }
}

/*  D. Contador: prueba que refresca sin basura. Si se ensucia despues de un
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
  Serial.println(F("  Nano:  SDA=D4  SCL=D5  VCC=5V  GND=GND"));
  Serial.println(F("  I2C por SOFTWARE, en los pines que DC-010 le da al LCD."));
  Serial.println(F("  A4/A5 NO se tocan: son del enlace entre los dos ATmega."));

  i2c_prepara();
  diagnostico_bus();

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
      lcd_cursor(1, 0); lcd_texto_f(F("LCD 20x4 - D4/D5    "));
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
