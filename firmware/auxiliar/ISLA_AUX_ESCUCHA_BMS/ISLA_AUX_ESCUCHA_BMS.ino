/*
 * =============================================================================
 *  ISLA DEL SOL - Escucha pasiva del bus BMS <-> inversor
 *  Modo LISTEN-ONLY: no transmite, no reconoce, no estorba
 * -----------------------------------------------------------------------------
 *  PARA QUE. DC-030 fijo el protocolo PYLON LV a partir de la especificacion.
 *  Esto lo contrasta contra **una conversacion real que ya funciona**:
 *  LuxPower SNA 6k hablando con dos Pylontech en paralelo.
 *
 *  Lo que la bateria manda ya lo tenemos en papel. **El premio es lo que manda
 *  el INVERSOR**, que no esta documentado en ningun lado: DC-030 dice que
 *  nosotros mandamos 0x305 con ocho ceros, y eso salio de la especificacion,
 *  no de ver que acepta esta bateria. Un inversor comercial que la bateria ya
 *  acepta es la respuesta, y no se puede deducir: se observa.
 *
 *  Y de paso contesta cosas que nunca estan escritas:
 *    - si hay peticion o es pura difusion periodica
 *    - cada cuanto manda cada mensaje de verdad
 *    - si la bateria espera algo antes de empezar a hablar
 *
 *  ⚠️ **NO es "el estandar de la industria".** Es UN inversor y UNA bateria:
 *  una muestra de uno. Pero es algo mejor que un estandar -- es una
 *  conversacion que funciona. Donde la especificacion y la captura no
 *  coincidan, gana la captura.
 *
 * -----------------------------------------------------------------------------
 *  ⚠️⚠️  TRES CONDICIONES, Y NINGUNA ES OPCIONAL
 *
 *  1. **LA LAPTOP EN BATERIA, DESCONECTADA DE LA PARED.** El pin 6 del RJ45 es
 *     GND: al conectarnos atamos la tierra de la laptop a la referencia del
 *     banco. Con el cargador puesto, la diferencia de potencial entre la
 *     tierra del edificio y la del banco se descarga por este cable.
 *
 *  2. **J1 ABIERTO** en nuestro modulo. El bus ya tiene sus dos terminaciones
 *     (inversor y bateria maestra); una tercera lo desbalancea.
 *
 *  3. **MODO LISTEN-ONLY**, que es lo que hace este sketch. Abrir J1 NO basta:
 *     un nodo en modo Normal **reconoce (ACK) todo lo que oye** aunque nunca
 *     transmita, y eso altera el bus que se quiere espiar -- hace que un
 *     mensaje que nadie debio reconocer aparezca entregado. En listen-only el
 *     MCP2515 no transmite NI reconoce: es electricamente invisible.
 *
 *  Al insertar el derivador hay que desconectar un momento el cable CAN, y el
 *  inversor va a registrar perdida de comunicacion con el BMS. No es
 *  peligroso -- cae a sus propios limites -- pero hagalo sin carga critica.
 *
 * -----------------------------------------------------------------------------
 *  CABLEADO
 *      HW-184     VCC  GND  CS   SO   SI   SCK  INT
 *      Nano        5V  GND  D9  D12  D11  D13   D2
 *
 *      Del bus:   CANH = pin 4 del RJ45     CANL = pin 5     GND = pin 6
 *
 *  ⚠️ El puerto **CAN** de la Pylontech, no el de enlace RS485 entre baterias:
 *     son buses distintos y pines distintos.
 *
 * -----------------------------------------------------------------------------
 *  COMO ATRIBUIR QUIEN MANDA QUE
 *
 *  CAN no lleva direccion de origen: en la captura todo se ve igual. El truco:
 *
 *      **Desconecte el inversor y vea que IDs desaparecen.**
 *      Los que se van son suyos; los que siguen son de la bateria.
 *
 *  Dos capturas y la atribucion queda resuelta sin adivinar.
 * =============================================================================
 */

#include <SPI.h>

#define PIN_CS     9
#define PIN_INT    2
#define PIN_SS    10

#define CMD_RESET       0xC0
#define CMD_LEE         0x03
#define CMD_ESCRIBE     0x02
#define CMD_MODIFICA    0x05
#define CMD_ESTADO      0xA0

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
#define REG_RXB0CTRL    0x60
#define REG_RXB0SIDH    0x61
#define REG_RXB1CTRL    0x70
#define REG_RXB1SIDH    0x71

#define MODO_CONFIG     0x80
#define MODO_ESCUCHA    0x60      /* REQOP = 011, listen-only */

#define MAX_IDS         20
#define RESUMEN_MS   15000UL

static SPISettings spiCfg(4000000, MSBFIRST, SPI_MODE0);

struct Visto {
  uint16_t id;
  uint16_t n;
  uint32_t ultimo;      /* millis de la ultima vez            */
  uint32_t sumaPer;     /* suma de periodos, para el promedio */
  uint16_t minPer, maxPer;
  uint8_t  dlc;
  uint8_t  d[8];
};

static Visto tabla[MAX_IDS];
static uint8_t  nIds     = 0;
static uint32_t nTramas  = 0;
static uint16_t nDesbordes = 0;   /* veces que se perdio al menos una trama */
static uint32_t tResumen = 0;
static uint32_t tArranque = 0;

/* =========================================================================
 *  SPI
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
  SPI.transfer(CMD_LEE); SPI.transfer(dir);
  const uint8_t v = SPI.transfer(0x00);
  cs_sube();
  SPI.endTransaction();
  return v;
}

static void mcp_lee_n(uint8_t dir, uint8_t *dst, uint8_t n)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_LEE); SPI.transfer(dir);
  for (uint8_t i = 0; i < n; i++) dst[i] = SPI.transfer(0x00);
  cs_sube();
  SPI.endTransaction();
}

static void mcp_escribe(uint8_t dir, uint8_t val)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_ESCRIBE); SPI.transfer(dir); SPI.transfer(val);
  cs_sube();
  SPI.endTransaction();
}

static void mcp_modifica(uint8_t dir, uint8_t mascara, uint8_t val)
{
  SPI.beginTransaction(spiCfg);
  cs_baja();
  SPI.transfer(CMD_MODIFICA); SPI.transfer(dir);
  SPI.transfer(mascara); SPI.transfer(val);
  cs_sube();
  SPI.endTransaction();
}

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
 *  Decodificadores, segun la tabla de DC-030
 *  Si lo que imprimen cuadra con la pantalla del LuxPower, la tabla queda
 *  confirmada contra la realidad en vez de contra el papel.
 * ========================================================================= */

/*  ⚠️ `bms_` adelante a proposito. La primera version se llamaba `u16` y `s16`
 *  a secas, y NO compilo en el IDE: "redeclared as different kind of symbol".
 *  `u16` ya existe como TIPO en los encabezados del nucleo de Arduino, asi que
 *  una funcion con ese nombre choca.
 *
 *  Esto no lo caza compilar cruzado con avr-g++ contra encabezados minimos:
 *  la colision es con el NUCLEO, que el remedo no tiene. Nombres de tres
 *  letras en el espacio global de un .ino son una apuesta; el prefijo la quita.
 */
static uint16_t bms_u16(const uint8_t *d) { return (uint16_t)d[0] | ((uint16_t)d[1] << 8); }
static int16_t  bms_s16(const uint8_t *d) { return (int16_t)bms_u16(d); }

/*  Imprime un valor escalado por 10 o por 100 sin usar flotantes. */
static void bms_dec(int32_t v, uint8_t div)
{
  if (v < 0) { Serial.print('-'); v = -v; }
  Serial.print(v / div); Serial.print('.');
  if (div == 100 && (v % 100) < 10) Serial.print('0');
  Serial.print(v % div);
}

static void decodifica(uint16_t id, const uint8_t *d, uint8_t dlc)
{
  switch (id) {
    case 0x351:
      if (dlc < 6) break;
      Serial.print(F("  | V carga ")); bms_dec(bms_u16(d), 10);
      Serial.print(F(" V   I carga max ")); bms_dec(bms_u16(d + 2), 10);
      Serial.print(F(" A   I descarga max ")); bms_dec(bms_u16(d + 4), 10);
      Serial.print(F(" A"));
      break;

    case 0x355:
      if (dlc < 4) break;
      Serial.print(F("  | SOC ")); Serial.print(bms_u16(d));
      Serial.print(F(" %   SOH ")); Serial.print(bms_u16(d + 2)); Serial.print(F(" %"));
      break;

    case 0x356:
      if (dlc < 6) break;
      Serial.print(F("  | banco ")); bms_dec(bms_u16(d), 100);
      Serial.print(F(" V   ")); bms_dec(bms_s16(d + 2), 10);
      Serial.print(F(" A   ")); bms_dec(bms_s16(d + 4), 10);
      Serial.print(F(" gC"));
      break;

    case 0x359:
      if (dlc < 5) break;
      Serial.print(F("  | protec 0x")); Serial.print(bms_u16(d), HEX);
      Serial.print(F("  alarma 0x")); Serial.print(bms_u16(d + 2), HEX);
      Serial.print(F("  modulos ")); Serial.print(d[4]);
      break;

    case 0x35C:
      if (dlc < 1) break;
      Serial.print(F("  | carga "));
      Serial.print((d[0] & 0x80) ? F("SI") : F("NO"));
      Serial.print(F("   descarga "));
      Serial.print((d[0] & 0x40) ? F("SI") : F("NO"));

      /*  EL MOMENTO EXACTO EN QUE CAMBIAN LOS PERMISOS.
       *
       *  Es la medicion que paga el apagon. DC-030 dice que si el latido
       *  `0x305` se calla, la bateria «considera el enlace muerto y cierra
       *  los permisos» -- pero NO dice en cuanto tiempo, porque eso se
       *  escribio antes de tener una bateria en la mesa. Ese plazo es el que
       *  le falta a la regla, y se mide una sola vez: al desconectar el
       *  inversor, cuando el latido deja de llegar.
       *
       *  Marcarlo a gritos en el renglon, en vez de dejarlo escondido entre
       *  cientos de lineas iguales, es la diferencia entre tener el dato y
       *  tener que buscarlo a ojo en el log despues.
       */
      {
        static bool  hayPrevio = false;
        static uint8_t previo  = 0;
        const uint8_t ahora35C = (uint8_t)(d[0] & 0xC0);

        if (hayPrevio && ahora35C != previo) {
          Serial.print(F("   <<<<<< CAMBIARON LOS PERMISOS, de 0x"));
          Serial.print(previo, HEX);
          Serial.print(F(" a 0x"));
          Serial.print(ahora35C, HEX);
        }
        previo = ahora35C;
        hayPrevio = true;
      }
      break;

    case 0x35E:
      Serial.print(F("  | fabricante \""));
      for (uint8_t i = 0; i < dlc; i++)
        Serial.print((d[i] >= 32 && d[i] < 127) ? (char)d[i] : '.');
      Serial.print('"');
      break;

    case 0x305:
      Serial.print(F("  | <<< DEL INVERSOR (latido de DC-030)"));
      break;

    default:
      Serial.print(F("  | <<< NO ESTA EN DC-030"));
      break;
  }
}

/* =========================================================================
 *  Tabla de IDs vistos
 * ========================================================================= */

static void anota(uint16_t id, const uint8_t *d, uint8_t dlc, uint32_t ahora)
{
  uint8_t i;
  for (i = 0; i < nIds; i++) if (tabla[i].id == id) break;

  if (i == nIds) {
    if (nIds >= MAX_IDS) return;
    nIds++;
    tabla[i].id     = id;
    tabla[i].n      = 0;
    tabla[i].sumaPer = 0;
    tabla[i].minPer = 0xFFFF;
    tabla[i].maxPer = 0;
    tabla[i].ultimo = ahora;
  } else {
    const uint32_t per = ahora - tabla[i].ultimo;
    tabla[i].ultimo = ahora;
    if (per < 65535UL) {
      tabla[i].sumaPer += per;
      if (per < tabla[i].minPer) tabla[i].minPer = (uint16_t)per;
      if (per > tabla[i].maxPer) tabla[i].maxPer = (uint16_t)per;
    }
  }
  tabla[i].n++;
  tabla[i].dlc = dlc;
  for (uint8_t k = 0; k < 8; k++) tabla[i].d[k] = (k < dlc) ? d[k] : 0;
}

static void resumen(void)
{
  const uint32_t seg = (millis() - tArranque) / 1000UL;

  Serial.println(F("\n================ RESUMEN ================"));
  Serial.print(F("  ")); Serial.print(seg); Serial.print(F(" s de escucha, "));
  Serial.print(nTramas); Serial.print(F(" tramas, "));
  Serial.print(nIds); Serial.println(F(" identificadores distintos"));

  /*  Lo primero que hay que saber de un registro: si esta completo. */
  if (nDesbordes == 0) {
    Serial.println(F("  registro COMPLETO: ningun desbordamiento"));
  } else {
    Serial.print(F("  !! INCOMPLETO: "));
    Serial.print(nDesbordes);
    Serial.println(F(" desbordamientos -- faltan tramas en el log"));
  }

  Serial.println(F("   ID     veces   periodo ms (min/prom/max)"));

  for (uint8_t i = 0; i < nIds; i++) {
    Serial.print(F("  0x")); Serial.print(tabla[i].id, HEX);
    Serial.print(F("  ")); Serial.print(tabla[i].n);
    if (tabla[i].n > 1) {
      Serial.print(F("\t ")); Serial.print(tabla[i].minPer);
      Serial.print('/');     Serial.print(tabla[i].sumaPer / (tabla[i].n - 1));
      Serial.print('/');     Serial.print(tabla[i].maxPer);
    } else {
      Serial.print(F("\t (una sola vez)"));
    }
    Serial.println();
  }
  Serial.print(F("  TEC=")); Serial.print(mcp_lee(REG_TEC));
  Serial.print(F(" REC=")); Serial.print(mcp_lee(REG_REC));
  Serial.print(F(" EFLG=0x")); Serial.println(mcp_lee(REG_EFLG), HEX);
  Serial.println(F("=========================================\n"));
}

/* ========================================================================= */

void setup()
{
  /*  500 000 y no 115 200. Los seis mensajes de la bateria llegan en rafaga
   *  y cada renglon son ~70 caracteres: a 115 200 eso son 6 ms por trama, mas
   *  de lo que tarda en llegar la siguiente, y con solo dos buzones la
   *  tercera se cae. A 500 000 baja a 1.4 ms y la rafaga cabe.
   *
   *  ⚠️ Ponga el monitor serial en 500000 o no vera mas que basura.
   */
  Serial.begin(500000);
  while (!Serial) { }
  delay(200);

  pinMode(PIN_SS, OUTPUT);
  pinMode(PIN_CS, OUTPUT);
  cs_sube();
  pinMode(PIN_INT, INPUT_PULLUP);
  SPI.begin();

  Serial.println(F("\n================================================================"));
  Serial.println(F("  ISLA DEL SOL - Escucha pasiva del bus BMS <-> inversor"));
  Serial.println(F("  LISTEN-ONLY: no transmite, no reconoce, no estorba"));
  Serial.println(F("================================================================"));
  Serial.println(F("  !! LAPTOP EN BATERIA, SIN CARGADOR."));
  Serial.println(F("  !! J1 ABIERTO en el modulo (el bus ya tiene sus dos)."));
  Serial.println(F("  CANH = pin 4 del RJ45   CANL = pin 5   GND = pin 6"));
  Serial.println(F("----------------------------------------------------------------"));

  mcp_reset();
  if ((mcp_lee(REG_CANSTAT) & 0xE0) != MODO_CONFIG) {
    Serial.println(F("  FALLA: el MCP2515 no respondio al RESET."));
    while (1) { delay(1000); }
  }

  /*  500 kbps con cristal de 8 MHz, medido en banco el 29-nov (DC-010). */
  mcp_escribe(REG_CNF1, 0x00);
  mcp_escribe(REG_CNF2, 0x90);
  mcp_escribe(REG_CNF3, 0x02);

  /*  Los DOS buzones, aceptando cualquier ID, con desbordamiento de RXB0 a
   *  RXB1 (bit BUKT). Con uno solo se pierden tramas cuando llegan pegadas:
   *  eso costo 0.5 % de perdidas en la prueba de dos nodos del 29-nov.
   */
  mcp_escribe(REG_RXB0CTRL, 0x64);     /* RXM = 11, BUKT = 1 */
  mcp_escribe(REG_RXB1CTRL, 0x60);     /* RXM = 11           */
  mcp_escribe(REG_CANINTE, 0x00);
  mcp_escribe(REG_CANINTF, 0x00);

  if (!mcp_modo(MODO_ESCUCHA)) {
    Serial.println(F("  FALLA: no entro en modo listen-only."));
    while (1) { delay(1000); }
  }

  Serial.println(F("  Escuchando. Cada trama se imprime y cada 15 s va un resumen."));
  Serial.println(F("  Para saber QUIEN manda que: desconecte el inversor y vea"));
  Serial.println(F("  cuales IDs desaparecen.\n"));

  tArranque = millis();
  tResumen  = tArranque;
}

void loop()
{
  const uint8_t est = mcp_estado();

  for (uint8_t buzon = 0; buzon < 2; buzon++) {
    if ((est & (buzon ? 0x02 : 0x01)) == 0) continue;

    const uint8_t base = buzon ? REG_RXB1SIDH : REG_RXB0SIDH;
    uint8_t cab[5], d[8];
    mcp_lee_n(base, cab, 5);
    mcp_lee_n((uint8_t)(base + 5), d, 8);
    mcp_escribe(REG_CANINTF, 0x00);

    const uint16_t id  = ((uint16_t)cab[0] << 3) | (cab[1] >> 5);
    const uint8_t  dlc = cab[4] & 0x0F;
    const uint32_t ahora = millis();

    nTramas++;
    anota(id, d, dlc, ahora);

    Serial.print(ahora);
    Serial.print(F("  0x"));
    if (id < 0x100) Serial.print('0');
    Serial.print(id, HEX);
    Serial.print(F("  ["));
    Serial.print(dlc);
    Serial.print(F("] "));
    for (uint8_t i = 0; i < dlc; i++) {
      if (d[i] < 0x10) Serial.print('0');
      Serial.print(d[i], HEX);
      Serial.print(' ');
    }
    decodifica(id, d, dlc);

    /*  ¿SE ME ESCAPO ALGUNA?
     *
     *  Los seis mensajes de la bateria llegan en rafaga, uno tras otro en
     *  pocos milisegundos. Solo hay DOS buzones de recepcion, asi que si
     *  imprimir un renglon tarda mas que lo que falta para la siguiente
     *  trama, la tercera se pierde y el log sale incompleto SIN DECIRLO.
     *
     *  En un tiro unico, saber que el registro esta completo vale tanto como
     *  el registro. Los bits 6 y 7 de EFLG (RX0OVR y RX1OVR) quedan trabados
     *  cuando eso pasa: se leen aqui, se gritan en el renglon donde ocurrio
     *  y se limpian, para que el siguiente desbordamiento tambien se vea en
     *  su sitio y no se confunda con el anterior.
     */
    {
      const uint8_t eflg = mcp_lee(REG_EFLG);
      if (eflg & 0xC0) {
        nDesbordes++;
        Serial.print(F("   <<<<<< SE PERDIO AL MENOS UNA TRAMA AQUI (EFLG=0x"));
        Serial.print(eflg, HEX);
        Serial.print(')');
        mcp_escribe(REG_EFLG, 0x00);      /* los dos bits se limpian escribiendo 0 */
      }
    }

    Serial.println();
  }

  if (millis() - tResumen >= RESUMEN_MS) {
    tResumen = millis();
    resumen();
  }
}
