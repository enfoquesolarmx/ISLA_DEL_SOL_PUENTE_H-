/*
 * =============================================================================
 *  ISLA DEL SOL - AUX - Prueba del modulo CAN (MCP2515 + TJA1050, HW-184)
 *  Modo lazo cerrado: valida el modulo SIN bateria, SIN BMS y SIN bus
 * -----------------------------------------------------------------------------
 *  QUE VALIDA, en orden, y cada paso es una compuerta:
 *
 *    1. El SPI esta vivo          -> tras el RESET el chip debe quedar en modo
 *                                    Configuracion. Si no, es cableado.
 *    2. Los registros se escriben -> patrones caminantes, para cazar bits
 *                                    pegados y lineas cruzadas.
 *    3. EL CRISTAL                -> lo mide, no lo supone. Ver abajo.
 *    4. Ida y vuelta en lazo      -> una trama completa, comparada byte a byte.
 *    5. Contadores de error       -> EFLG, TEC y REC en cero.
 *
 *  LO QUE **NO** VALIDA, y hay que decirlo: el transceptor TJA1050 y el
 *  cableado del bus. En lazo cerrado el MCP2515 se devuelve la trama por
 *  dentro y el transceptor ni se entera. Eso se prueba con un segundo nodo.
 *
 * -----------------------------------------------------------------------------
 *  COMO MIDE EL CRISTAL, que es la parte que vale
 *
 *  Los HW-184 se venden con cristal de 8 y de 16 MHz, se ven iguales, y si la
 *  biblioteca asume el que no es **el bus queda a otra velocidad y no se
 *  comunica con nada -- sin error, sin sintoma, solo silencio.** DC-010 dice
 *  que el del proyecto es de 8 MHz; esto lo comprueba en vez de creerlo.
 *
 *  El truco: en lazo cerrado la trama **se sigue cronometrando al bit rate
 *  configurado**. Una trama estandar de 11 bits de ID con 8 bytes de datos
 *  son ~111 bits. Entonces:
 *
 *    CNF de 8 MHz  (8 TQ por bit, TQ = 2/fosc)
 *       con cristal de  8 MHz -> bit de 2 us -> 500 kbps -> trama ~222 us
 *       con cristal de 16 MHz -> bit de 1 us -> 1 Mbps   -> trama ~111 us
 *
 *    CNF de 16 MHz (16 TQ por bit)
 *       con cristal de  8 MHz -> bit de 4 us -> 250 kbps -> trama ~444 us
 *       con cristal de 16 MHz -> bit de 2 us -> 500 kbps -> trama ~222 us
 *
 *  Se corren las dos configuraciones y se cronometra. Los cuatro casos estan
 *  separados por factores de 2, asi que no hay forma de confundirlos.
 *
 * -----------------------------------------------------------------------------
 *  CABLEADO (DC-010, socket de 7 pines en el orden del modulo)
 *
 *      HW-184     VCC  GND  CS   SO   SI   SCK  INT
 *      Nano AUX    5V  GND  D9  D12  D11  D13   D2
 *
 *  ⚠️ D10 (SS) queda como SALIDA. Si se deja como entrada y le llega un nivel
 *     bajo, el SPI del AVR se pasa a esclavo y el CAN se cae. (DC-010)
 *
 *  Para esta prueba el jumper J1 (terminacion de 120 ohm) da igual: el
 *  transceptor no participa.
 * =============================================================================
 */

#include <SPI.h>

#define PIN_CS    9
#define PIN_INT   2
#define PIN_SS   10        /* no se usa, pero tiene que ser salida */

/* ---- Instrucciones SPI del MCP2515 ------------------------------------- */
#define CMD_RESET       0xC0
#define CMD_LEE         0x03
#define CMD_ESCRIBE     0x02
#define CMD_RTS_TX0     0x81
#define CMD_MODIFICA    0x05
#define CMD_ESTADO      0xA0

/* ---- Registros --------------------------------------------------------- */
#define REG_CANSTAT     0x0E
#define REG_CANCTRL     0x0F
#define REG_TEC         0x1C
#define REG_REC         0x1D
#define REG_CNF3        0x28
#define REG_CNF2        0x29
#define REG_CNF1        0x2A
#define REG_CANINTE     0x2B
#define REG_CANINTF     0x2C
#define REG_EFLG        0x2D
#define REG_TXB0CTRL    0x30
#define REG_TXB0SIDH    0x31
#define REG_TXB0DLC     0x35
#define REG_TXB0D0      0x36
#define REG_RXB0CTRL    0x60
#define REG_RXB0SIDH    0x61
#define REG_RXB0DLC     0x65
#define REG_RXB0D0      0x66

/* ---- Modos de operacion (bits 7:5 de CANCTRL y CANSTAT) ---------------- */
#define MODO_NORMAL     0x00
#define MODO_LAZO       0x40
#define MODO_ESCUCHA    0x60
#define MODO_CONFIG     0x80

/*  La trama de prueba. El ID es 0x305 a proposito: es el latido que DC-030
 *  nos manda enviarle al BMS. Los datos alternan bits para que el relleno de
 *  bits (bit stuffing) no alargue la trama y la medicion de tiempo salga
 *  limpia.
 */
#define ID_PRUEBA     0x305
static const uint8_t DATOS[8] = { 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA };

/*  Bits de una trama estandar con 8 bytes de datos:
 *
 *      SOF 1 + ID 11 + RTR 1 + IDE 1 + r0 1 + DLC 4   =  19
 *      datos                                          =  64
 *      CRC 15 + delimitador 1                         =  16
 *      ACK 1 + delimitador 1                          =   2
 *      EOF                                            =   7
 *                                                     -----
 *                                                       108   (+1 de relleno)
 *
 *  ⚠️ **Sin los 3 bits del IFS**, y esto costo una medicion mal: la
 *  interrupcion de recepcion salta al terminar el EOF, ANTES del espacio
 *  entre tramas. Contarlos daba 111 y el sketch reportaba 462 kbps donde el
 *  bus corria a 500 exactos. Banco del 29-nov-2026: 217 us medidos contra
 *  218 teoricos, 0.5 % de diferencia.
 */
#define BITS_TRAMA    109UL

static SPISettings spiCfg(4000000, MSBFIRST, SPI_MODE0);
static uint8_t fallas = 0;

/* =========================================================================
 *  Primitivas de SPI
 * ========================================================================= */

static inline void cs_baja(void) { digitalWrite(PIN_CS, LOW);  }
static inline void cs_sube(void) { digitalWrite(PIN_CS, HIGH); }

static void mcp_reset(void)
{
  SPI.beginTransaction(spiCfg);
  cs_baja(); SPI.transfer(CMD_RESET); cs_sube();
  SPI.endTransaction();
  delay(10);                      /* la hoja de datos pide un respiro */
}

static uint8_t mcp_lee(uint8_t dir)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_LEE);
  SPI.transfer(dir);
  const uint8_t v = SPI.transfer(0x00);
  cs_sube();
  SPI.endTransaction();
  return v;
}

static void mcp_escribe(uint8_t dir, uint8_t val)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_ESCRIBE);
  SPI.transfer(dir);
  SPI.transfer(val);
  cs_sube();
  SPI.endTransaction();
}

static void mcp_escribe_n(uint8_t dir, const uint8_t *datos, uint8_t n)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_ESCRIBE);
  SPI.transfer(dir);
  for (uint8_t i = 0; i < n; i++) SPI.transfer(datos[i]);
  cs_sube();
  SPI.endTransaction();
}

static void mcp_modifica(uint8_t dir, uint8_t mascara, uint8_t val)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_MODIFICA);
  SPI.transfer(dir);
  SPI.transfer(mascara);
  SPI.transfer(val);
  cs_sube();
  SPI.endTransaction();
}

static void mcp_rts0(void)
{
  SPI.beginTransaction(spiCfg);
  cs_baja(); SPI.transfer(CMD_RTS_TX0); cs_sube();
  SPI.endTransaction();
}

/*  Cambia de modo y confirma que el chip lo acepto. Devuelve false si no. */
static bool mcp_modo(uint8_t modo)
{
  mcp_modifica(REG_CANCTRL, 0xE0, modo);
  for (uint8_t i = 0; i < 20; i++) {
    if ((mcp_lee(REG_CANSTAT) & 0xE0) == modo) return true;
    delay(1);
  }
  return false;
}

/* =========================================================================
 *  Paso 1: el SPI esta vivo
 * ========================================================================= */

static bool paso1_spi(void)
{
  Serial.println(F("\n[1] SPI y RESET"));

  mcp_reset();
  const uint8_t st = mcp_lee(REG_CANSTAT);

  Serial.print(F("    CANSTAT tras RESET = 0x"));
  if (st < 0x10) Serial.print('0');
  Serial.print(st, HEX);

  if (st == 0xFF) {
    Serial.println(F("   -> FALLA: lee 0xFF."));
    Serial.println(F("       MISO al aire. Revisar SO->D12, CS->D9 y la alimentacion."));
    return false;
  }
  if (st == 0x00) {
    Serial.println(F("   -> FALLA: lee 0x00."));
    Serial.println(F("       MISO a tierra, o el modulo sin 5 V."));
    return false;
  }
  if ((st & 0xE0) != MODO_CONFIG) {
    Serial.println(F("   -> FALLA: no quedo en modo Configuracion."));
    Serial.println(F("       Responde pero mal: revisar SCK->D13 y SI->D11."));
    return false;
  }

  Serial.println(F("   -> OK (modo Configuracion, como manda la hoja de datos)"));
  return true;
}

/* =========================================================================
 *  Paso 2: los registros se escriben y se leen
 *  Patrones caminantes: un bit pegado o dos lineas cruzadas no sobreviven.
 * ========================================================================= */

static bool paso2_registros(void)
{
  Serial.println(F("\n[2] Escritura y lectura de registros"));

  static const uint8_t patrones[] = {
    0x00, 0xFF, 0x55, 0xAA, 0x01, 0x02, 0x04, 0x08,
    0x10, 0x20, 0x40, 0x80
  };
  uint8_t malos = 0;

  for (uint8_t i = 0; i < sizeof(patrones); i++) {
    mcp_escribe(REG_TXB0D0, patrones[i]);
    const uint8_t v = mcp_lee(REG_TXB0D0);
    if (v != patrones[i]) {
      malos++;
      Serial.print(F("    escrito 0x")); Serial.print(patrones[i], HEX);
      Serial.print(F("  leido 0x"));     Serial.print(v, HEX);
      Serial.print(F("  difieren en 0x"));
      Serial.println((uint8_t)(v ^ patrones[i]), HEX);
    }
  }

  if (malos) {
    Serial.print(F("    -> FALLA: "));
    Serial.print(malos); Serial.print('/'); Serial.print(sizeof(patrones));
    Serial.println(F(" patrones mal."));
    Serial.println(F("       Si siempre falla el mismo bit, es una linea pegada."));
    return false;
  }

  Serial.print(F("    "));
  Serial.print(sizeof(patrones));
  Serial.println(F(" patrones caminantes, todos correctos  -> OK"));
  return true;
}

/* =========================================================================
 *  Paso 3: medir el cristal
 * ========================================================================= */

/*  Deja el chip en lazo cerrado con la configuracion de bits pedida. */
static bool arma_lazo(uint8_t cnf1, uint8_t cnf2, uint8_t cnf3)
{
  if (!mcp_modo(MODO_CONFIG)) return false;

  mcp_escribe(REG_CNF1, cnf1);
  mcp_escribe(REG_CNF2, cnf2);
  mcp_escribe(REG_CNF3, cnf3);

  /*  RXM = 11: sin mascaras ni filtros, recibe cualquier ID. Para la prueba
   *  queremos el camino mas simple; los filtros de verdad los pone el driver.
   */
  mcp_escribe(REG_RXB0CTRL, 0x60);
  mcp_escribe(REG_CANINTE, 0x01);        /* solo RX0IE */
  mcp_escribe(REG_CANINTF, 0x00);

  /*  La trama, cargada una sola vez: el ID no cambia entre medidas. */
  uint8_t cab[5];
  cab[0] = (uint8_t)(ID_PRUEBA >> 3);          /* SIDH */
  cab[1] = (uint8_t)((ID_PRUEBA & 0x07) << 5); /* SIDL, trama estandar */
  cab[2] = 0x00;                               /* EID8 */
  cab[3] = 0x00;                               /* EID0 */
  cab[4] = 0x08;                               /* DLC = 8 */
  mcp_escribe_n(REG_TXB0SIDH, cab, 5);
  mcp_escribe_n(REG_TXB0D0, DATOS, 8);

  return mcp_modo(MODO_LAZO);
}

/*  Manda `n` tramas en lazo y devuelve el promedio en microsegundos de lo
 *  que tarda cada una en volver. Devuelve 0 si alguna no volvio.
 */
static uint32_t mide_trama(uint8_t n)
{
  uint32_t suma = 0;

  for (uint8_t i = 0; i < n; i++) {
    mcp_escribe(REG_CANINTF, 0x00);

    const uint32_t t0 = micros();
    mcp_rts0();

    /*  Se espera por el PIN, no por SPI: leer CANINTF costaria ~20 us de
     *  transaccion y se comeria la medicion.
     */
    while (digitalRead(PIN_INT) == HIGH) {
      if ((uint32_t)(micros() - t0) > 20000UL) return 0;   /* no volvio */
    }
    suma += (uint32_t)(micros() - t0);

    /*  Vaciar el buzon: si no se lee, el siguiente no entra. */
    (void)mcp_lee(REG_RXB0DLC);
    mcp_escribe(REG_CANINTF, 0x00);
  }
  return suma / n;
}

static uint8_t cristalMHz = 0;      /* 0 = no se pudo determinar */

static bool paso3_cristal(void)
{
  Serial.println(F("\n[3] Medicion del cristal"));

  /*  CNF para 500 kbps suponiendo 8 MHz: 8 TQ por bit. */
  if (!arma_lazo(0x00, 0x90, 0x02)) {
    Serial.println(F("    -> FALLA: no entro en modo lazo cerrado."));
    return false;
  }
  const uint32_t t8 = mide_trama(32);

  /*  CNF para 500 kbps suponiendo 16 MHz: 16 TQ por bit. */
  if (!arma_lazo(0x00, 0xF0, 0x86)) {
    Serial.println(F("    -> FALLA: no entro en modo lazo cerrado (2a)."));
    return false;
  }
  const uint32_t t16 = mide_trama(32);

  if (t8 == 0 || t16 == 0) {
    Serial.println(F("    -> FALLA: la trama no volvio. El lazo no cierra."));
    return false;
  }

  /*  LA RESTA CANCELA EL GASTO FIJO, y por eso se miden las dos:
   *
   *      t8  = F  + k        F = tiempo de la trama al vuelo
   *      t16 = 2F + k        k = el RTS por SPI y la latencia del sondeo
   *      ---------------
   *      t16 - t8 = F        k desaparece, no hay que estimarlo
   *
   *  Con los ~23 us de k adentro, la primera version reportaba 462 kbps
   *  sobre un bus que corria a 500. Restando, el numero sale limpio.
   */
  if (t16 <= t8) {
    Serial.println(F("    -> FALLA: la config de 16 MHz no tardo mas que la de 8."));
    return false;
  }
  const uint32_t F = t16 - t8;

  Serial.print(F("    con CNF de  8 MHz: ")); Serial.print(t8);
  Serial.println(F(" us  (con el gasto fijo del RTS adentro)"));
  Serial.print(F("    con CNF de 16 MHz: ")); Serial.print(t16);
  Serial.println(F(" us"));
  Serial.print(F("    trama al vuelo (la resta): ")); Serial.print(F);
  Serial.print(F(" us  ->  ")); Serial.print((BITS_TRAMA * 1000UL) / F);
  Serial.println(F(" kbps"));
  Serial.print(F("    gasto fijo descontado: ")); Serial.print(t8 - F);
  Serial.println(F(" us"));

  /*  218 us son 500 kbps con 109 bits. Las bandas son anchas porque los
   *  casos estan separados por factores de dos.
   */
  if (F > 160 && F < 330) {
    cristalMHz = 8;
    Serial.println(F("    -> CRISTAL DE 8 MHz. Coincide con DC-010."));
    Serial.println(F("       En el firmware: CNF1=0x00 CNF2=0x90 CNF3=0x02"));
  } else if (F > 75 && F < 160) {
    cristalMHz = 16;
    Serial.println(F("    -> CRISTAL DE 16 MHz  <<< OJO"));
    Serial.println(F("       DC-010 dice 8 MHz. Con la config de 8 el bus corre"));
    Serial.println(F("       a 1 Mbps y NO habla con el BMS. Hay que usar:"));
    Serial.println(F("       CNF1=0x00 CNF2=0xF0 CNF3=0x86  (y corregir DC-010)"));
  } else {
    Serial.println(F("    -> FALLA: el tiempo no cuadra con 8 ni con 16 MHz."));
    Serial.println(F("       Cristal raro, o el modulo esta repitiendo tramas."));
    return false;
  }
  return true;
}

/* =========================================================================
 *  Paso 4: ida y vuelta completa, byte a byte
 * ========================================================================= */

static bool paso4_ida_y_vuelta(void)
{
  Serial.println(F("\n[4] Trama completa en lazo cerrado"));

  /*  Con la configuracion que el paso 3 determino. */
  const bool ok = (cristalMHz == 16) ? arma_lazo(0x00, 0xF0, 0x86)
                                     : arma_lazo(0x00, 0x90, 0x02);
  if (!ok) { Serial.println(F("    -> FALLA: no entro en lazo.")); return false; }

  mcp_escribe(REG_CANINTF, 0x00);
  mcp_rts0();

  const uint32_t t0 = millis();
  while (digitalRead(PIN_INT) == HIGH) {
    if (millis() - t0 > 100) {
      Serial.println(F("    -> FALLA: la trama no volvio en 100 ms."));
      return false;
    }
  }

  const uint8_t sidh = mcp_lee(REG_RXB0SIDH);
  const uint8_t sidl = mcp_lee(REG_RXB0SIDH + 1);
  const uint16_t id  = ((uint16_t)sidh << 3) | (sidl >> 5);
  const uint8_t dlc  = mcp_lee(REG_RXB0DLC) & 0x0F;

  Serial.print(F("    ID recibido  = 0x")); Serial.print(id, HEX);
  Serial.print(F("   (enviado 0x")); Serial.print(ID_PRUEBA, HEX); Serial.println(')');
  Serial.print(F("    DLC recibido = ")); Serial.println(dlc);

  bool bien = (id == ID_PRUEBA) && (dlc == 8);

  Serial.print(F("    datos ="));
  for (uint8_t i = 0; i < 8; i++) {
    const uint8_t v = mcp_lee(REG_RXB0D0 + i);
    Serial.print(F(" 0x")); if (v < 0x10) Serial.print('0');
    Serial.print(v, HEX);
    if (v != DATOS[i]) bien = false;
  }
  Serial.println();

  mcp_escribe(REG_CANINTF, 0x00);

  if (!bien) {
    Serial.println(F("    -> FALLA: lo que volvio no es lo que se mando."));
    return false;
  }
  Serial.println(F("    -> OK: ID, DLC y los ocho bytes, identicos."));
  return true;
}

/* =========================================================================
 *  Paso 5: contadores de error
 * ========================================================================= */

static bool paso5_errores(void)
{
  Serial.println(F("\n[5] Contadores de error"));

  const uint8_t eflg = mcp_lee(REG_EFLG);
  const uint8_t tec  = mcp_lee(REG_TEC);
  const uint8_t rec  = mcp_lee(REG_REC);

  Serial.print(F("    EFLG=0x")); Serial.print(eflg, HEX);
  Serial.print(F("  TEC="));      Serial.print(tec);
  Serial.print(F("  REC="));      Serial.println(rec);

  if (eflg || tec || rec) {
    Serial.println(F("    -> AVISO: hay errores contados. En lazo cerrado"));
    Serial.println(F("       deberian estar en cero."));
    return false;
  }
  Serial.println(F("    -> OK: todo en cero."));
  return true;
}

/* ========================================================================= */

void setup()
{
  Serial.begin(115200);
  while (!Serial) { }
  delay(200);

  Serial.println(F("\n================================================================"));
  Serial.println(F("  ISLA DEL SOL - AUX - Prueba del modulo CAN (HW-184)"));
  Serial.println(F("  Lazo cerrado: sin bateria, sin BMS y sin bus"));
  Serial.println(F("================================================================"));
  Serial.println(F("  CS=D9  INT=D2  SI=D11  SO=D12  SCK=D13   (DC-010)"));
  Serial.println(F("  NO valida el transceptor TJA1050 ni el cableado del bus:"));
  Serial.println(F("  eso necesita un segundo nodo."));

  pinMode(PIN_SS, OUTPUT);          /* ⚠️ DC-010: si queda de entrada, adios SPI */
  pinMode(PIN_CS, OUTPUT);
  cs_sube();
  pinMode(PIN_INT, INPUT_PULLUP);

  SPI.begin();

  if (!paso1_spi())          { fallas++; }
  else if (!paso2_registros()) { fallas++; }
  else {
    if (!paso3_cristal())      fallas++;
    if (!paso4_ida_y_vuelta()) fallas++;
    if (!paso5_errores())      fallas++;
  }

  Serial.println(F("\n----------------------------------------------------------------"));
  if (fallas == 0) {
    Serial.println(F("  RESULTADO: el modulo responde y el lazo cierra limpio."));
    Serial.print  (F("  Cristal medido: ")); Serial.print(cristalMHz);
    Serial.println(F(" MHz."));
    Serial.println(F("  Sigue: el segundo modulo, para probar el transceptor"));
    Serial.println(F("  y simular el BMS (DC-030)."));
  } else {
    Serial.print  (F("  RESULTADO: "));
    Serial.print(fallas);
    Serial.println(F(" paso(s) con falla. Ver arriba."));
  }
  Serial.println(F("----------------------------------------------------------------"));
  Serial.println(F("\n  Ahora una trama por segundo, para dejarlo corriendo:"));
}

void loop()
{
  static uint32_t n = 0, buenas = 0;

  if (fallas) { delay(1000); return; }

  mcp_escribe(REG_CANINTF, 0x00);
  mcp_rts0();

  const uint32_t t0 = micros();
  bool vino = false;
  while ((uint32_t)(micros() - t0) < 20000UL) {
    if (digitalRead(PIN_INT) == LOW) { vino = true; break; }
  }
  const uint32_t us = (uint32_t)(micros() - t0);

  n++;
  if (vino) {
    bool bien = (mcp_lee(REG_RXB0DLC) & 0x0F) == 8;
    for (uint8_t i = 0; i < 8 && bien; i++)
      if (mcp_lee(REG_RXB0D0 + i) != DATOS[i]) bien = false;
    if (bien) buenas++;
    mcp_escribe(REG_CANINTF, 0x00);
  }

  Serial.print(F("  trama ")); Serial.print(n);
  Serial.print(F("  ")); Serial.print(vino ? F("volvio") : F("SE PERDIO"));
  if (vino) { Serial.print(F(" en ")); Serial.print(us); Serial.print(F(" us")); }
  Serial.print(F("   buenas=")); Serial.print(buenas);
  Serial.print('/'); Serial.print(n);
  Serial.print(F("   TEC=")); Serial.print(mcp_lee(REG_TEC));
  Serial.print(F(" REC=")); Serial.print(mcp_lee(REG_REC));
  Serial.print(F(" EFLG=0x")); Serial.println(mcp_lee(REG_EFLG), HEX);

  delay(1000);
}
