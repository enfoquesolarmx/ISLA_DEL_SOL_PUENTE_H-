/*
 * =============================================================================
 *  ISLA DEL SOL - Prueba de CAN con DOS NODOS
 *  Lo que el lazo cerrado no pudo probar: el transceptor y el cable
 * -----------------------------------------------------------------------------
 *  El 29-nov-2026 la prueba en lazo cerrado paso limpia -- SPI, registros,
 *  cristal de 8 MHz medido, 31/31 tramas, cero errores. Pero toda esa prueba
 *  ocurrio **adentro del MCP2515**: el TJA1050 ni se entero.
 *
 *  Esto prueba lo que falta:
 *
 *    - que el transceptor de verdad maneja el bus
 *    - que CANH y CANL llegan de una tarjeta a la otra
 *    - que las dos comparten tierra
 *    - **si hace falta terminacion a esta distancia**
 *
 * -----------------------------------------------------------------------------
 *  EL EXPERIMENTO DE LA TERMINACION
 *
 *  Hoy no hay resistencias de 120 ohm en la mesa: todas estan ocupadas en el
 *  bias de CA y en los pull-ups del I2C. Asi que se corre **sin terminacion**,
 *  y eso no es conformarse: es la pregunta bien hecha.
 *
 *    tiempo de bit a 500 kbps            2 us
 *    ida y vuelta en 30 cm de cable      ~3 ns       <- 600 veces mas rapido
 *
 *  A esta distancia la terminacion **no esta haciendo trabajo de linea de
 *  transmision.** Lo unico que si hace es dar un camino de baja impedancia
 *  para que el estado recesivo se restablezca: sin ella, ese camino son los
 *  ~25 kohm de los dos transceptores contra la capacitancia del bus, y ahi
 *  la constante de tiempo si se acerca al tiempo de bit.
 *
 *  **Los contadores lo contestan y no hay que opinar:**
 *
 *    TEC=0 REC=0 EFLG=0x00, sin huecos  ->  a 30 cm no hacia falta
 *    TEC o REC subiendo, o huecos       ->  si hace falta, y aqui esta la prueba
 *
 *  ⚠️ Para el bus real con el BMS -- cable de red, un par de metros -- **si
 *  hacen falta las dos**, una por extremo. Lo dice DC-010 y esta prueba no lo
 *  cambia: un resultado a 30 cm no se extrapola a 2 m.
 *
 * -----------------------------------------------------------------------------
 *  COMO SE CORRE
 *
 *  **El mismo sketch en los dos Nano.** El papel lo elige un cable:
 *
 *      D7 al aire  -> NODO 1   (manda 0x101, espera 0x102)
 *      D7 a GND    -> NODO 2   (manda 0x102, espera 0x101)
 *
 *  Cableado de cada modulo (DC-010):
 *
 *      HW-184     VCC  GND  CS   SO   SI   SCK  INT
 *      Nano        5V  GND  D9  D12  D11  D13   D2
 *
 *  Entre las dos tarjetas:   CANH -- CANH    CANL -- CANL
 *
 *  ⚠️⚠️ **Y GND CON GND.** CAN es diferencial pero **no esta aislado**: si
 *  cada Nano cuelga de una fuente distinta sin tierra comun, los
 *  transceptores quedan fuera de su rango de modo comun y el bus no funciona.
 *  Si los dos estan en el mismo USB de la PC ya la comparten; si no, un cable
 *  de GND, obligatorio. Por eso el RJ45 de Pylontech lleva pin 6 = GND.
 *
 *  ⚠️ D10 (SS) queda como SALIDA. Si se deja de entrada y le llega un nivel
 *     bajo, el SPI del AVR se pasa a esclavo y el CAN se cae. (DC-010)
 *
 *  Arranque los dos en cualquier orden: el que quede solo se va a BUS-OFF por
 *  falta de reconocimiento, y se recupera solo cuando aparece el otro. Eso
 *  tambien esta contado y reportado, porque **es la prueba de que el
 *  reconocimiento viaja**: sin el otro nodo no hay ACK, y sin ACK hay error.
 * =============================================================================
 */

#include <SPI.h>

#define PIN_CS     9
#define PIN_INT    2
#define PIN_SS    10
#define PIN_PAPEL  7        /* al aire = nodo 1 ; a GND = nodo 2 */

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
#define REG_TXB0SIDH    0x31
#define REG_TXB0D0      0x36
#define REG_RXB0CTRL    0x60
#define REG_RXB0SIDH    0x61
#define REG_RXB0SIDL    0x62
#define REG_RXB0DLC     0x65
#define REG_RXB0D0      0x66

#define MODO_NORMAL     0x00
#define MODO_CONFIG     0x80

/* ---- Bits de EFLG ------------------------------------------------------ */
#define EFLG_TXBO       0x20      /* bus-off: dejo de transmitir            */
#define EFLG_TXEP       0x10      /* pasivo de transmision (TEC >= 128)     */
#define EFLG_RXEP       0x08      /* pasivo de recepcion                    */
#define EFLG_RX0OVR     0x40      /* se desbordo el buzon 0                 */

/*  Bytes 4..7 de cada trama: patron fijo, para cazar corrupcion. */
static const uint8_t PATRON[4] = { 0xA5, 0x5A, 0xA5, 0x5A };

static SPISettings spiCfg(4000000, MSBFIRST, SPI_MODE0);

static uint16_t idMio, idOtro;
static uint8_t  nodo;

/* ---- Estadistica ------------------------------------------------------- */
static uint32_t nMandadas = 0, nRecibidas = 0;
static uint32_t nPerdidas = 0, nCorruptas = 0, nAjenas = 0;
static uint32_t nBusOff   = 0, nDesbordes = 0;
static uint32_t contadorTx = 0;
static uint32_t ultimoRx   = 0;
static bool     huboRx     = false;
static uint32_t tReporte   = 0;
static uint8_t  peorTec = 0, peorRec = 0, peorEflg = 0;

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
  delay(10);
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

static void mcp_lee_n(uint8_t dir, uint8_t *dst, uint8_t n)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_LEE);
  SPI.transfer(dir);
  for (uint8_t i = 0; i < n; i++) dst[i] = SPI.transfer(0x00);
  cs_sube();
  SPI.endTransaction();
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

/*  READ STATUS: una sola transaccion trae los avisos que importan.
 *      bit 0 = RX0IF (hay trama)      bit 2 = TXB0 ocupado
 */
static uint8_t mcp_estado(void)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_ESTADO);
  const uint8_t v = SPI.transfer(0x00);
  cs_sube();
  SPI.endTransaction();
  return v;
}

static void mcp_rts0(void)
{
  SPI.beginTransaction(spiCfg);
  cs_baja(); SPI.transfer(CMD_RTS_TX0); cs_sube();
  SPI.endTransaction();
}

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
 *  Puesta a punto del controlador
 * ========================================================================= */

static bool arranca_nodo(void)
{
  mcp_reset();

  if ((mcp_lee(REG_CANSTAT) & 0xE0) != MODO_CONFIG) {
    Serial.println(F("  FALLA: el MCP2515 no respondio al RESET."));
    Serial.println(F("         Revisar CS->D9, SI->D11, SO->D12, SCK->D13 y los 5 V."));
    return false;
  }

  /*  500 kbps con cristal de 8 MHz, medido en banco el 29-nov (DC-010). */
  mcp_escribe(REG_CNF1, 0x00);
  mcp_escribe(REG_CNF2, 0x90);
  mcp_escribe(REG_CNF3, 0x02);

  /*  RXM = 11: recibe cualquier ID. El filtrado de verdad lo hara el driver
   *  del BMS; aqui queremos VER lo que llegue, incluso lo que no esperabamos.
   */
  mcp_escribe(REG_RXB0CTRL, 0x60);
  mcp_escribe(REG_CANINTE, 0x00);       /* se sondea por SPI, sin interrupcion */
  mcp_escribe(REG_CANINTF, 0x00);

  /*  La cabecera no cambia: se carga una vez. */
  uint8_t cab[5];
  cab[0] = (uint8_t)(idMio >> 3);
  cab[1] = (uint8_t)((idMio & 0x07) << 5);
  cab[2] = 0x00;
  cab[3] = 0x00;
  cab[4] = 0x08;                        /* DLC = 8 */
  mcp_escribe_n(REG_TXB0SIDH, cab, 5);

  if (!mcp_modo(MODO_NORMAL)) {
    Serial.println(F("  FALLA: no entro en modo Normal."));
    return false;
  }
  return true;
}

/*  Bus-off: el nodo se callo porque acumulo 256 errores de transmision.
 *  Pasar por Configuracion y volver a Normal pone los contadores en cero.
 */
static void recupera_busoff(void)
{
  nBusOff++;
  Serial.print(F("\n  *** BUS-OFF #")); Serial.print(nBusOff);
  Serial.println(F(" -- nadie esta reconociendo las tramas."));
  Serial.println(F("      Causas: el otro nodo apagado, CANH/CANL cruzados o"));
  Serial.println(F("      abiertos, o las tierras sin unir. Reintentando...\n"));

  mcp_modo(MODO_CONFIG);
  delay(2);
  mcp_modo(MODO_NORMAL);
}

/* ========================================================================= */

void setup()
{
  Serial.begin(115200);
  while (!Serial) { }
  delay(200);

  pinMode(PIN_PAPEL, INPUT_PULLUP);
  delay(2);
  nodo = (digitalRead(PIN_PAPEL) == LOW) ? 2 : 1;

  idMio  = (nodo == 1) ? 0x101 : 0x102;
  idOtro = (nodo == 1) ? 0x102 : 0x101;

  pinMode(PIN_SS, OUTPUT);
  pinMode(PIN_CS, OUTPUT);
  cs_sube();
  pinMode(PIN_INT, INPUT_PULLUP);
  SPI.begin();

  Serial.println(F("\n================================================================"));
  Serial.println(F("  ISLA DEL SOL - Prueba de CAN con DOS NODOS"));
  Serial.println(F("  Esto SI prueba el TJA1050, el cable y las tierras"));
  Serial.println(F("================================================================"));
  Serial.print  (F("  Soy el NODO ")); Serial.print(nodo);
  Serial.print  (F("   mando 0x")); Serial.print(idMio, HEX);
  Serial.print  (F("   espero 0x")); Serial.println(idOtro, HEX);
  Serial.println(F("  (D7 al aire = nodo 1 ; D7 a GND = nodo 2)"));
  Serial.println(F("  500 kbps, cristal de 8 MHz.  SIN TERMINACION."));
  Serial.println(F("  Si TEC, REC y EFLG se quedan en cero y no hay huecos,"));
  Serial.println(F("  a esta distancia la terminacion no hacia falta."));
  Serial.println(F("----------------------------------------------------------------"));

  if (!arranca_nodo()) { while (1) { delay(1000); } }

  Serial.println(F("  Controlador listo. Mandando lo mas rapido que se pueda.\n"));
  tReporte = millis();
}

void loop()
{
  /* ---- Mandar, si el buzon esta libre --------------------------------- */
  const uint8_t est = mcp_estado();

  if ((est & 0x04) == 0) {              /* TXB0 libre */
    uint8_t d[8];
    d[0] = (uint8_t)(contadorTx);
    d[1] = (uint8_t)(contadorTx >> 8);
    d[2] = (uint8_t)(contadorTx >> 16);
    d[3] = (uint8_t)(contadorTx >> 24);
    d[4] = PATRON[0]; d[5] = PATRON[1]; d[6] = PATRON[2]; d[7] = PATRON[3];
    mcp_escribe_n(REG_TXB0D0, d, 8);
    mcp_rts0();
    contadorTx++;
    nMandadas++;
  }

  /* ---- Recibir --------------------------------------------------------- */
  if (est & 0x01) {                     /* RX0IF: hay trama */
    uint8_t cab[5];
    mcp_lee_n(REG_RXB0SIDH, cab, 5);
    const uint16_t id  = ((uint16_t)cab[0] << 3) | (cab[1] >> 5);
    const uint8_t  dlc = cab[4] & 0x0F;

    uint8_t d[8];
    mcp_lee_n(REG_RXB0D0, d, 8);
    mcp_escribe(REG_CANINTF, 0x00);

    if (id != idOtro) {
      nAjenas++;
    } else if (dlc != 8 || d[4] != PATRON[0] || d[5] != PATRON[1] ||
               d[6] != PATRON[2] || d[7] != PATRON[3]) {
      nCorruptas++;
    } else {
      const uint32_t c = (uint32_t)d[0] | ((uint32_t)d[1] << 8) |
                         ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
      if (huboRx && c > ultimoRx + 1) nPerdidas += (c - ultimoRx - 1);
      if (!huboRx) {
        Serial.print(F("  >>> PRIMERA TRAMA DEL OTRO NODO. El transceptor, el"));
        Serial.println(F(" cable y las tierras sirven.\n"));
      }
      ultimoRx = c;
      huboRx   = true;
      nRecibidas++;
    }
  }

  /* ---- Vigilar los errores -------------------------------------------- */
  const uint8_t eflg = mcp_lee(REG_EFLG);
  if (eflg & EFLG_RX0OVR) {
    nDesbordes++;
    mcp_modifica(REG_EFLG, EFLG_RX0OVR, 0x00);
  }
  if (eflg & EFLG_TXBO) recupera_busoff();

  /* ---- Reporte cada segundo ------------------------------------------- */
  const uint32_t ahora = millis();
  if (ahora - tReporte >= 1000) {
    tReporte = ahora;

    const uint8_t tec = mcp_lee(REG_TEC);
    const uint8_t rec = mcp_lee(REG_REC);
    const uint8_t ef  = mcp_lee(REG_EFLG);
    if (tec > peorTec)  peorTec  = tec;
    if (rec > peorRec)  peorRec  = rec;
    peorEflg |= ef;

    Serial.print(F("  N")); Serial.print(nodo);
    Serial.print(F("  mandadas=")); Serial.print(nMandadas);
    Serial.print(F("  recibidas=")); Serial.print(nRecibidas);
    Serial.print(F("  perdidas=")); Serial.print(nPerdidas);
    Serial.print(F("  corruptas=")); Serial.print(nCorruptas);
    if (nAjenas)    { Serial.print(F("  ajenas="));    Serial.print(nAjenas); }
    if (nDesbordes) { Serial.print(F("  desbordes=")); Serial.print(nDesbordes); }
    Serial.print(F("   TEC=")); Serial.print(tec);
    Serial.print(F(" REC=")); Serial.print(rec);
    Serial.print(F(" EFLG=0x")); Serial.print(ef, HEX);

    if (ef & EFLG_TXEP)      Serial.print(F("  <<< PASIVO TX"));
    else if (ef & EFLG_RXEP) Serial.print(F("  <<< PASIVO RX"));
    Serial.println();

    /*  El veredicto, cada diez segundos, para no ensuciar. */
    static uint8_t cuenta = 0;
    if (++cuenta >= 10) {
      cuenta = 0;
      Serial.print(F("      --- peor TEC=")); Serial.print(peorTec);
      Serial.print(F("  peor REC=")); Serial.print(peorRec);
      Serial.print(F("  EFLG acumulado=0x")); Serial.print(peorEflg, HEX);
      Serial.print(F("  bus-off=")); Serial.print(nBusOff);
      if (!huboRx) {
        Serial.println(F("   <<< NO HA LLEGADO NADA DEL OTRO NODO"));
      } else if (peorTec == 0 && peorRec == 0 && peorEflg == 0 &&
                 nPerdidas == 0 && nCorruptas == 0) {
        Serial.println(F("   <<< LIMPIO: sin terminacion no hizo falta"));
      } else {
        Serial.println(F("   <<< HUBO ERRORES: aqui si hace falta terminar"));
      }
    }
  }
}
