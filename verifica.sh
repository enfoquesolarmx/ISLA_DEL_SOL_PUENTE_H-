#!/bin/sh
# =============================================================================
#  verifica.sh  -  Isla del Sol: todas las comprobaciones, de un tirón, OFFLINE
#  Licencia: MIT (ver LICENSE.md). No necesita internet ni modelo de lenguaje.
#
#  Uso:   ./verifica.sh
#
#  Sale con 0 si todo pasa, 1 si algo falla. Lo que comprueba:
#
#    1. Traslapes: ninguna red encima de otra, en las 9 placas.
#       Un traslape es un corto o un relleno de zonas VIEJO guardado en el
#       archivo. Nunca es una decisión de diseño.
#    2. La suite de regresión del medidor: 8 casos sintéticos, cada uno con su
#       control positivo, el conteo de nodos que atrapa pases en vacío, y la
#       invariante de conectividad sobre cada placa real.
#    3. Los criterios de aislamiento que tienen número escrito.
#
#  🛑 ANTES DE GENERAR GERBERS: abra la placa en KiCad, B para rellenar,
#     GUARDE, y hasta entonces exporte. Lo que se fabrica es el relleno
#     guardado, no el que el DRC calcula para sí mismo. (Caso del 2026-12-03:
#     el DRC dijo "sin errores" sobre un archivo con un corto adentro.)
# =============================================================================
set -u
cd "$(dirname "$0")" || exit 2
FALLAS=0

python3 -c 'import shapely' 2>/dev/null || {
  echo "Falta shapely:   pip3 install --break-system-packages shapely"
  exit 2
}

echo "=============================================================="
echo " 1. TRASLAPES  (una red encima de otra = corto o relleno viejo)"
echo "=============================================================="
python3 -I herramientas/busca_traslapes.py || FALLAS=$((FALLAS+1))

echo
echo "=============================================================="
echo " 2. SUITE DEL MEDIDOR  (casos sintéticos + las 9 placas)"
echo "=============================================================="
python3 -I herramientas/pruebas/prueba_mide_separacion.py || FALLAS=$((FALLAS+1))

echo
echo "=============================================================="
echo " 3. CRITERIOS DE AISLAMIENTO CON NÚMERO ESCRITO"
echo "=============================================================="

# GATE_DRIVER_IRS2186: el esquemático pide 0.6 mm entre el dominio flotante
# (VS1, VB1, HA_OUT, cátodo de D5) y todo lo demás. OJO: 15V NO va en ese
# grupo — está referido a GND, y meterlo eximiría de la regla justo a los
# pares que la regla existe para vigilar.
P=hardware/gate-drivers/irs2186/GATE_DRIVER_IRS2186.kicad_pcb
if [ -f "$P" ]; then
  echo "--- IRS2186: dominio HV contra el resto, pedido 0.6 mm"
  python3 -I herramientas/mide_separacion.py "$P" \
    'VS1,VB1,HA_OUT,Net-(D5-K)' 0.6 | tail -4 || FALLAS=$((FALLAS+1))
else
  echo "--- IRS2186: no encontré $P"; FALLAS=$((FALLAS+1))
fi

echo
echo "=============================================================="
if [ "$FALLAS" -eq 0 ]; then
  echo " ✅ TODO PASA"
  echo
  echo " Recuerde: esto mide el COBRE GUARDADO en los archivos. No sustituye"
  echo " al DRC de KiCad, ni al banco. Y no dice nada de lo que falta medir"
  echo " con multímetro: vea docs/pendientes_de_banco.md"
  exit 0
fi
echo " 🛑 $FALLAS bloque(s) con fallas. Lea arriba: cada uno dice qué y dónde."
echo
echo " Si es un traslape: abra esa placa en KiCad, B para rellenar, guarde, y"
echo " vuelva a correr esto. Si el traslape SIGUE después de rellenar, es un"
echo " corto de verdad y hay que reencaminar."
exit 1
