#!/usr/bin/env python3
"""
Busca TRASLAPES en un .kicad_pcb: cobre de una red encima de cobre de otra.

POR QUÉ EXISTE
--------------
El 2026-12-03, en SENSOR_DC_INA_COMPARADOR_V2, el plano de GND se montaba sobre
la pista de SENSOR_OK en (120.96, 46.06) de B.Cu: 0.426 x 0.300 mm, el ancho
COMPLETO de la pista. Esa pista sale del pad Q1.1 (colector) y el emisor de Q1
va a GND, asi que en cobre era exactamente la falla que el README de ese modulo
describe como la unica de una sola pieza que anula el disparo duro de DC-014
sin que se note: Q1 en corto colector-emisor.

El DRC de KiCad habia reportado limpio. En su dialogo viene palomeado
"Rellenar todas las zonas antes del DRC": rellena en memoria, mide eso, y
reporta sobre una placa que NO es la del archivo. Lo que se fabrica es el
relleno guardado. El relleno guardado tenia el corto.

Se arreglo con B + guardar: 164 pistas y 4 vias identicas, cero cobre movido,
solo cambiaron los vertices del relleno (1993 -> 1963). Era relleno viejo.

QUE COMPRUEBA, Y POR QUE ES DISTINTO DE MEDIR SEPARACIONES
----------------------------------------------------------
`mide_separacion.py` contesta "que tan cerca estan dos redes". Esta contesta
una pregunta mas burda y mas barata: "hay alguna red ENCIMA de otra". No
necesita saber el criterio de la placa, ni clases de red, ni reglas propias.
Un traslape es un corto o un relleno viejo; nunca es una decision de diseno.

Por eso corre sobre todas las placas de una, sin configurar nada, y por eso
vale como auditoria: no hay criterio que afinar ni excepcion que justificar.

REGLA QUE DEJA ESTE CASO, PARA TODO EL PROYECTO
-----------------------------------------------
Antes de generar Gerbers: B (rellenar), guardar, y hasta entonces exportar.
Un DRC limpio sobre un archivo sin rellenar no prueba nada de la placa que va
a salir de la fabrica.

Uso:  python3 -I herramientas/busca_traslapes.py                 (todo hardware/)
      python3 -I herramientas/busca_traslapes.py PLACA.kicad_pcb [PLACA...]

Sale con codigo 1 si encuentra aunque sea uno.
"""
import os
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)

try:
    from shapely.ops import unary_union
except ImportError:
    print("hace falta shapely:  pip install shapely")
    sys.exit(2)

import mide_separacion as M

# Un traslape mas chico que esto es ruido de redondeo de los poligonos de
# relleno, no cobre. El caso real medido fue de 0.1242 mm2: tres ordenes de
# magnitud arriba.
MINIMO_MM2 = 1e-4


def traslapes(pcb):
    """[(area_mm2, capa, redA, redB, cx, cy)] ordenado de mayor a menor."""
    raiz = M.tokeniza(open(pcb, encoding='utf-8').read())
    geo = M.recoge(raiz)
    hallados = []
    for capa in geo:
        redes = {r: unary_union(gs) for r, gs in geo[capa].items() if r}
        nombres = sorted(redes)
        for i in range(len(nombres)):
            for j in range(i + 1, len(nombres)):
                o = redes[nombres[i]].intersection(redes[nombres[j]])
                if o.area > MINIMO_MM2:
                    x0, y0, x1, y1 = o.bounds
                    hallados.append((o.area, capa, nombres[i], nombres[j],
                                     (x0 + x1) / 2, (y0 + y1) / 2))
    return sorted(hallados, reverse=True)


def main():
    pcbs = sys.argv[1:]
    if not pcbs:
        raiz_repo = os.path.dirname(AQUI)
        for d, _, fs in os.walk(os.path.join(raiz_repo, 'hardware')):
            for f in fs:
                if f.endswith('.kicad_pcb'):
                    pcbs.append(os.path.join(d, f))
    if not pcbs:
        print("no encontre ninguna placa")
        sys.exit(2)

    sucias = 0
    for pcb in sorted(pcbs):
        nombre = os.path.basename(pcb).replace('.kicad_pcb', '')
        try:
            h = traslapes(pcb)
        except Exception as e:
            print(f"  ERROR  {nombre}: {e}")
            sucias += 1
            continue
        if h:
            sucias += 1
            print(f"  TRASLAPE  {nombre}")
            for a, capa, ra, rb, cx, cy in h:
                print(f"       {capa:6s} '{ra}' ENCIMA de '{rb}'   "
                      f"{a:.4f} mm2  en ({cx:.2f}, {cy:.2f})")
        else:
            print(f"  ok        {nombre}")

    print()
    if sucias:
        print(f"{sucias} placa(s) con traslape.")
        print("Abra la placa en KiCad, B para rellenar, guarde, y vuelva a correr esto.")
        print("Si el traslape sigue despues de rellenar, es un corto de verdad:")
        print("hay que reencaminar.")
        sys.exit(1)
    print(f"{len(pcbs)} placa(s) sin traslapes.")


if __name__ == '__main__':
    main()
