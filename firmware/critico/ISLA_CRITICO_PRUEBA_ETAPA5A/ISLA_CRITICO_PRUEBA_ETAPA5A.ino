/*
 * =============================================================================
 *  ISLA_CRITICO_PRUEBA_ETAPA4  -  Isla del Sol, micro CRÍTICO (A1)
 *  Protocolo de banco, Parte C — ETAPA 4: la red y el comparador
 * -----------------------------------------------------------------------------
 *  CAMBIA LA PREGUNTA
 *
 *    Las etapas 1 a 3 preguntaban **¿cabe en el tiempo?** y la respuesta fue
 *    sí, con margen: 218 ciclos de costo propio (32.7 %), 51 % de ocupación
 *    peor y cero pasos perdidos hasta 20× el tráfico de I2C.
 *
 *    Esta etapa pregunta otra cosa: **¿lo que medimos es la realidad?**
 *
 *  LO QUE ENTRA, Y NO CUESTA UN COMPONENTE
 *
 *    1) La red de verdad en A6, por el transformador de 12 V (DC-006). El
 *       canal ya venía corriendo desde la etapa 2 —1 488 muestras/s, reparto
 *       2:1:1 exacto— pero sin señal conectada y sin nadie que las use. Aquí
 *       se cierra la cadena.
 *
 *    2) El comparador analógico interno para el cruce por cero (DC-023), con
 *       AIN0 = D6 (el divisor de red) y AIN1 = D7 (NEUTRO-GRID). Las dos
 *       entradas son nodos que ya existen; por eso TN_CMD se mudó a D13.
 *
 *    3) El RMS de medio ciclo de los dos canales, acumulado DENTRO de la ISR
 *       del ADC. Va ahí por la lección de la etapa 3: el lazo se queda ciego
 *       mientras hay tráfico I2C, y un RMS al que le faltan muestras cuando
 *       hay bus no es un RMS. Ver rms_ventana.h.
 *
 *    Con esto corren **las cuatro interrupciones juntas** por primera vez
 *    —Timer1, ADC, TWI y comparador— que es la colisión de cuatro que las
 *    ocho puntas de C3 están puestas para cachar.
 *
 *  EL PRESUPUESTO QUE HAY QUE VIGILAR
 *
 *    La ISR del ADC crece: a los ~7.8 µs de antes se le suma la acumulación
 *    del RMS —dos sumas y una multiplicación de 16×16— en los canales del
 *    inversor y de la red, o sea en 3 de cada 4 muestras.
 *
 *        SPWM            218 c = 13.63 µs   MEDIDO, etapas 2 y 3
 *        ADC + RMS      ~186 c = 11.61 µs   estimado en el binario
 *        comparador     ~180 c = 11.25 µs   estimado en el binario
 *                      ──────────────────
 *                       ~584 c = 36.49 µs   de los 41.625 del periodo = 88 %
 *
 *    ⚠️ **88 % es el caso de que las tres caigan en el mismo periodo**, y el
 *    criterio de C1 avisa arriba del 70 %. No quiere decir que vaya a pasar
 *    —la del comparador corre 120 veces por segundo contra 24 024 del SPWM,
 *    así que la coincidencia es rara— pero sí que esta etapa es la primera
 *    donde el presupuesto puede no alcanzar.
 *
 *    Y los dos números nuevos son ESTIMADOS, no medidos. Salen de contar el
 *    binario sumando todas las ramas y escalar por el factor que el SPWM dio
 *    entre esa cuenta y su medición real (0.588). Es una calibración de un
 *    punto: sirve para saber el orden, no para firmar.
 *
 *    Lo que sí es exacto es el aviso: si no cabe, SOBREPASOS deja de ser +0.
 *    Y las trazas de D4, D5 y D13 dicen quién fue.
 *
 *  LOS CRITERIOS (sección C5.4 del protocolo)
 *
 *    (a) cruces = 120/s exactos (60 Hz × 2)
 *    (b) rechazados = 0
 *    (c) frecuencia dentro de 0.01 Hz del reporte de la Parte A
 *    (d) RMS dentro de ±0.3 V del Fluke — coherencia entre instrumentos, no
 *        exactitud: el Fluke sólo garantiza ±2.30 V a 120 V y no avala el
 *        dígito de las décimas
 *    (e) σ del RMS del orden de los 12.5 mV que dio el comparador en A6
 *
 *  ⚠️ SEGURIDAD — ES LA PRIMERA VEZ QUE LA RED TOCA EL BANCO
 *
 *    El transformador se enchufa a la pared: hay 127 V en el primario. El
 *    transformador ES la barrera de aislamiento, y el Fluke mide el
 *    secundario. Antes de conectar el Nano, el orden de A4 del protocolo:
 *    armar el divisor, medir el pico con el multímetro con el pin del ADC al
 *    aire, y sólo con el pico confirmado abajo de 4.60 V conectar el Nano.
 *
 *    J15 DESCONECTADO y etapa de potencia fuera, igual que siempre. Conmutar
 *    es la etapa 5, no ésta.
 *
 *  EL I2C SIGUE IGUAL QUE EN LA ETAPA 3-B
 *
 *    El CRÍTICO es maestro del bus y el AUX esclavo en 0x21.
 *
 *    ⚠️ Y SÓLO ESO. **El que manda sigue siendo el AUX**: es el panel, pide
 *    los perfiles, trae los permisos del BMS y tiene el AUX_KILL por
 *    hardware. El CRÍTICO lleva el reloj del bus; en cada transferencia
 *    nada más reporta su estado y recoge órdenes. Ver `enlace_maestro.h`
 *    para el por qué completo; en corto son dos cosas:
 *
 *      1) un esclavo no decide cuándo se abre el bus y se queda agarrado
 *         si el otro aborta; un maestro abre, manda, cierra, y tiene el
 *         reloj para destrabar.
 *      2) de maestro **desaparece el ATOMIC_BLOCK de 212 ciclos** que
 *         copiaba la foto con las interrupciones apagadas. Era el bloqueo
 *         más largo de todo el sistema — más que millis() — y es el
 *         principal sospechoso de los pasos perdidos de la etapa 3.
 *
 *  LO QUE VENIMOS A VER
 *
 *    SOBREPASOS=+0 en todos los reportes. Nada más. Si de maestro siguen
 *    apareciendo, el culpable no era mi ATOMIC_BLOCK sino la ISR de TWI
 *    del núcleo, y entonces toca bajar el tráfico o mover la medición del
 *    cuerpo al Timer2.
 *
 *    ⚠️ Ahora SOBREPASOS se reporta como **+N nuevos (total M)**. En la
 *    etapa 3 el contador era acumulado y nunca se reiniciaba, así que un
 *    solo evento dejaba el veredicto en FALLA para siempre y parecía que
 *    «sólo pasan los primeros cuatro». El veredicto ahora juzga los
 *    eventos NUEVOS de cada reporte.
 * -----------------------------------------------------------------------------
 *  LA INCÓGNITA GRANDE
 *
 *    De las tres cosas que comparten el micro, ésta es la que no podemos
 *    medir directo. El SPWM y el ADC son módulos nuestros y les pusimos
 *    enganches. **La ISR de TWI es de la biblioteca Wire de Arduino**, vive
 *    en el núcleo, y no la vamos a tocar.
 *
 *  Y NO HACE FALTA TOCARLA
 *
 *    Para eso sirve el histograma. En la etapa 1 lo armamos para cazar un
 *    bloqueo mío, y de paso quedó calibrado en tres puntos: con bloqueos de
 *    20, 40 y 66 ciclos, el corte del histograma los siguió exactamente.
 *
 *    > Un bloqueo de ancho W reparte las esperas entre 1 y W y no produce
 *    > ninguna mayor que W. El histograma SE CORTA en W.
 *
 *    Así que la ISR de TWI se mide **por su efecto**, que además es lo único
 *    que importa: cuánto le estorba al SPWM.
 *
 *  DÓNDE VA A APARECER
 *
 *    Así quedó el reparto en la etapa 2, y éstos son los cajones "limpios":
 *
 *        0        ~48 %     nadie estorba
 *        1-20     ~50 %     atomicidad de instrucciones, inevitable
 *        21-40     ~0.2 %   la sección crítica del lazo
 *        41-110    ~0.5 %   millis()
 *        111-160   ~0.01 %  casi vacío
 *        161-220    0       VACÍO en los 24 reportes
 *
 *    La ISR de TWI del núcleo de Arduino anda por los 150 ciclos. **Si eso
 *    es cierto, va a llenar el cajón de 111-160**, que hoy tiene dos cuentas.
 *    Lo que aparezca ahí es de TWI y de nadie más.
 *
 *  LA CALIBRACIÓN, IGUAL QUE EN LA ETAPA 1
 *
 *    El AUX manda con periodo ajustable. Al subir el tráfico el cajón debe
 *    crecer EN PROPORCIÓN. Si crece proporcional, está medido; si no, hay
 *    algo más y hay que buscarlo.
 *
 *        AUX cada 100 ms  →   10 sondeos/s   referencia
 *        AUX cada  20 ms  →   50 sondeos/s
 *        AUX cada   5 ms  →  200 sondeos/s   el caso duro
 *
 *    Cada sondeo son 4 bytes de ida y 16 de vuelta, y la ISR de TWI corre
 *    una vez por byte más las de dirección y paro: unas 22 por sondeo.
 *
 *  EL PRESUPUESTO QUE VENIMOS A GASTAR
 *
 *        SPWM   13.63 µs   medido en la etapa 2
 *        ADC     7.81 µs   contado en el binario
 *                ───────
 *                21.44 µs  de los 41.625 disponibles
 *                20.18 µs  es lo que queda para TWI
 *
 *  ESTO MIDE EL MÓDULO REAL
 *
 *    `enlace_maestro.cpp` tal como va a ir en producción, con el protocolo
 *    de `enlace_protocolo.h`: foto de estado de 16 bytes con CRC-8 de ida y
 *    comando de 4 bytes con CRC-8 de vuelta, cada 100 ms. No es tráfico
 *    inventado para la prueba.
 *
 *  PINES  (⚠️ J15 DESCONECTADO y etapa de potencia fuera)
 *       D4  = traza de la ISR del SPWM    D5  = traza de la ISR del ADC
 *       D12 = traza de la sección crítica
 *       A4 = SDA   A5 = SCL   ← al AUX
 *
 *  CONEXIÓN ENTRE LOS DOS NANO
 *       A4 <-> A4     A5 <-> A5     GND <-> GND
 *       ⚠️ NO unir los 5 V: cada Nano por su propio USB.
 *       Pull-up EXTERNAS de 8.2 kΩ de A4 y A5 a 5 V, una por línea.
 *       Con las internas (~40 kΩ) el flanco de subida tarda ~4 µs contra el
 *       límite de 1000 ns del modo estándar: cuatro veces fuera de norma.
 *       Con 8.2 kΩ en paralelo quedan 6.8 kΩ, τ = 340 ns y subida ~410 ns.
 *
 *  Licencia: MIT (ver LICENSE.md del repositorio).
 * =============================================================================
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>

// ======================= INTERRUPTORES DE LA PRUEBA ==========================

/*  SIN_MILLIS — apaga la interrupción del Timer0, o sea millis() y delay().
 *  Este sketch no los usa: su base de tiempo son los desbordes del propio
 *  SPWM, que son exactos por construcción. Ponerlo en 1 para la corrida 2.
 */
#define SIN_MILLIS              0

/*  Cada cuánto imprime. Subirlo a 10 calla el UART casi todo el tiempo y
 *  deja ver si era él quien robaba los ciclos (corrida 3).
 */
#define SEGUNDOS_POR_REPORTE    1

/*  Arriba de este valor, una entrada se cuenta como "tarde". El piso medido
 *  es 43 ciclos; 60 deja margen para variaciones de compilador.
 */
#define UMBRAL_TARDE            60

/*  PISO_CICLOS — la entrada cuando nadie estorba: vector + prólogo + traza.
 *  Medido 43 en banco, en dos tarjetas y en todos los reportes. De aquí sale
 *  la ESPERA de cada ISR: espera = entrada - PISO_CICLOS.
 *  El sketch verifica el piso contra el mínimo observado y avisa si difieren.
 */
#define PISO_CICLOS             43

/*  CUERPO_PISO — el cuerpo más corto que la ISR del SPWM puede tener.
 *  Medido: 49 sin ADC, 57 con ADC. Se usa 40 para dejar margen.
 *
 *  Sirve para DESDOBLAR la lectura del cronómetro. En modo 8 el contador
 *  SUBE hasta TOP (333) y luego BAJA, así que una lectura r puede venir de
 *  dos tiempos distintos:
 *
 *      tau = r            si la ISR todavía no pasa el TOP
 *      tau = 666 - r      si ya lo pasó y el contador va de regreso
 *
 *  Como el cuerpo nunca baja de CUERPO_PISO, cualquier lectura menor que
 *  t0 + CUERPO_PISO sólo puede venir del regreso.
 *
 *  ⚠️ Esto apareció en la etapa 3: con entradas de 272 ciclos y cuerpo de
 *  140 el total pasa de 333, y el reporte mostraba cuerpos de 0, 2, 6, 15...
 *  cuando el real es 57.
 */
#define CUERPO_PISO             40

/*  Traza de la sección crítica del lazo en D12 (PB4 = EN_HW).
 *  Sube al entrar al ATOMIC_BLOCK y baja al salir, para poder ver en
 *  PulseView si las entradas tardías caen justo encima.
 *  ⚠️ Requiere la etapa de potencia DESCONECTADA, igual que el resto.
 */
#define TRAZA_SECCION_CRITICA   1

/*  Ciclos que mi propia sección crítica tiene las interrupciones apagadas,
 *  para que el sketch calcule cuánto robo se debe a sí mismo. Se cuentan en
 *  el binario:  avr-objdump -d firmware.elf  y buscar el cli ... out 0x3f.
 *  Con la sección mínima de la v5 son 10, y cada relleno agrega 14.
 *  Los dos números están contados en el binario, no estimados.
 */
#define CLI_PROPIO_CICLOS       (10 + 14 * CLI_RELLENO)

/*  CLI_RELLENO — lecturas de relleno DENTRO de la sección crítica, para
 *  alargarla a propósito.
 *
 *  Para qué: el histograma se corta en el ancho del bloqueo. Si corremos con
 *  0, 4 y 8 de relleno y el corte se mueve proporcionalmente, queda probado
 *  que el bloqueo es la sección crítica y, de paso, sale medido LO QUE
 *  CUESTA CADA BYTE LEÍDO BAJO cli() — que es el número que el firmware de
 *  producción necesita para presupuestar sus propias secciones críticas.
 *
 *  Anchos contados en el binario, exactamente lineales:
 *
 *      relleno 0 ->  10 ciclos        relleno 4 ->  66 ciclos
 *      relleno 2 ->  38 ciclos        relleno 8 -> 122 ciclos
 *
 *  El corte del histograma debe caer en esos valores. Si los sigue, el
 *  mecanismo queda probado y de paso sale la pendiente en ciclos por byte.
 */
#define CLI_RELLENO             0

/*  Cada cuántas muestras recogidas se leen los contadores de 32 bits.
 *  Leerlos en cada vuelta era lo que inflaba la sección crítica: ahora se
 *  consultan 46 veces por segundo en vez de 55 000.
 */
#define VERIFICA_CADA           512

/*  EPILOGO_CICLOS — lo que el compilador gasta DESPUÉS de la última lectura
 *  de TCNT1 y que por lo tanto no se puede medir desde adentro.
 *
 *      15 pop (2 c/u)               = 30
 *      out 0x3f, r0 (restaura SREG) =  1
 *      reti                         =  4   ← se cuenta: el AVR no atiende
 *                                             otra interrupción hasta acabarlo
 *      ---------------------------------
 *                                     35
 *  Medido sobre la ISR compilada con avr-gcc 7.3 a -Os. SI CAMBIA LA ISR,
 *  REHACER LA CUENTA, porque cambia el número de registros que salva:
 *      avr-objdump -d firmware.elf | awk '/<__vector_13>:/,/reti/'
 *  y contar los pop del bloque que termina en reti.
 */
#define EPILOGO_CICLOS          35

#define RELOJ_MHZ               16UL

/*  CALIBRACIÓN DE LOS CANALES AC — milivolts de línea por cuenta RMS, ×100.
 *
 *  Depende de dónde quedó el trimmer, así que no se puede saber de antemano:
 *  **la primera corrida calibra y la segunda valida.**
 *
 *  Con 0 el sketch imprime sólo cuentas. Para calibrar: correr así, anotar el
 *  RMS en cuentas y lo que marque el Fluke, y poner
 *
 *      MV_POR_CUENTA_X100 = redondear(mV_del_Fluke × 100 / cuentas_RMS)
 *
 *  Ejemplo: 127.0 V con 352 cuentas → 127000 × 100 / 352 = 36079.
 *  Es una calibración de un punto: vale para la zona donde se tomó.
 */
/*  ⚠️ CONSTANTE DE BANCO, NO DE PRODUCCIÓN — calibrada el 24-nov-2026 con:
 *
 *      primario    120.1 V        (Hantek 2C42)
 *      secundario   14.23 V       razón 8.443, contra 8.3986 medida en A6
 *      RMS medido  226.8 cuentas  con el RC de 1 kΩ + 100 nF en D6 puesto
 *      AVCC          4.76 V       medido en el protoboard
 *
 *      120100 × 100 / 226.8 = 52954
 *
 *  ⚠️⚠️ ESTA CONSTANTE SE LLEVA AVCC ADENTRO. El ADC mide la razón entre la
 *  entrada y su referencia, y la referencia es AVCC. Cuando la tarjeta de
 *  control entregue 5.00 V del regulador en vez de los 4.76 del USB:
 *
 *      las cuentas escalan como 1/AVCC   → 226.8 × 4.76/5.00 = 215.9
 *      y esto reportaría                 → 114.3 V en vez de 120.1
 *      error                             → −5.8 V = −4.8 %, 19× el criterio
 *
 *  Se recalibra con la tarjeta en físico. Y la solución de fondo —medir el
 *  bandgap de 1.1 V con AVCC como referencia para que el firmware sepa cuánto
 *  vale AVCC— va como revisión de DC-006 y DC-025, con su propia corrida.
 */
/* ===========================================================================
 *  CONDICIONES DE PRUEBA DE TODAS LAS CALIBRACIONES DE ESTE SKETCH
 *
 *  ⚠️⚠️ TODO LO QUE SE MIDIO AQUI SE MIDIO CON LOS DOS NANO ALIMENTADOS POR
 *  EL BUS USB. CON EL REGULADOR LINEAL DE 5 V EL RESULTADO SERA OTRO.
 *
 *  El ADC no mide volts: mide la RAZON entre la entrada y su referencia, y la
 *  referencia es AVCC. En banco AVCC son ~4.705 V (los 5 V del USB menos la
 *  caida del Schottky de VBUS del Nano). Con el 7805 seran 5.00 V, y todas
 *  las cuentas escalan como 1/AVCC: **un 6 % en bloque**.
 *
 *      canal      constante                     estado
 *      ---------  ----------------------------  ---------------------------
 *      RED  A6    MV_POR_CUENTA_X100_RED 53100  ajustada vs Handtek, USB
 *      BAT  A3    BAT_DV_TOPE 687               ajustada vs fuente, USB
 *      PINZA A2   de hoja de datos + AVCC 5000  SIN ajustar: por eso lee +6 %
 *      INV  A0    MV_POR_CUENTA_X100_INV 0      sin calibrar, imprime cuentas
 *
 *  Las dos ajustadas ya se tragaron el error de AVCC y hoy leen bien; la
 *  pinza no, y por eso es la unica que lo muestra en crudo. Las tres se
 *  recalibran juntas el dia del 7805, o se resuelven de raiz midiendo el
 *  bandgap de 1.1 V contra AVCC (revision de DC-006 y DC-025).
 *
 *  ⚠️ CORRECCION DEL 1-dic-2026: AQUI DECIA QUE EL CANAL DE CA ES
 *  RAZONOMETRICO Y QUE NO DEBERIA MOVERSE. ES FALSO, y lo contradecia el
 *  bloque de veinte lineas mas arriba en este mismo archivo.
 *
 *    · La amplitud de CA en el nodo la fijan el transformador de 12 VAC y
 *      unas resistencias. NO depende de AVCC. Las cuentas son V/(AVCC/1023),
 *      o sea proporcionales a 1/AVCC, igual que las de la bateria.
 *    · Lo que SI es razonometrico es el BIAS: vale AVCC/2 y cae siempre en
 *      511 cuentas pase lo que pase (por eso SCT_CD_ESPERADO = 511 es
 *      confiable hoy). Pero el RMS le resta la media, asi que el bias no
 *      entra en la amplitud. Se confundio una cosa con la otra.
 *    · Y el "0.3 % contra 5.9 %" que se citaba como evidencia no lo era:
 *      las DOS calibraciones de red (52954 y 53100) se hicieron con el mismo
 *      riel de USB, asi que ese canal nunca vio otro AVCC. Los 730 de la
 *      bateria eran TEORICOS, no medidos -- por eso ahi si aparecio el 5.9 %.
 *
 *  EVIDENCIA INDEPENDIENTE, medida el 1-dic: la pinza es otro camino de CA
 *  hacia el mismo ADC, y su constante salio de la hoja de datos sin ajustar
 *  nunca. Contra un Fluke 324 Plus leyo **+5.4 %**, que es justo la razon
 *  5000/4705. Un camino de CA NO es razonometrico. Punto.
 *
 *  PREDICCION FALSABLE PARA EL DIA DEL 7805, para que se pueda revisar:
 *      MV_POR_CUENTA_X100_RED  53100 -> ~56400   (+6 %)   <- SI se mueve
 *      BAT_DV_TOPE               687 -> ~730     (+6 %)
 *      SCT_AVCC_MV              4705 -> 5000     (si se pone 4705 hoy)
 * =========================================================================== */

/*  Recalibrado en banco el 30-nov-2026 (era 52954), contra un Handtek: los
 *  dos leen 120.0 V, o sea que no hay error sistematico EN ESTAS CONDICIONES.
 *  ⚠️ DE PROTOTIPADO -- ver el bloque de arriba.
 */
#define MV_POR_CUENTA_X100_RED  53100

/*  Lo último que se midió de CA, para la foto del I2C (v3). Viven aquí y no
 *  dentro del lazo porque la foto se arma antes de recogerlos.
 */
/*  LA BATERIA EN ESTE SKETCH SE LEE POR LA ROTACION, NO CON analogRead().
 *
 *  `bateria.cpp` usa `analogRead(A3)`, y aqui eso seria un error grave: el
 *  ADC lo maneja la ISR de la portadora con su rotacion de canales, y
 *  `analogRead` le cambiaria el ADMUX a media vuelta. La muestra siguiente
 *  del SPWM llegaria del canal equivocado -- una "anomalia" que nos habriamos
 *  pasado horas buscando en el analizador.
 *
 *  (En produccion si funciona con `analogRead`, y no es contradiccion: ese
 *  sketch NO incluye `adc_portadora`. Son dos formas distintas de manejar el
 *  ADC y no se pueden mezclar.)
 *
 *  Aqui se lee la ranura que la rotacion ya llena, y la conversion se hace
 *  con la misma constante de `bateria.h` para que no haya dos verdades:
 *      1023 cuentas = 73.0 V
 */
static uint16_t redDvFoto      = 0;   // red, decivolts (canal calibrado)
static uint16_t invCuentasFoto = 0;   // inversor, CUENTAS (canal sin calibrar)

/*  El inversor no se puede calibrar todavía: sin etapa de potencia, A0 está
 *  al aire. Y ojo con lo que lee mientras tanto — ver la nota de la etapa 4
 *  sobre el canal que lee a su vecino.
 */
#define MV_POR_CUENTA_X100_INV  0

/*  Frecuencia de línea esperada, en milihertz, para el aviso de desvío.
 *  60.000 Hz nominales de la red; el inversor corre a 60.060 por diseño.
 */
#define RED_NOMINAL_MHZ         60000UL

// ========================= EL MÓDULO REAL, CON ENGANCHES =====================
//
// spwm_328p.cpp y sus cabeceras viven en ESTA MISMA CARPETA y el IDE los
// compila como cualquier otro archivo del sketch. El módulo encuentra el
// traza_isr.h de al lado con __has_include y de ahí toma las macros.
//
// No se incluye el .cpp desde el .ino: el IDE compila por su cuenta todo .cpp
// de la carpeta, así que el módulo quedaría compilado dos veces y el
// enlazador se cae con "multiple definition of __vector_13".

#include "spwm.h"
#include "config_spwm.h"
#include "traza_isr.h"
#include "adc_portadora.h"
#include "traza_adc.h"   // sólo por TRZ_ADC_BIT; las macros las usa el módulo
#include "enlace_maestro.h"
#include "comparador_red.h"
#include "rms_ventana.h"
#include "traza_cmp.h"   // sólo por TRZ_CMP_BIT; las macros las usa el módulo
#include "sensor_corriente.h"
#include "pll_red.h"
#include "fase_producto.h"
#include "reloj_4us.h"
#include "est_rms.h"    // ⚠️ aparte a propósito: ver el aviso adentro
#include "bateria.h"   // sólo por BAT_DV_TOPE: la escala del divisor de A3

/*  Base de tiempo de la prueba: los desbordes del propio SPWM.
 *  F_CPU / (2 × TOP) = 16 000 000 / 666 = 24 024 por segundo.
 *  Se usa en vez de millis() para que el reporte siga cayendo cada segundo
 *  aunque SIN_MILLIS esté en 1 — y porque es exacta por construcción.
 */
#define ISR_POR_SEGUNDO   (F_CPU / (2UL * TOP_CUENTAS))

// Las variables que el enganche escribe. Las declara traza_isr.h y las
// define aquí, una sola vez.
volatile uint16_t isr_t0;
volatile uint16_t isr_t1;
volatile uint8_t  isr_lista;
volatile uint32_t isr_n;
volatile uint16_t isr_sobrepasos;
volatile uint16_t isr_t0_max;   // el peor caso de entrada, sin ventana ciega

// ============================== ESTADÍSTICAS =================================

struct Serie {
  uint32_t n;
  uint32_t suma;
  uint16_t minimo;
  uint16_t maximo;
};

/*  HISTOGRAMA DE LA ESPERA (entrada - PISO_CICLOS).
 *
 *  Por qué sirve: un bloqueo de ancho W, si cae en cualquier momento, reparte
 *  las esperas UNIFORMEMENTE entre 1 y W y no produce ninguna mayor que W.
 *  O sea que el histograma se CORTA en W. Leer dónde se corta es medir el
 *  ancho del que bloquea, y el ancho lo identifica:
 *
 *      ~18 c   la sección crítica de este mismo lazo
 *      ~40-90  el desconocido que andamos buscando
 *      ~128    la ISR del Timer0 (millis)
 */
#define CAJONES  9
static const uint8_t TOPE[CAJONES] = { 0, 10, 20, 40, 70, 110, 160, 220, 255 };
static uint16_t histo[CAJONES];

static void histoMete(uint16_t espera)
{
  for (uint8_t i = 0; i < CAJONES; i++) {
    if (espera <= TOPE[i]) { histo[i]++; return; }
  }
  histo[CAJONES - 1]++;
}

static Serie entrada;     // isr_t0            : piso fijo + espera ajena
static Serie cuerpo;      // isr_t1 - isr_t0   : costo propio del SPWM
static Serie ocupa;       // isr_t1 + epílogo  : lo que hay que caber
static uint32_t tarde;    // entradas por encima de UMBRAL_TARDE
static uint32_t dobladas; // lecturas que pasaron el TOP y hubo que desdoblar
static uint16_t sobPrev;  // sobrepasos ya reportados, para contar los nuevos

static uint32_t vueltas;  // vueltas del lazo, para calcular el robo propio
static uint16_t desdeCheck;        // muestras desde la última lectura de isr_n
volatile uint16_t relleno;         // destino de las lecturas de relleno
static uint32_t isrPrev;  // isr_n del reporte anterior
static uint32_t isrCorte; // cuándo toca el siguiente reporte

static void cero(Serie &s)
{
  s.n = 0;
  s.suma = 0;
  s.minimo = 0xFFFF;
  s.maximo = 0;
}

static void mete(Serie &s, uint16_t v)
{
  s.n++;
  s.suma += v;
  if (v < s.minimo) s.minimo = v;
  if (v > s.maximo) s.maximo = v;
}

static uint16_t medio(const Serie &s)
{
  return s.n ? (uint16_t)((s.suma + s.n / 2) / s.n) : 0;
}

// Imprime ciclos como microsegundos con dos decimales, sin punto flotante.
static void us(uint32_t ciclos)
{
  const uint32_t x100 = (ciclos * 100UL + RELOJ_MHZ / 2) / RELOJ_MHZ;
  Serial.print(x100 / 100);
  Serial.print('.');
  const uint8_t d = x100 % 100;
  if (d < 10) Serial.print('0');
  Serial.print(d);
}

// Porcentaje del periodo de portadora, con un decimal.
static void pct(uint32_t ciclos)
{
  const uint32_t periodo = 2UL * TOP_CUENTAS;
  const uint32_t x10 = (ciclos * 1000UL + periodo / 2) / periodo;
  Serial.print(x10 / 10);
  Serial.print('.');
  Serial.print(x10 % 10);
}

static void trio(const Serie &s)
{
  Serial.print(s.minimo);
  Serial.print('/');
  Serial.print(medio(s));
  Serial.print('/');
  Serial.print(s.maximo);
}

// ================================= SETUP =====================================

void setup()
{
  Serial.begin(115200);
  while (!Serial) { }

  DDRD  |= _BV(TRZ_BIT);
  PORTD &= ~_BV(TRZ_BIT);
#if TRAZA_SECCION_CRITICA
  DDRB  |= _BV(PB4);          // D12 = EN_HW, traza de la seccion critica
  PORTB &= ~_BV(PB4);
#endif
  DDRD  |= _BV(TRZ_ADC_BIT);  // D5 = CARG_CMD, traza de la ISR del ADC
  PORTD &= ~_BV(TRZ_ADC_BIT);
  DDRB  |= _BV(TRZ_CMP_BIT);  // D13 = TN_CMD, traza de la ISR del comparador
  PORTB &= ~_BV(TRZ_CMP_BIT);

  Serial.println();
  Serial.println(F("================================================================"));
  Serial.println(F("  ISLA DEL SOL - Parte C, ETAPA 4: + la red y el comparador"));
  Serial.println(F("  Las cuatro ISR juntas: SPWM + ADC/RMS + TWI + comparador"));
  Serial.println(F("================================================================"));
  Serial.println(F("  !! J15 DESCONECTADO y etapa de potencia fuera. Verificar."));
  Serial.println(F("  !! D13 es TN_CMD: con J15 puesto, esta traza castanetea K5."));
  Serial.println(F("  !! 127 V en el primario del transformador. Es la barrera."));
#if (MV_POR_CUENTA_X100_RED == 0) || (MV_POR_CUENTA_X100_INV == 0)
  Serial.println(F("  -> SIN CALIBRAR: se imprimen cuentas. Ver MV_POR_CUENTA_X100."));
#endif
  Serial.println();

  if (!spwm_preparar(DT_LEGACY_CUENTAS, LINEA_60_HZ)) {
    Serial.println(F("  ERROR: spwm_preparar fallo. Detenido."));
    for (;;) { }
  }

  Serial.print(F("  portadora : TOP = "));
  Serial.print(TOP_CUENTAS);
  Serial.print(F(" cuentas, periodo = "));
  us(2UL * TOP_CUENTAS);
  Serial.print(F(" us = "));
  Serial.print(2UL * TOP_CUENTAS);
  Serial.println(F(" ciclos"));

  Serial.print(F("  linea     : "));
  Serial.print(spwm_frecuencia_hz());
  Serial.print(F(" Hz, "));
  Serial.print(spwm_muestras_ciclo());
  Serial.print(F(" muestras/ciclo, "));
  Serial.print(ISR_POR_SEGUNDO);
  Serial.println(F(" ISR/s esperadas"));

  Serial.print(F("  epilogo   : "));
  Serial.print(EPILOGO_CICLOS);
  Serial.println(F(" ciclos sumados (no medibles desde adentro)"));

  Serial.print(F("  millis()  : "));
#if SIN_MILLIS
  TIMSK0 = 0;                      // fuera la ISR del Timer0
  Serial.println(F("APAGADO (SIN_MILLIS = 1)"));
#else
  Serial.println(F("encendido"));
#endif

  Serial.print(F("  cli propio: "));
  Serial.print(CLI_PROPIO_CICLOS);
  Serial.print(F(" ciclos nominales, relleno = "));
  Serial.println(CLI_RELLENO);

  Serial.print(F("  reporte   : cada "));
  Serial.print(SEGUNDOS_POR_REPORTE);
  Serial.println(F(" s (base de tiempo: desbordes del SPWM, no millis)"));

  Serial.println();
  Serial.println(F("  Referencia v2 en banco: cuerpo determinista, entrada 43-176 c"));
  Serial.println(F("  Costo propio esperado : ~197 ciclos = 12.35 us = 29.7 %"));
  Serial.println(F("----------------------------------------------------------------"));

  cero(entrada);
  cero(cuerpo);
  cero(ocupa);
  tarde = 0;
  dobladas = 0;
  sobPrev  = 0;
  vueltas = 0;
  for (uint8_t i = 0; i < CAJONES; i++) histo[i] = 0;

  /*  El ADC se prepara ANTES de arrancar el SPWM: su primera conversión
   *  tarda 25 ciclos en vez de 13 porque despierta la lógica analógica, y
   *  esa la hacemos aquí a mano para que no le cueste al lazo ya corriendo.
   */
  adc_preparar();
  adc_reiniciar_contadores();

  /*  El maestro I2C. De aquí en adelante es el CRÍTICO quien abre el bus,
   *  cuando él quiere. Cada byte sigue disparando una ISR de TWI que compite
   *  con el SPWM — eso no cambia; lo que cambia es que ya no hay nadie
   *  preguntando a destiempo, y que la foto se arma sin apagar nada.
   */
  enlace_iniciar();

  /*  El comparador y el RMS. El comparador se prepara antes de arrancar el
   *  SPWM para que los pines queden como entradas sin pull-up desde el
   *  principio: un pull-up sobre el divisor movería el bias, y con él el
   *  cruce que venimos a medir.
   */
  cmp_preparar();
  rms_preparar();
  est_cero(est[RMS_INV]);
  est_cero(est[RMS_RED]);

  pll_preparar();
  spwm_arrancar();
  spwm_fijar_amplitud(spwm_amplitud_max());   // caso peor: la tabla trabaja

  cmp_arrancar();                             // de aquí en adelante, 120 ISR/s
  cmp_reiniciar();

  isrPrev  = 0;
  isrCorte = (uint32_t)ISR_POR_SEGUNDO * SEGUNDOS_POR_REPORTE;
}

// ================================== LAZO =====================================

/*  Entero escalado a texto: (1234, 100) -> "12.34". Sin printf, que en el AVR
 *  se lleva 1.5 kB de flash para esto.
 *
 *  ⚠️ VA AQUI ABAJO Y NO ARRIBA, Y NO ES CAPRICHO. El IDE de Arduino genera
 *  los prototipos de todas las funciones del .ino y los inserta justo antes
 *  de la PRIMERA definicion de funcion del archivo. Si esta funcion se define
 *  antes de `struct Serie`, el prototipo de `cero(Serie&)` se genera donde
 *  `Serie` todavia no existe y el IDE falla con
 *      "variable or field 'cero' declared void"
 *  -- un error que apunta a `cero()`, que no tiene nada que ver.
 *
 *  Regla para este archivo: ninguna funcion nueva antes de las definiciones
 *  de tipos.
 */
static void bat_fijo(uint32_t v, uint16_t div)
{
  Serial.print(v / div);
  Serial.print('.');
  uint32_t r = v % div;
  for (uint16_t d = div / 10; d > 0; d /= 10) { Serial.print((uint8_t)(r / d)); r %= d; }
}

void loop()
{
  /*  Tecla  p  : pide o suelta el enganche de fase.
   *  El inversor corre SUELTO por omision: el enganche se pide cuando una
   *  transferencia es inminente, no todo el tiempo (ver pll_red.h).
   */
  if (Serial.available()) {
    const int c = Serial.read();
    if (c == 'p' || c == 'P') {
      /*  Ahora SUELTA, no pide: el enganche es el estado normal mientras haya
       *  red. Cuando la red se muere ya no hay a que engancharse, asi que hay
       *  que llegar en fase, no empezar a buscarla.
       */
      const bool nuevo = (pll_estado() == PLL_LIBRE);
      pll_pedir_enganche(nuevo);
      Serial.println(nuevo ? F(">>> PLL: enganche automatico")
                           : F(">>> PLL: SOLTADO a mano, corre del cristal"));
    }
    else if (c == 'f' || c == 'F') {
      /*  El detector por producto. Se prende y se apaga sin reflashear porque
       *  cuesta ~90 ciclos en la ranura de la red y el presupuesto va en 507
       *  de 666. Si SOBREPASOS se mueve, se apaga.
       */
      fase_habilitar(!fase_activa);
      Serial.println(fase_activa ? F(">>> PRODUCTO: midiendo")
                                 : F(">>> PRODUCTO: apagado"));
    }
  }

  uint16_t t0, t1;
  uint8_t  hay;

  vueltas++;

  /*  El enlace se atiende en cada vuelta, como en producción. Cuando toca
   *  (cada 100 ms) abre la transferencia completa y cierra; el resto de las
   *  vueltas regresa en seguida. Los valores van fijos: esta etapa mide el
   *  COSTO del tráfico, no el contenido.
   */
  /*  v3: ahora la foto lleva CONTENIDO, no sólo relleno. La red va en
   *  decivolts porque su canal está calibrado; el inversor va en CUENTAS
   *  CRUDAS porque el suyo no lo está (`MV_POR_CUENTA_X100_INV = 0`), y
   *  mandar volts inventados sería peor que mandar la cuenta honesta.
   *
   *  Los valores son los de la vuelta anterior: el lazo gira >10 000 veces
   *  por segundo y las ventanas cierran 120, así que el desfase es ruido.
   */
  /*  La bateria, de la ranura que llena la rotacion. */
  const uint16_t batCuentas = adc_cuentas(ADC_RANURA_BAT);
  const uint16_t batDv = (uint16_t)(((uint32_t)batCuentas * BAT_DV_TOPE + 511) / 1023);

  /*  v4: LOS CONTADORES DE LA CACERÍA, LEÍDOS CON LAS INTERRUPCIONES APAGADAS
   *
   *  Son `volatile uint16_t` y el AVR los lee en DOS instrucciones. Si la ISR
   *  entra entre las dos y hace carry, el lazo se lleva el byte bajo nuevo con
   *  el alto viejo: un valor que no existió nunca. En un contador que sólo
   *  sube, el error es de 256 justos -- o sea un número redondo y creíble, que
   *  es la peor clase de número falso. Tres lecturas no cuestan nada aquí; el
   *  lazo gira >10 000 veces por segundo y esto corre una vez cada 100 ms.
   */
  /*  ⚠️ `isr_t0_max` NO ES UN MAXIMO DE POR VIDA: EL REPORTE SERIAL LO BORRA.
   *
   *  Abajo, en el reporte de cada segundo, va un
   *      ATOMIC_BLOCK { t0max = isr_t0_max; isr_t0_max = 0; }
   *  o sea que ese contador es el peor caso DEL SEGUNDO, y el reporte se lo
   *  lleva. Si la foto lo mandara crudo, el LCD mostraria un diente de sierra
   *  --de 0 al pico y de regreso-- y, peor, **el numero del LCD dependeria de
   *  si el monitor serial esta abierto o no**, porque si nadie reportea nadie
   *  borra. Un instrumento cuyo significado cambia segun quien lo este
   *  mirando no sirve para dejarlo corriendo solo.
   *
   *  Asi que la foto se queda con su PROPIO maximo, acumulado aqui en el lazo
   *  y que nadie borra. Cuesta cero ciclos de ISR, que es lo que importa
   *  cuando el margen del periodo son 8 ciclos.
   *
   *  Su unico punto ciego, dicho para que nadie lo descubra a la mala: un
   *  pico que ocurra y sea borrado por el reporte ANTES de que la foto
   *  alcance a verlo. La foto sale cada 100 ms y el reporte cada 1000, asi
   *  que la foto muestrea diez veces por ventana de borrado; solo se pierde
   *  un pico en los ultimos <100 ms antes de un reporte.
   */
  static uint16_t latMaxFoto = 0;

  EnlaceAnomalias anom;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    anom.isrSobrepasos = isr_sobrepasos;
    const uint16_t lat = isr_t0_max;      // se LEE, no se borra: es del reporte
    if (lat > latMaxFoto) latMaxFoto = lat;
  }
  anom.isrLatMax   = latMaxFoto;
  anom.adcPerdidas = adc_perdidas();   // el accesor ya lo lee protegido

  enlace_atender(0, 0, false, batDv, 0, 0, false,
                 redDvFoto, invCuentasFoto,
                 sct_corriente_ma(), sct_pinza_presente(),
                 anom);

  /* ---- CALIBRACION DEL CANAL DE BATERIA, un renglon por segundo ----------
   *
   *  Lo que hace falta para levantar la recta con una fuente variable: la
   *  CUENTA cruda, los volts en el pin y los volts de bateria. Se compara la
   *  tercera columna contra el multimetro.
   *
   *  ⚠️ El instrumento limitante es el multimetro, no el ADC: una cuenta son
   *  71 mV referidos a la bateria, y un multimetro economico anda en +-250 mV
   *  a 48 V. Por eso se levantan seis u ocho puntos y se ajusta una recta, en
   *  vez de confiar en uno solo.
   *
   *  ⚠️ Y hay que esperar entre puntos: con R3 de 47 k y C1 de 1 uF la
   *  constante son ~56 ms, o sea ~250 ms para asentar. Leer enseguida de
   *  mover la perilla se ve igual que un error de ganancia.
   */
  {
    static uint32_t tBat = 0;
    if (millis() - tBat >= 1000) {
      tBat = millis();
      Serial.print(F("BAT  "));
      Serial.print(batCuentas);
      Serial.print(F(" cuentas   pin "));
      bat_fijo((uint32_t)batCuentas * 5000UL / 1023UL, 1000);
      Serial.print(F(" V   bateria "));
      bat_fijo(batDv, 10);
      Serial.println(F(" V"));
    }
  }

  /*  Las ventanas de RMS ya cerradas. Se recogen en cada vuelta: cierran 120
   *  veces por segundo y el lazo gira más de 10 000, así que sobra margen
   *  incluso con el lazo bloqueado por el I2C la mitad del tiempo.
   */
  {
    uint16_t r, cd;
    uint8_t  n;
    /*  La bandera se lee en línea; `rms_recoger` cuesta ~368 ciclos y en la
     *  etapa 4 lo llamaba dos veces por vuelta sin preguntar. Eso bajó el lazo
     *  de 22 016 a 10 240 vueltas/s.
     */
    /*  Los dos anillos se drenan aquí, en el lazo, que es lo que permitió
     *  sacar 190 ciclos de las interrupciones. Si no hay nada encolado, las
     *  dos funciones regresan en seguida.
     */
    rms_atender();
    cmp_atender();
    pll_atender();
  fase_atender();   // detector por producto: drena el anillo y multiplica   // el PLL vive en el lazo, ni una linea en una ISR

    if (rms_recoger(RMS_INV, &r, &cd, &n)) {
      est_mete(est[RMS_INV], r, cd, n);
      invCuentasFoto = r;                    // v3: sin calibrar, van cuentas
    }
    if (rms_recoger(RMS_RED, &r, &cd, &n)) {
      est_mete(est[RMS_RED], r, cd, n);
      /*  cuentas -> decivolts. 1023 x 52954 = 54.2 M: cabe en uint32. */
      redDvFoto = (uint16_t)(((uint32_t)r * MV_POR_CUENTA_X100_RED) / 10000UL);
    }
  }

  /*  SECCIÓN CRÍTICA MÍNIMA — ésta es la diferencia de la v5.
   *
   *  La v4 leía aquí también los dos contadores (isr_n de 32 bits y
   *  isr_sobrepasos), once bytes en total, y lo hacía 55 000 veces por
   *  segundo. Eso era el bloqueo que llenaba el cajón de 21-40 ciclos.
   *
   *  Ahora sólo salen las tres cosas que cambian en cada ISR: cinco bytes.
   *  Los contadores se consultan cada VERIFICA_CADA muestras, más abajo.
   */
#if TRAZA_SECCION_CRITICA
  PORTB |= _BV(PB4);
#endif
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    hay = isr_lista;
    t0  = isr_t0;
    t1  = isr_t1;
    isr_lista = 0;
#if CLI_RELLENO >= 1
    relleno += isr_t1;
#endif
#if CLI_RELLENO >= 2
    relleno += isr_t0;
#endif
#if CLI_RELLENO >= 3
    relleno += isr_t1;
#endif
#if CLI_RELLENO >= 4
    relleno += isr_t0;
#endif
#if CLI_RELLENO >= 5
    relleno += isr_t1;
#endif
#if CLI_RELLENO >= 6
    relleno += isr_t0;
#endif
#if CLI_RELLENO >= 7
    relleno += isr_t1;
#endif
#if CLI_RELLENO >= 8
    relleno += isr_t0;
#endif
  }
#if TRAZA_SECCION_CRITICA
  PORTB &= ~_BV(PB4);
#endif

  if (hay && t1 >= t0) {
    /*  ⚠️ YA NO HAY QUE DESDOBLAR NADA, Y ESO CIERRA UN PENDIENTE VIEJO.
     *
     *  El enganche resuelve la dirección del contador con dos lecturas
     *  seguidas (ver traza_isr.h), así que `t0` y `t1` vienen con su valor
     *  real hasta 666 ciclos. Se acabó el umbral de `CUERPO_PISO`, que no
     *  podía distinguir una lectura doblada de una buena entre t0 ≈ 207 y
     *  245 — la ventana ciega que arrastrábamos desde la etapa 1.
     *
     *  `dobladas` deja de ser «las que hubo que adivinar» y pasa a ser un
     *  dato: cuántas veces la ISR siguió corriendo después del TOP.
     */
    /*  !! Contra el TOP DE AHORA, no contra la constante. Con el PLL moviendo
     *  el TOP esta linea comparaba contra 333 fijo, y cada vez que el TOP
     *  pasaba de 333 contaba como doblada una lectura perfectamente buena:
     *  en banco salto de 4 a 100. Era el instrumento, no la falla. Tercer
     *  lugar donde TOP_CUENTAS tenia que volverse variable.
     */
    if (t1 > spwm_top_actual()) dobladas++;

    mete(entrada, t0);
    mete(cuerpo,  (uint16_t)(t1 - t0));
    mete(ocupa,   (uint16_t)(t1 + EPILOGO_CICLOS));
    histoMete((t0 > PISO_CICLOS) ? (uint16_t)(t0 - PISO_CICLOS) : 0);
    if (t0 > UMBRAL_TARDE) tarde++;
  }

  // Los contadores de 32 bits, fuera de la ruta caliente: 46 veces por
  // segundo en vez de 55 000.
  if (++desdeCheck < VERIFICA_CADA) return;
  desdeCheck = 0;

  uint32_t n;
  uint16_t sob;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    n   = isr_n;
    sob = isr_sobrepasos;
  }

  if (n < isrCorte) return;
  isrCorte += (uint32_t)ISR_POR_SEGUNDO * SEGUNDOS_POR_REPORTE;

  if (cuerpo.n == 0) {
    Serial.println(F("  sin muestras (la ISR no esta corriendo?)"));
    return;
  }

  // --- cuántas ISR corrieron de verdad, contra cuántas recogio el lazo -------
  const uint32_t corrieron = (n > isrPrev) ? (n - isrPrev) : 1;
  isrPrev = n;

  // Se lee ANTES del veredicto y antes de reiniciar los contadores.
  const uint16_t adcPerdidas = adc_perdidas();

  Serial.print(F("ISR="));
  Serial.print(corrieron);
  Serial.print(F(" recogidas="));
  Serial.print(cuerpo.n);
  Serial.print(F(" ("));
  Serial.print((uint16_t)((cuerpo.n * 1000UL) / corrieron));
  Serial.print(F("/1000)"));

  // --- las tres series, en ciclos -------------------------------------------
  Serial.print(F("  entrada="));
  trio(entrada);
  Serial.print(F("  cuerpo="));
  trio(cuerpo);

  // --- costo propio: piso + cuerpo + epilogo --------------------------------
  // El piso es el minimo de entrada visto en la corrida: ahi nadie estorbo.
  const uint32_t propio = (uint32_t)entrada.minimo + cuerpo.maximo + EPILOGO_CICLOS;
  Serial.print(F("  PROPIO="));
  Serial.print(propio);
  Serial.print(F("c "));
  us(propio);
  Serial.print(F("us "));
  pct(propio);
  Serial.print('%');

  // --- ocupacion real: lo que de verdad hay que caber -----------------------
  Serial.print(F("  OCUPA="));
  Serial.print(ocupa.maximo);
  Serial.print(F("c "));
  us(ocupa.maximo);
  Serial.print(F("us "));
  pct(ocupa.maximo);
  Serial.print('%');

  // --- robo ajeno y sobrepasos ----------------------------------------------
  Serial.print(F("  dobladas="));
  Serial.print(dobladas);

  Serial.print(F("  robo="));
  Serial.print(entrada.maximo - entrada.minimo);
  Serial.print(F("c tarde="));
  Serial.print(tarde);

  /*  Nuevos de ESTE reporte, no el acumulado. El contador de la ISR nunca
   *  se reinicia (reiniciarlo pediría apagar interrupciones), así que la
   *  resta se hace aquí.
   */
  const uint16_t sobNuevos = (uint16_t)(sob - sobPrev);
  sobPrev = sob;

  uint16_t t0max;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { t0max = isr_t0_max; isr_t0_max = 0; }
  Serial.print(F("  t0max="));
  Serial.print(t0max);
  Serial.print(F("c"));
  /*  El límite duro: entrada + cuerpo(140) + epílogo(35) < 666. Arriba de 491
   *  se pierde un paso, y esto lo ve TODO — no tiene ventana ciega.
   */
  if (t0max > 491) Serial.print(F(" <<< ARRIBA DEL LIMITE"));

  Serial.print(F("  SOBREPASOS=+"));
  Serial.print(sobNuevos);
  Serial.print(F(" (total "));
  Serial.print(sob);
  Serial.print(')');

  // --- veredicto contra los umbrales de la Parte C, seccion C1 --------------
  const uint32_t periodo = 2UL * TOP_CUENTAS;
  Serial.print(F("  -> "));
  if (sobNuevos)                                 Serial.println(F("FALLA (paso perdido)"));
  else if (adcPerdidas)                          Serial.println(F("FALLA (disparo de ADC perdido)"));
  else if (ocupa.maximo * 10UL <= periodo * 7UL) Serial.println(F("PASA"));
  else if (ocupa.maximo * 10UL <= periodo * 9UL) Serial.println(F("AVISO"));
  else                                           Serial.println(F("FALLA"));

  // ---------- segunda linea: el histograma y el autoexamen ---------------
  Serial.print(F("   espera:"));
  for (uint8_t i = 0; i < CAJONES; i++) {
    Serial.print(' ');
    if (i == 0)               Serial.print(F("0="));
    else if (i == CAJONES - 1) { Serial.print('>'); Serial.print(TOPE[i - 1]); Serial.print('='); }
    else                      { Serial.print(TOPE[i]); Serial.print('='); }
    Serial.print(histo[i]);
  }

  // El CORTE: donde el histograma acumula 99.5 %. Es el ancho del bloqueo
  // mas grande que ocurre con frecuencia apreciable, y es lo que identifica
  // al culpable. Con 0 relleno deberia caer mucho mas abajo que en la v4.
  {
    const uint32_t meta = ((uint32_t)cuerpo.n * 995UL) / 1000UL;
    uint32_t ac = 0;
    uint8_t  i  = 0;
    for (; i < CAJONES; i++) { ac += histo[i]; if (ac >= meta) break; }
    Serial.print(F("   corte<="));
    if (i >= CAJONES - 1) Serial.print(F(">160"));
    else                  Serial.print(TOPE[i]);
    Serial.print('c');
  }

  // Fraccion que sufrio ALGUN retraso, en partes por mil.
  Serial.print(F(" bloqueadas="));
  Serial.print((uint16_t)(((cuerpo.n - histo[0]) * 1000UL) / cuerpo.n));
  Serial.print(F("/1000"));

  // Cuanto robo le toca a MI PROPIA seccion critica:
  //    fraccion = CLI_PROPIO_CICLOS x vueltas / F_CPU
  // en partes por mil, con cuidado de no desbordar en 32 bits.
  const uint32_t vps  = vueltas / SEGUNDOS_POR_REPORTE;
  const uint32_t mio  = (CLI_PROPIO_CICLOS * (vps / 100UL) * 1000UL) / (F_CPU / 100UL);
  Serial.print(F("   vueltas/s="));
  Serial.print(vps);
  Serial.print(F(" robo_mio="));
  Serial.print(mio);
  Serial.print(F("/1000"));

  // ---------- tercera linea: el ADC --------------------------------------
  {
    const uint32_t mi = adc_muestras(ADC_RANURA_INV);
    const uint32_t mr = adc_muestras(ADC_RANURA_RED);
    const uint32_t mb = adc_muestras(ADC_RANURA_BAT);
    const uint16_t pe = adcPerdidas;

    Serial.print(F("   ADC inv/red/bat="));
    Serial.print(mi); Serial.print('/');
    Serial.print(mr); Serial.print('/');
    Serial.print(mb);

    // El reparto de DC-025 debe salir 2:1:1. Se reporta en centesimas para
    // no necesitar punto flotante: 200 = exactamente el doble.
    if (mr) { Serial.print(F(" razon=")); Serial.print((uint16_t)((mi * 100UL) / mr)); Serial.print(F("/100")); }

    // Esperadas: una conversion cada 4 desbordes.
    const uint32_t esp = corrieron / ADC_DESBORDES_POR_DISPARO;
    Serial.print(F(" esperadas=")); Serial.print(esp);

    Serial.print(F(" anillo="));
  Serial.print(rms_anillo_perdidos());
  Serial.print(F(" descartadas="));
  Serial.print(rms_descartadas());
  Serial.print(F(" frontPerd="));
  Serial.print(rms_fronteras_perdidas_n());
  Serial.print(F(" PERDIDAS=")); Serial.print(pe);

    Serial.print(F("  cuentas=")); Serial.print(adc_cuentas(ADC_RANURA_INV));
    Serial.print('/');             Serial.print(adc_cuentas(ADC_RANURA_RED));
    Serial.print('/');             Serial.print(adc_cuentas(ADC_RANURA_BAT));

    if (pe) Serial.print(F("   <<< NO CABE: revisar ADC_DESBORDES_POR_DISPARO"));
    adc_reiniciar_contadores();
  }

  // ---------- cuarta linea: el enlace ------------------------------------
  Serial.print(F("   I2C(maestro) ok="));
  Serial.print(enlace_envios_ok());
  Serial.print(F(" CRCmalo="));
  Serial.print(enlace_envios_malos());
  Serial.print(F(" sinResp="));
  Serial.print(enlace_sin_respuesta());
  Serial.print(F(" usMax="));
  Serial.print(enlace_us_max());
  Serial.print(F(" seq="));
  Serial.print(enlace_ultimo_seq());
  Serial.print(enlace_aux_presente() ? F(" AUX-OK") : F(" AUX-AUSENTE"));

  // ---------- quinta linea: la red, el cruce y el RMS ---------------------
  {
    const uint16_t cruces = cmp_cruces(), rech = cmp_rechazados(), hue = cmp_huecos();
    const uint32_t fmhz = cmp_frecuencia_mhz();

    Serial.print(F("   RED "));
    Serial.print(cmp_red_presente() ? F("presente") : F("AUSENTE "));
    Serial.print(F(" cruces="));
    Serial.print(cruces);
    Serial.print(F(" rech="));
    Serial.print(rech);
    Serial.print(F(" huecos="));
    Serial.print(hue);

    Serial.print(F("  f="));
    if (fmhz) {
      Serial.print(fmhz / 1000);
      Serial.print('.');
      const uint16_t d = (uint16_t)(fmhz % 1000);
      if (d < 100) Serial.print('0');
      if (d < 10)  Serial.print('0');
      Serial.print(d);
      Serial.print(F(" Hz"));
      const int32_t desvio = (int32_t)fmhz - (int32_t)RED_NOMINAL_MHZ;
      Serial.print(F(" ("));
      if (desvio >= 0) Serial.print('+');
      Serial.print(desvio);
      Serial.print(F(" mHz)"));
    } else {
      Serial.print(F("---"));
    }

    Serial.print(F("  semiper="));
    Serial.print(cmp_semiperiodo_us());
    Serial.print(F("us"));

    /*  Criterio (a): dos cruces por ciclo de línea.
     *
     *  ⚠️ Corregido el 24-nov. Antes comparaba contra `120 × segundos`, y el
     *  reporte NO dura un segundo: su base de tiempo son los desbordes del
     *  SPWM y varió entre 23 193 y 24 937 — ±2 %. `cruces` seguía esa
     *  variación al pie de la letra (114 en un reporte corto, 121 en uno
     *  largo) y mi aviso daba falsa alarma. Lo correcto es
     *
     *      esperados = ISR × 120.12 / 24024 = ISR / 200
     */
    const uint16_t crucesEsperados = (uint16_t)(corrieron / 200UL);
    const int16_t  faltan = (int16_t)crucesEsperados - (int16_t)cruces;
    Serial.print(F(" esp="));
    Serial.print(crucesEsperados);
    if (cmp_red_presente() && (faltan > 3 || faltan < -3))
      Serial.print(F("   <<< CRUCES FUERA DE CUENTA"));

    Serial.println();
    rms_atender(); cmp_atender();   // el reporte bloquea el lazo: ver el anillo

    /*  LA PREGUNTA QUE DECIDE EL ARREGLO: a qué distancia del cruce llegan los
     *  flancos rechazados. Concentrados abajo de 50 µs = repique por falta de
     *  histéresis. Repartidos en cientos de µs = recruce por armónicos.
     */
    if (rech || cmp_rech_direccion()) {
      Serial.print(F("   rechazos por distancia al cruce (us):"));
      for (uint8_t k = 0; k < CMP_CAJONES_N; k++) {
        Serial.print(F("  <="));
        Serial.print(cmp_histograma_tope(k));
        Serial.print('=');
        Serial.print(cmp_histograma(k));
      }
      Serial.print(F("   por direccion="));
      Serial.println(cmp_rech_direccion());
      rms_atender(); cmp_atender();   // el reporte bloquea el lazo: ver el anillo
    }

    /*  EL JITTER DEL CRUCE ACEPTADO — el criterio que de verdad importa, en
     *  vez de pedir `rech = 0` a un comparador que no tiene histéresis.
     */
    {
      uint16_t jmin, jprom, jmax, jsig;
      if (cmp_jitter(&jmin, &jprom, &jmax, &jsig)) {
        Serial.print(F("   semiperiodo "));
        Serial.print(jmin); Serial.print('/');
        Serial.print(jprom); Serial.print('/');
        Serial.print(jmax);
        Serial.print(F("us  sigma="));
        Serial.print(jsig);
        Serial.print(F("us"));

        /*  σ del cruce = σ del semiperiodo / √2, porque el semiperiodo es la
         *  diferencia de dos cruces independientes. Y a grados: un ciclo de
         *  60 Hz son 16 667 µs = 360°, o sea 46.3 µs por grado.
         *
         *  Se hace en enteros: ×1000/√2 = ×707, y ×360/16667 = ×1000/46297.
         */
        const uint32_t sigCruceMil = ((uint32_t)jsig * 707UL);          // µs ×1000
        const uint32_t gradoMil    = sigCruceMil / 46UL;                // milésimas de grado
        Serial.print(F("  -> jitter del cruce "));
        Serial.print(gradoMil / 1000);
        Serial.print('.');
        Serial.print((gradoMil % 1000) / 100);
        Serial.print((gradoMil % 100) / 10);
        Serial.print(F(" grados (criterio: < 2.0)"));
        if (gradoMil > 2000) Serial.print(F("   <<< JITTER ALTO"));
        Serial.println();
        rms_atender(); cmp_atender();   // el reporte bloquea el lazo: ver el anillo
      }
    }

    cmp_reiniciar();
  }

  // ---------- sexta linea: las dos ventanas de RMS ------------------------
  {
    uint32_t prom, sigma;

    /* ---- linea nueva: pinza de corriente y detector de fase -------------
     *
     *  FASE: resta de dos sellos de 4 us tomados con el MISMO `reloj_4us()`
     *  —uno en la ISR del comparador al cruzar la red, otro en la rama de
     *  ciclo nuevo del SPWM al cruzar el inversor—. Por usar la misma
     *  secuencia de instrucciones, cualquier sesgo se cancela en la resta.
     *  Resolucion 0.086 grados, siete veces mas fina que el jitter de 0.59.
     */
    {
      sct_atender();
      Serial.print(F("   PINZA "));
      if (!sct_pinza_presente()) {
        Serial.print(F("AUSENTE (CD="));
        Serial.print(sct_cd_cuentas());
        Serial.print(F(", esperado 511)"));
      } else {
        const uint16_t ma = sct_corriente_ma();
        Serial.print(ma);
        Serial.print(F(" mA  CD="));
        Serial.print(sct_cd_cuentas());
        if (ma == 0) Serial.print(F("  (bajo el piso de ruido)"));
      }

      const uint16_t tRed = cmp_t_ultimo_cruce();
      const uint16_t tInv = spwm_t_cruce();
      if (cmp_red_presente() && spwm_n_cruce() != 0) {
        /*  Misma resta que usa el PLL, hecha por la misma pieza, y contra el
         *  sello de UN SOLO SENTIDO. Lo de antes restaba un sello de 120/s
         *  contra uno de 60/s y reducia en uint16 modulo 4162: salia ambiguo
         *  en 180 grados y roto cuando la red cruzaba primero.
         */
        int16_t g10 = (int16_t)cmp_fase_x10();
        if (g10 > 1800) g10 -= 3600;
        Serial.print(F("  FASE inv-red="));
        Serial.print(g10 / 10);
        Serial.print(F("."));
        Serial.print((g10 < 0 ? -g10 : g10) % 10);
        Serial.print(F(" grados"));

        /*  Deriva: nuestra frecuencia es exacta por construccion,
         *  24 024 / 400 = 60.060 Hz. La diferencia da el batimiento.
         */
        /*  !! `cmp_frecuencia_mhz()` NO sirve aqui: `cmp_reiniciar()` corre
         *  unas lineas arriba y pone su promedio en cero, asi que devolvia 0 y
         *  la deriva salia -60060 mHz en todos los reportes. Se mide con
         *  nuestros propios sellos, que nadie reinicia.
         */
        const int32_t dmhz = pll_red_mhz();
        Serial.print(F("  deriva="));
        Serial.print(dmhz);
        Serial.print(F(" mHz"));
        if (dmhz != 0) {
          Serial.print(F("  vuelta cada "));
          Serial.print((uint16_t)(1000000L / (dmhz < 0 ? -dmhz : dmhz)));
          Serial.print(F(" ms"));
        }
      }

      /* ---- estado del PLL ------------------------------------------- */
      Serial.print(F("\n   PLL "));
      switch (pll_estado()) {
        case PLL_LIBRE:
          Serial.print(F("SOLTADO A MANO (cristal) — teclea p para el automatico"));
          break;
        case PLL_ENGANCHANDO:
          Serial.print(F("ENGANCHANDO  error="));
          Serial.print(pll_error_grados_x10() / 10);
          Serial.print(F("."));
          Serial.print(abs(pll_error_grados_x10()) % 10);
          Serial.print(F(" grados"));
          break;
        case PLL_ENGANCHADO:
          Serial.print(F("*** FASE ESTABLE, ENGANCHADO ***  tardo "));
          Serial.print(pll_ms_para_enganchar());
          Serial.print(F(" ms   error="));
          Serial.print(pll_error_grados_x10() / 10);
          Serial.print(F("."));
          Serial.print(abs(pll_error_grados_x10()) % 10);
          Serial.print(F(" grados"));
          break;
        case PLL_FUERA_RANGO:
          Serial.print(F("SOLTADO: la fuente se salio de +-2 Hz"));
          break;
        case PLL_SIN_RED:
          /*  No es lo mismo que ENGANCHANDO. Enganchando quiere decir "la
           *  estoy alcanzando"; esto quiere decir "no hay a que engancharse".
           *  Decirlo mal es lo que hacia el firmware anterior.
           */
          Serial.print(F("SOLTADO: NO HAY RED (sin cruces que seguir)"));
          break;
      }
      /*  Muestras de fase imposibles que el filtro tiro. Si esto crece rapido
       *  el problema esta en el detector de cruce, no en el lazo.
       */
      if (pll_descartados()) {
        Serial.print(F("  imposibles="));
        Serial.print(pll_descartados());
      }
      /*  Salud del detector de sentido. Debe vivir pegado a +60. Si anda cerca
       *  de cero, ACO esta inservible y el problema es del hardware del cruce.
       */
      Serial.print(F("  voto="));
      Serial.print(cmp_voto_sentido());

      /*  EL DETECTOR POR PRODUCTO, AL LADO DEL DE CRUCE POR CERO.
       *
       *  Los dos miden lo mismo: en que punto de NUESTRO ciclo esta la red.
       *  Uno lo saca de un instante, el otro de 25 muestras. Si el de
       *  producto sale limpio donde el de cruce brinca, ya sabemos cual
       *  llevar al PLL.
       */
      if (fase_activa) {
        int16_t fp; uint8_t fn;
        Serial.print(F("\n   PRODUCTO "));
        if (fase_leer(&fp, &fn)) {
          Serial.print(fp / 10); Serial.print('.');
          Serial.print((fp < 0 ? -fp : fp) % 10);
          Serial.print(F(" grados  n=")); Serial.print(fn);
        } else {
          Serial.print(F("sin muestras suficientes"));
        }
        if (fase_perdidas()) {
          Serial.print(F("  perdidas=")); Serial.print(fase_perdidas());
        }
      }

      /*  Los ocho ultimos errores CRUDOS, uno por ciclo de salida. Esto es lo
       *  que el filtro esconde, y es lo unico que puede decir de donde salen
       *  las muestras imposibles.
       */
      Serial.print(F("\n   crudo:"));
      for (uint8_t k = 0; k < 8; k++) {
        const int16_t v = pll_huella(k);
        Serial.print(F(" "));
        Serial.print(v / 10);
        Serial.print(F("."));
        Serial.print((v < 0 ? -v : v) % 10);
      }
      if (pll_estado() != PLL_LIBRE) {
        Serial.print(F("  corrigiendo "));
        Serial.print(pll_correccion_mhz());
        Serial.print(F(" mHz  TOP="));
        Serial.print(spwm_top_actual());
      }
      Serial.println();
    }

    Serial.print(F("   RMS red "));
    est_resumen(est[RMS_RED], &prom, &sigma);
    if (est[RMS_RED].vent) {
      imprime_ac(prom, MV_POR_CUENTA_X100_RED);
      Serial.print(F("  sigma="));
      imprime_ac(sigma, MV_POR_CUENTA_X100_RED);
      /*  ⚠️ EL MÍNIMO Y EL MÁXIMO, que llevaba tres versiones acumulando sin
       *  imprimir. Con σ sola no se distingue UNA ventana muy mala de MUCHAS
       *  ventanas un poco malas, y esas dos cosas se arreglan distinto.
       */
      Serial.print(F("  min/max="));
      Serial.print(est[RMS_RED].minimo);
      Serial.print('/');
      Serial.print(est[RMS_RED].maximo);
      Serial.print('c');
      Serial.print(F("  CD="));
      Serial.print(est[RMS_RED].cdUlt);
      Serial.print(F(" n="));
      Serial.print(est[RMS_RED].nUlt);
      Serial.print(F(" vent="));
      Serial.print(est[RMS_RED].vent);
      // El par de la red son 12 + 13 = 25 muestras = un ciclo exacto.
      if (est[RMS_RED].nUlt < 24 || est[RMS_RED].nUlt > 26)
        Serial.print(F("   <<< PAR DE LA RED INCOMPLETO"));
    } else {
      Serial.print(F("sin ventanas"));
    }

    Serial.print(F(" | inv "));
    est_resumen(est[RMS_INV], &prom, &sigma);
    if (est[RMS_INV].vent) {
      imprime_ac(prom, MV_POR_CUENTA_X100_INV);
      Serial.print(F("  CD="));
      Serial.print(est[RMS_INV].cdUlt);
      Serial.print(F(" n="));
      Serial.print(est[RMS_INV].nUlt);
      Serial.print(F(" vent="));
      Serial.print(est[RMS_INV].vent);
      /*  ⚠️ Corregido el 24-nov: comparaba contra 25 cuando el RMS pasó a
       *  trabajar por PARES, así que el par del inversor trae 50 y el de la
       *  red 25. Daba falsa alarma en todos los reportes.
       */
      if (est[RMS_INV].nUlt != 2 * RMS_MUESTRAS_INV)
        Serial.print(F("   <<< PAR DEL INVERSOR INCOMPLETO"));
    } else {
      Serial.print(F("sin ventanas"));
    }

    const uint16_t desb = rms_desbordes_red();
    if (desb) {
      Serial.print(F("   <<< ventanas de red sin cerrar: "));
      Serial.print(desb);
      Serial.print(F(" (comparador sin cruces?)"));
    }
    Serial.println();
    rms_atender(); cmp_atender();   // el reporte bloquea el lazo: ver el anillo

    est_cero(est[RMS_INV]);
    est_cero(est[RMS_RED]);
    rms_reiniciar();
  }

  // El piso tiene que ser el que creemos; si no, todo lo demas se corre.
  /*  Si la ENTRADA misma se acerca al TOP, el instrumento se queda sin
   *  margen: pasando 333 ni siquiera t0 se puede desdoblar, porque no hay
   *  un piso conocido contra el cual compararlo.
   */
  if (entrada.maximo > 300) {
    Serial.print(F("   !! entrada="));
    Serial.print(entrada.maximo);
    Serial.print(F(" cerca de TOP="));
    Serial.print(TOP_CUENTAS);
    Serial.print(F(": el instrumento pierde margen"));
  }

  if (entrada.minimo != PISO_CICLOS) {
    Serial.print(F("   !! PISO observado="));
    Serial.print(entrada.minimo);
    Serial.print(F(" esperado="));
    Serial.print(PISO_CICLOS);
  }
  Serial.println();
  rms_atender(); cmp_atender();   // el reporte bloquea el lazo: ver el anillo

  cero(entrada);
  cero(cuerpo);
  cero(ocupa);
  tarde = 0;
  dobladas = 0;
  vueltas = 0;
  for (uint8_t i = 0; i < CAJONES; i++) histo[i] = 0;
}
