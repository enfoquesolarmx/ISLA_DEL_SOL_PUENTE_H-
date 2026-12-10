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

#define REG_TXB0CTRL    0x30
#define REG_TXB0SIDH    0x31

#define MODO_CONFIG     0x80
#define MODO_NORMAL     0x00      /* REQOP = 000, participa: transmite Y ACUSA */
#define MODO_ESCUCHA    0x60      /* REQOP = 011, listen-only: ni transmite ni acusa */

/* ===========================================================================
 *  PARTICIPAR O NADA MAS MIRAR -- Y POR QUE ESTO NO ES UNA PREFERENCIA
 *
 *  La captura del 30-nov con el inversor DESCONECTADO salio asi:
 *
 *      55 922 tramas en 165 s, UN SOLO identificador (0x359),
 *      una sola carga util byte por byte, TEC=0 REC=0
 *
 *  La bateria repitio el mismo mensaje 55 922 veces y nunca paso a los otros
 *  cinco. La causa es de CAN, no del BMS:
 *
 *  **Una trama de CAN no termina hasta que ALGUIEN la acusa.** El acuse es un
 *  bit dominante que cualquier otro nodo pone en la ranura de ACK. En
 *  listen-only (`REQOP = 011`) nuestro nodo **no acusa** -- eso es justo lo
 *  que lo vuelve un observador honesto. Pero al desconectar el inversor, el
 *  unico otro nodo del bus era el nuestro. Entonces la bateria transmitia su
 *  primer mensaje, nadie lo acusaba, lo reintentaba, y **nunca avanzaba al
 *  siguiente de su ciclo**.
 *
 *  Y nuestro receptor se veia impecable --TEC=0 REC=0-- porque la trama
 *  llegaba completa y correcta; el error estaba del lado que transmite, donde
 *  no tenemos visibilidad.
 *
 *  ⚠️ **De aqui sale la regla:** listen-only sirve para pinchar un bus que YA
 *  tiene dos participantes. Con el inversor afuera hay que participar, porque
 *  si no la bateria no tiene con quien hablar.
 *
 *  LOS DOS MODOS, Y CUANDO VA CADA UNO:
 *
 *  | situacion                      | modo        | latido 0x305 |
 *  | inversor CONECTADO, tap en     | listen-only | NO -- habria |
 *  | paralelo con divisor RJ45      |             | dos nodos    |
 *  |                                |             | mandandolo   |
 *  | inversor DESCONECTADO,         | normal      | SI           |
 *  | nosotros en su lugar           |             |              |
 *
 *  ⚠️⚠️ **NUNCA en modo normal con el inversor conectado.** Serian dos nodos
 *  mandando `0x305`, los dos creyendose el inversor. Si va a pinchar en
 *  paralelo, ponga PARTICIPAR en 0.
 * =========================================================================== */

#define PARTICIPAR   1            /* 1 = normal + latido;  0 = listen-only */
#define LATIDO_MS    1000UL       /* 0x305 cada segundo, como pide DC-030  */

/*  ⚠️ ERA 20, Y 20 ERA EXACTAMENTE EL NUMERO EQUIVOCADO.
 *
 *  La bateria manda **21** identificadores. Con el tope en 20, el que llegaba
 *  de ultimo se quedaba fuera de la tabla -- y como `anota()` devuelve «vale
 *  la pena imprimir» para todo lo que no esta en la tabla, ese ID se imprimia
 *  cada 2 s aunque su carga util no cambiara nunca. Ese renglon repitiendose
 *  fue lo que delato el problema.
 *
 *  Peor: el resumen decia «20 identificadores distintos», que es el TOPE, no
 *  la cuenta. **Un instrumento reportando su propio limite como si fuera una
 *  medicion.** Esa es la clase de error que no se nota, porque el numero se ve
 *  perfectamente razonable.
 *
 *  Se descubrio comparando dos corridas: en la del 30-nov a las 13:14 quedo
 *  fuera `0x37B`, y en la de 13:20 quedo fuera `0x37E`, segun el orden de
 *  llegada. La union de las dos da 21. Ninguna de las dos, por si sola, lo
 *  habria dicho.
 *
 *  32 deja margen y el aviso de abajo avisa si algun dia no alcanza.
 */
#define MAX_IDS         32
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
static bool tablaLlena = false;   /* llegaron mas IDs de los que caben      */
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
      /*  EL CUARTO CAMPO, que DC-030 no traia. En la captura del 30-nov
       *  salio `C2 01` = 450 = 45.0 V: el voltaje MINIMO de descarga, el
       *  piso que la bateria pide respetar. Es el companero del primero.
       */
      if (dlc >= 8) {
        Serial.print(F("   V descarga min ")); bms_dec(bms_u16(d + 6), 10);
        Serial.print(F(" V"));
      }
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

    /* ===================================================================
     *  LOS QUE DC-030 NO TRAIA
     *
     *  La captura del 30-nov saco 20 identificadores, no 6. DC-030 se
     *  escribio del documento del protocolo PYLON LV, que cubre lo minimo
     *  para que un inversor funcione. La bateria manda bastante mas, y
     *  cuatro de esos sobran de utiles -- sobre todo `0x373`, que trae el
     *  desbalance entre celdas, algo que NINGUN sensor nuestro puede ver.
     *
     *  Lo que sigue se derivo de los datos crudos del 30-nov cruzados con
     *  el mapa publico del protocolo. Va marcado como DEDUCIDO, no como
     *  especificado: la prueba de cada uno es que el numero cuadra con otro
     *  mensaje que si esta documentado.
     * =================================================================== */

    case 0x373:
      /*  Celdas: minima y maxima en mV, minima y maxima en kelvin.
       *  PRUEBA: 294 K y 295 K = 20.9 y 21.9 gC, y `0x356` reporta 21.6 gC
       *  de promedio. Cuadra.
       */
      if (dlc < 8) break;
      Serial.print(F("  | celda min ")); Serial.print(bms_u16(d));
      Serial.print(F(" mV   max ")); Serial.print(bms_u16(d + 2));
      Serial.print(F(" mV   DESBALANCE "));
      Serial.print((int)(bms_u16(d + 2) - bms_u16(d)));
      Serial.print(F(" mV   T "));
      Serial.print((int)(bms_u16(d + 4) - 273));
      Serial.print(F(" a "));
      Serial.print((int)(bms_u16(d + 6) - 273));
      Serial.print(F(" gC   [DEDUCIDO]"));
      break;

    case 0x379:
      /*  Capacidad instalada en Ah.
       *  PRUEBA: salio 200, y son dos FB-L-5.12 de 100 Ah. Y `0x359` dice
       *  "modulos 2". Cuadra.
       */
      if (dlc < 2) break;
      Serial.print(F("  | capacidad instalada "));
      Serial.print(bms_u16(d));
      Serial.print(F(" Ah   [DEDUCIDO]"));
      break;

    case 0x372:
      /*  Cuenta de modulos: en linea, bloqueando carga, bloqueando
       *  descarga, fuera de linea.
       *  PRUEBA: 2 en linea y 0 en los otros tres, igual que `0x359`.
       */
      if (dlc < 8) break;
      Serial.print(F("  | modulos: "));
      Serial.print(bms_u16(d));      Serial.print(F(" en linea, "));
      Serial.print(bms_u16(d + 2));  Serial.print(F(" bloquean carga, "));
      Serial.print(bms_u16(d + 4));  Serial.print(F(" bloquean descarga, "));
      Serial.print(bms_u16(d + 6));  Serial.print(F(" fuera   [DEDUCIDO]"));
      break;

    case 0x382:
      /*  Modelo, en ASCII. Salio "UF5000" -- y por eso el pinout del RJ45
       *  del manual de la US5000 era el documento correcto: la bateria
       *  declara ella misma su familia.
       */
      Serial.print(F("  | modelo \""));
      for (uint8_t i = 0; i < dlc; i++)
        if (d[i] >= 32 && d[i] < 127) Serial.print((char)d[i]);
      Serial.print(F("\"   [DEDUCIDO]"));
      break;

    case 0x35A: case 0x37A: case 0x37C:
      /*  Banderas de dos bits por concepto, muy probablemente 10 = sano.
       *
       *  PRUEBA de que son banderas de salud: salio `AA AA AA 02 ...`, o sea
       *  el mismo patron repetido, y `0x359` reporta cero protecciones y cero
       *  alarmas. Cuadra.
       *
       *  ⚠️ LO QUE **NO** SE SOSTIENE: el reparto 4 bytes de alarmas + 4 de
       *  avisos que puse primero. Estos TRES identificadores llevan la carga
       *  util IDENTICA byte por byte, lo cual apunta a la misma estructura
       *  repetida por alcance --el banco y cada modulo-- y con los dos
       *  modulos sanos salen iguales. Si el reparto fuera 4+4, los cuatro
       *  bytes de «avisos» en cero mientras los de «alarmas» traen 0xAAAAAA02
       *  seria raro.
       *
       *  Asi que se imprime CRUDO y no se inventa el reparto. Para resolverlo
       *  hace falta una bateria con una alarma de verdad, y no la hay.
       */
      if (dlc < 8) break;
      Serial.print(F("  | banderas de salud (10 = sano, patron 0xAA)"));
      Serial.print(F("   [DEDUCIDO; el reparto de campos SIN CONFIRMAR]"));
      break;

    /* ===================================================================
     *  0x374..0x377 -- ¿DE CUAL BATERIA ES ESA CELDA?
     *
     *  `0x373` da los VALORES: la celda mas baja, la mas alta, la mas fria y
     *  la mas caliente de todo el banco. Pero no dice DONDE estan, y con dos
     *  modulos en paralelo eso es justo lo que uno quiere saber.
     *
     *  Lo dice esta familia de cuatro, que son las cadenas ASCII que estaban
     *  marcadas como desconocidas:
     *
     *      0x374  "0102"   donde esta la celda de MENOR voltaje
     *      0x375  "0101"   donde esta la de MAYOR voltaje
     *      0x376  "0102"   donde esta la mas FRIA
     *      0x377  "0101"   donde esta la mas CALIENTE
     *
     *  `0x373` trae el dato y estos cuatro traen su direccion. Van en pares.
     *
     *  LA PRUEBA de que son ubicaciones y no numeros de serie: el de minimo y
     *  el de maximo apuntan a sitios DISTINTOS ("0102" contra "0101"). Un
     *  numero de serie del modulo que reporta saldria igual en los cuatro.
     *
     *  ⚠️ EL FORMATO SIGUE SIN CONFIRMAR. Cuatro digitos que se leen natural
     *  como dos campos de dos: modulo y celda. Pero en esta captura los
     *  cuatro apuntan al modulo "01", y el "02" nunca aparece como modulo --
     *  asi que tambien podria ser un indice corrido de celda, o modulo y
     *  celda al reves.
     *
     *  COMO SE RESUELVE, y no cuesta un apagon: estas cadenas CAMBIAN cuando
     *  cambia que celda es la extrema. En reposo no se mueven. Dejando correr
     *  el sniffer durante una CARGA, el desbalance se reacomoda y los campos
     *  van a moverse: si el primer par cambia alguna vez, es el modulo; si
     *  solo se mueve el segundo, el modulo es el primero y estamos viendo un
     *  pack donde las dos extremas viven en el mismo modulo.
     * =================================================================== */
    case 0x374: case 0x375: case 0x376: case 0x377:
      Serial.print(F("  | ubicacion de la celda "));
      if      (id == 0x374) Serial.print(F("de MENOR voltaje"));
      else if (id == 0x375) Serial.print(F("de MAYOR voltaje"));
      else if (id == 0x376) Serial.print(F("mas FRIA"));
      else                  Serial.print(F("mas CALIENTE"));
      Serial.print(F(": \""));
      for (uint8_t i = 0; i < dlc; i++)
        if (d[i] >= 32 && d[i] < 127) Serial.print((char)d[i]);
      Serial.print(F("\"   [DEDUCIDO; formato SIN CONFIRMAR]"));
      break;

    default:
      Serial.print(F("  | <<< NO ESTA EN DC-030"));
      break;
  }
}

/* =========================================================================
 *  Tabla de IDs vistos
 * ========================================================================= */

/*  Devuelve true si vale la pena imprimir este renglon: es la PRIMERA vez que
 *  se ve el ID, o su carga util CAMBIO.
 *
 *  La captura anterior fueron 55 922 renglones byte por byte identicos: 1.1 MB
 *  en los que la informacion caba en uno. La repeticion no informa -- lo que
 *  informa es el cambio, y cuantas veces se repitio entre cambios, que eso lo
 *  lleva el resumen.
 */
static bool anota(uint16_t id, const uint8_t *d, uint8_t dlc, uint32_t ahora)
{
  bool vale = false;
  uint8_t i;
  for (i = 0; i < nIds; i++) if (tabla[i].id == id) break;

  if (i == nIds) {
    if (nIds >= MAX_IDS) { tablaLlena = true; return true; }
    nIds++;
    vale = true;                        /* primera vez que se ve este ID   */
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
  /*  ¿Cambio la carga util? Se compara ANTES de guardar la nueva. */
  if (!vale) {
    if (tabla[i].dlc != dlc) {
      vale = true;
    } else {
      for (uint8_t k = 0; k < dlc; k++)
        if (tabla[i].d[k] != d[k]) { vale = true; break; }
    }
  }

  tabla[i].n++;
  tabla[i].dlc = dlc;
  for (uint8_t k = 0; k < 8; k++) tabla[i].d[k] = (k < dlc) ? d[k] : 0;
  return vale;
}

/* =========================================================================
 *  EL LATIDO 0x305 -- ocuparle el lugar al inversor
 *
 *  Ocho bytes en cero, una vez por segundo. DC-030: «es el latido del inversor
 *  hacia la bateria; si se calla, la bateria considera el enlace muerto y
 *  cierra los permisos». Sin el, lo mas que vamos a ver es a la bateria
 *  cerrandose.
 * ========================================================================= */

#if PARTICIPAR
static uint32_t nLatidos = 0;

static void manda_latido(void)
{
  /*  TXB0: identificador estandar 0x305, ocho bytes en cero. */
  mcp_escribe(REG_TXB0SIDH,          (uint8_t)(0x305 >> 3));         /* SIDH */
  mcp_escribe((uint8_t)(REG_TXB0SIDH + 1), (uint8_t)((0x305 & 0x07) << 5));
  mcp_escribe((uint8_t)(REG_TXB0SIDH + 2), 0x00);                    /* EID8 */
  mcp_escribe((uint8_t)(REG_TXB0SIDH + 3), 0x00);                    /* EID0 */
  mcp_escribe((uint8_t)(REG_TXB0SIDH + 4), 0x08);                    /* DLC 8 */
  for (uint8_t i = 0; i < 8; i++)
    mcp_escribe((uint8_t)(REG_TXB0SIDH + 5 + i), 0x00);

  mcp_modifica(REG_TXB0CTRL, 0x08, 0x08);    /* TXREQ */
  nLatidos++;
}
#endif

static const Visto *busca(uint16_t id)
{
  for (uint8_t i = 0; i < nIds; i++) if (tabla[i].id == id) return &tabla[i];
  return (const Visto *)0;
}

static void texto_de(const Visto *v)
{
  if (!v) { Serial.print(F("?")); return; }
  Serial.print('"');
  for (uint8_t i = 0; i < v->dlc; i++)
    if (v->d[i] >= 32 && v->d[i] < 127) Serial.print((char)v->d[i]);
  Serial.print('"');
}

/*  EL VALOR JUNTO CON SU UBICACION, en un solo bloque.
 *
 *  `0x373` trae los valores y `0x374..0x377` las ubicaciones, en cinco
 *  mensajes distintos que llegan en momentos distintos. Cruzarlos a mano en un
 *  log de cientos de renglones es trabajo que la maquina debe hacer.
 *
 *  Un dato sin su ubicacion es media medicion: "hay una celda a 3463 mV" no
 *  sirve para nada si no se sabe cual es.
 */
static void resumen_celdas(void)
{
  const Visto *v = busca(0x373);
  if (!v || v->dlc < 8) return;

  const uint16_t vmin = (uint16_t)(v->d[0] | ((uint16_t)v->d[1] << 8));
  const uint16_t vmax = (uint16_t)(v->d[2] | ((uint16_t)v->d[3] << 8));
  const uint16_t tmin = (uint16_t)(v->d[4] | ((uint16_t)v->d[5] << 8));
  const uint16_t tmax = (uint16_t)(v->d[6] | ((uint16_t)v->d[7] << 8));

  Serial.println(F("\n  --- celdas: el valor Y donde esta ---"));

  Serial.print(F("  mas baja     ")); Serial.print(vmin);
  Serial.print(F(" mV   en ")); texto_de(busca(0x374)); Serial.println();

  Serial.print(F("  mas alta     ")); Serial.print(vmax);
  Serial.print(F(" mV   en ")); texto_de(busca(0x375)); Serial.println();

  Serial.print(F("  DESBALANCE   "));
  Serial.print((int)(vmax - vmin)); Serial.println(F(" mV"));

  Serial.print(F("  mas fria     ")); Serial.print((int)(tmin - 273));
  Serial.print(F(" gC     en ")); texto_de(busca(0x376)); Serial.println();

  Serial.print(F("  mas caliente ")); Serial.print((int)(tmax - 273));
  Serial.print(F(" gC     en ")); texto_de(busca(0x377)); Serial.println();

  /*  La prueba cruzada que valida el decodificador de 0x373: las celdas por
   *  16 tienen que ENCERRAR el voltaje del banco que reporta 0x356. Si algun
   *  dia no lo encierran, el decodificador esta mal o el pack no es 16S.
   */
  const Visto *b = busca(0x356);
  if (b && b->dlc >= 2) {
    const uint16_t banco = (uint16_t)(b->d[0] | ((uint16_t)b->d[1] << 8));
    Serial.print(F("  prueba 16S:  "));
    Serial.print((uint32_t)vmin * 16UL / 1000UL); Serial.print('.');
    Serial.print(((uint32_t)vmin * 16UL / 10UL) % 100UL);
    Serial.print(F(" <= "));
    Serial.print(banco / 100U); Serial.print('.');
    if (banco % 100U < 10) Serial.print('0');
    Serial.print(banco % 100U);
    Serial.print(F(" <= "));
    Serial.print((uint32_t)vmax * 16UL / 1000UL); Serial.print('.');
    Serial.print(((uint32_t)vmax * 16UL / 10UL) % 100UL);
    Serial.println(F(" V"));
  }
}

static void resumen(void)
{
  const uint32_t seg = (millis() - tArranque) / 1000UL;

  Serial.println(F("\n================ RESUMEN ================"));
  Serial.print(F("  ")); Serial.print(seg); Serial.print(F(" s de escucha, "));
  Serial.print(nTramas); Serial.print(F(" tramas, "));
  Serial.print(nIds); Serial.println(F(" identificadores distintos"));

  /*  Un instrumento tiene que decir cuando se queda corto, o su limite se
   *  confunde con una medicion. Esto ya paso: con el tope en 20 el resumen
   *  reportaba 20 y la bateria mandaba 21.
   */
  if (tablaLlena) {
    Serial.print(F("  !! TABLA LLENA en "));
    Serial.print(MAX_IDS);
    Serial.println(F(": hay MAS IDs de los que caben."));
    Serial.println(F("     La cuenta de arriba es el TOPE, no la verdad."));
  }


#if PARTICIPAR
  Serial.print(F("  latidos 0x305 enviados: "));
  Serial.print(nLatidos);
  Serial.print(F("   TEC="));
  Serial.println(mcp_lee(REG_TEC));
  Serial.println(F("  (TEC subiendo = la bateria NO nos esta acusando el"));
  Serial.println(F("   latido; TEC en 0 = el enlace de ida funciona)"));
#endif

  /*  Lo primero que hay que saber de un registro: si esta completo.
   *
   *  ⚠️ `nDesbordes` NO es «cuantas tramas se perdieron»: es cuantas veces el
   *  bit trabado de EFLG estaba puesto al mirarlo. En la captura del 30-nov
   *  salio igual al total de tramas, porque a 339 tramas/s el desbordamiento
   *  era permanente. Sirve para saber si el registro esta entero; no para
   *  contar lo que falta.
   */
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

  resumen_celdas();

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

#if PARTICIPAR
  if (!mcp_modo(MODO_NORMAL)) {
    Serial.println(F("  FALLA: no entro en modo normal."));
    while (1) { delay(1000); }
  }
  Serial.println(F("  MODO NORMAL: acusamos las tramas de la bateria y le"));
  Serial.println(F("  mandamos el latido 0x305 cada segundo, en el lugar del"));
  Serial.println(F("  inversor. Asi la bateria puede completar su ciclo."));
  Serial.println(F("  !! El inversor TIENE que estar desconectado. Cierre J1."));
#else
  if (!mcp_modo(MODO_ESCUCHA)) {
    Serial.println(F("  FALLA: no entro en modo listen-only."));
    while (1) { delay(1000); }
  }
  Serial.println(F("  LISTEN-ONLY: ni transmitimos ni acusamos. Valido SOLO si"));
  Serial.println(F("  el inversor sigue conectado (tap en paralelo). Abra J1."));
#endif

  Serial.println(F("\n  Se imprime la PRIMERA vez que se ve cada ID y luego solo"));
  Serial.println(F("  cuando su carga util CAMBIA. La repeticion no informa, y"));
  Serial.println(F("  la captura anterior salieron 55 922 renglones identicos."));
  Serial.println(F("  Resumen cada 15 s con las veces que se repitio cada uno.\n"));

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

    /*  ⚠️ SOLO el bit del buzon que se acaba de leer.
     *
     *  Antes aqui iba `mcp_escribe(REG_CANINTF, 0x00)`, que borra TODAS las
     *  banderas -- incluida la del OTRO buzon. Si una trama entraba en RXB1
     *  entre el `mcp_estado()` de arriba y este borrado, su bandera quedaba
     *  limpia con el buzon LLENO: el lazo ya nunca lo miraba, y la siguiente
     *  trama se perdia por desbordamiento.
     *
     *  Eso explica los 55 desbordamientos de la captura del 30-nov con solo
     *  747 tramas y EFLG=0x0 en cada resumen: no era saturacion --a 8
     *  tramas/s no hay nada que saturar-- era esta carrera, una o dos veces
     *  por rafaga. El dato se salvo porque todo se repite cada 2 s, pero en
     *  el firmware de verdad perder un `0x35C` es perder un cambio de
     *  permiso.
     *
     *  Lo cazo la propia autoverificacion: el contador decia INCOMPLETO
     *  mientras el registro de errores decia que todo estaba bien. Dos
     *  numeros que no cuadran, otra vez.
     */
    mcp_modifica(REG_CANINTF, (uint8_t)(buzon ? 0x02 : 0x01), 0x00);

    const uint16_t id  = ((uint16_t)cab[0] << 3) | (cab[1] >> 5);
    const uint8_t  dlc = cab[4] & 0x0F;
    const uint32_t ahora = millis();

    nTramas++;
    const bool vale = anota(id, d, dlc, ahora);

    /*  Se lee el desbordamiento SIEMPRE, se imprima el renglon o no: si no,
     *  una perdida que cae entre dos repeticiones iguales no se contaria.
     */
    {
      const uint8_t eflg = mcp_lee(REG_EFLG);
      if (eflg & 0xC0) {
        nDesbordes++;
        mcp_escribe(REG_EFLG, 0x00);
      }
    }

    if (!vale) continue;        /* repeticion exacta: no informa, no se imprime */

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

    Serial.println();
  }

#if PARTICIPAR
  /*  El latido, pase lo que pase. Va aqui y no colgado de haber recibido algo:
   *  si se condicionara a la bateria, una bateria callada nos callaria tambien
   *  y ya no sabriamos quien dejo de hablar primero.
   */
  {
    static uint32_t tLatido = 0;
    if (millis() - tLatido >= LATIDO_MS) {
      tLatido = millis();
      manda_latido();
    }
  }
#endif

  if (millis() - tResumen >= RESUMEN_MS) {
    tResumen = millis();
    resumen();
  }
}
