#!/usr/bin/env python3
"""
Prueba de regresión de `herramientas/mide_separacion.py`.

POR QUÉ EXISTE, Y NO ES ADORNO
------------------------------
La primera versión de ese script estuvo mal **dos veces**, y no lo cazó ninguna
prueba: lo cazó el usuario, midiendo a mano en KiCad una separación de 0.25 mm
que no cuadraba con lo que el script decía. Los dos errores eran de geometría y
los dos daban resultados que *parecían* razonables:

  1. **El signo del giro.** KiCad tiene la Y hacia abajo, así que un ángulo
     positivo gira antihorario en pantalla pero invierte el signo de Y en el
     archivo. Al girar al revés, una huella a 90° quedaba con sus dos pads
     intercambiados. En el módulo IRS2186 eso ponía una pista de VS1 encima del
     pad de VB1 de D6 — un corto que el DRC de KiCad no reportaba, porque el
     corto sólo existía en mi cuenta.

  2. **Los pads ovalados.** La fórmula suponía ancho ≥ alto. Con un pad de
     1.8 × 3.3 (los de J1) salía una cápsula de 4.05 mm de ancho, más grande
     que el pad real, y "tocaba" al vecino de 3.5 mm de paso.

Un medidor de separaciones que se equivoca **hacia abajo** es peor que no tener
medidor: inventa violaciones que no existen y hace mover cobre que estaba bien.
Y si se equivocara hacia arriba, dejaría pasar una de verdad.

LA INVARIANTE QUE LO ATRAPA
---------------------------
`prueba_conectividad_contra_geometria` es la prueba que habría atrapado el error
desde el principio, y es la que vale: **en una placa enrutada, cada extremo de
pista tiene que caer sobre cobre de su propia red** (un pad, una vía u otra
pista). Si la geometría calculada no coincide con la conectividad que KiCad ya
resolvió, la geometría está mal. No hace falta saber la respuesta correcta de
antemano: la placa se delata sola.

Uso:  python3 -I herramientas/pruebas/prueba_mide_separacion.py
      python3 -I herramientas/pruebas/prueba_mide_separacion.py PLACA.kicad_pcb
"""
import os
import re
import sys
import math
import tempfile

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(AQUI))

try:
    from shapely.ops import unary_union
except ImportError:
    print("hace falta shapely:  pip install shapely")
    sys.exit(2)

import mide_separacion as M


fallos = []


def comprueba(nombre, obtenido, esperado, tol=1e-6):
    ok = abs(obtenido - esperado) <= tol
    print(f"   {'ok  ' if ok else 'FALLA'}  {nombre}: {obtenido:.4f} (esperado {esperado:.4f})")
    if not ok:
        fallos.append(nombre)


# ---------------------------------------------------------------- placa falsa

def placa(cuerpo, redes=('A', 'B')):
    """Arma un .kicad_pcb mínimo pero válido para el parser."""
    decl = '\n'.join(f'\t(net {i + 1} "{n}")' for i, n in enumerate(redes))
    return f'(kicad_pcb\n\t(version 20241229)\n\t(generator "prueba")\n\t(net 0 "")\n{decl}\n{cuerpo}\n)\n'


def pad(ref, x, y, rot, pads):
    """Una huella con sus pads. `pads` = [(num, forma, ox, oy, pang, w, h, net)]."""
    t = [f'\t(footprint "prueba:{ref}"\n\t\t(layer "F.Cu")\n\t\t(at {x} {y} {rot})',
         f'\t\t(property "Reference" "{ref}" (at 0 0 0))']
    for num, forma, ox, oy, pang, w, h, net in pads:
        t.append(f'\t\t(pad "{num}" smd {forma}\n'
                 f'\t\t\t(at {ox} {oy} {pang})\n'
                 f'\t\t\t(size {w} {h})\n'
                 f'\t\t\t(layers "F.Cu")\n'
                 f'\t\t\t(net {net[0]} "{net[1]}")\n\t\t)')
    t.append('\t)')
    return '\n'.join(t)


def pista(x1, y1, x2, y2, w, net):
    return (f'\t(segment\n\t\t(start {x1} {y1})\n\t\t(end {x2} {y2})\n'
            f'\t\t(width {w})\n\t\t(layer "F.Cu")\n\t\t(net {net})\n\t)')


def distancia(texto, ra, rb, capa='F.Cu'):
    with tempfile.NamedTemporaryFile('w', suffix='.kicad_pcb', delete=False,
                                     encoding='utf-8') as f:
        f.write(texto)
        ruta = f.name
    try:
        raiz = M.tokeniza(open(ruta, encoding='utf-8').read())
        geo = M.recoge(raiz)
        A = unary_union([g for g in geo[capa].get(ra, [])])
        B = unary_union([g for g in geo[capa].get(rb, [])])
        return A.distance(B)
    finally:
        os.unlink(ruta)


# ------------------------------------------------------------------- pruebas

def prueba_sin_giro():
    """Dos pads rectangulares de 1×1, centros a 3 mm: separación 2 mm."""
    print("\n1) rectángulos sin giro")
    t = placa(pad('U1', 10, 10, 0, [
        ('1', 'rect', -1.5, 0, 0, 1, 1, (1, 'A')),
        ('2', 'rect', 1.5, 0, 0, 1, 1, (2, 'B')),
    ]))
    comprueba("pads 1x1 a 3 mm de centro", distancia(t, 'A', 'B'), 2.0)


def prueba_giro_90():
    """EL ERROR 1. Huella a 90°: los pads van arriba y abajo, no a los lados.

    Si el signo del giro está mal, el pad de A y el de B se intercambian. La
    distancia entre ellos no cambia —son simétricos—, así que medirla no sirve:
    hay que comprobar la POSICIÓN de cada uno.
    """
    print("\n2) huella girada 90°: posición de cada pad (el error 1)")
    t = placa(pad('D6', 55.54, 56.6375, 90, [
        ('1', 'rect', -2, 0, 90, 2.5, 1.8, (1, 'A')),
        ('2', 'rect', 2, 0, 90, 2.5, 1.8, (2, 'B')),
    ]))
    raiz = M.tokeniza(t)
    fp = M.hijos(raiz, 'footprint')[0]
    at = M.hijo(fp, 'at')
    fx, fy, fang = M.num(at[1]), M.num(at[2]), M.num(at[3])
    pos = {}
    for p in M.hijos(fp, 'pad'):
        a = M.hijo(p, 'at')
        rx, ry = M.gira(M.num(a[1]), M.num(a[2]), fang)
        pos[p[1]] = (fx + rx, fy + ry)
    # Con Y hacia abajo y 90° antihorario en pantalla: (-2,0) -> (0,+2)
    comprueba("pad 1, coordenada X", pos['1'][0], 55.5400, 1e-4)
    comprueba("pad 1, coordenada Y", pos['1'][1], 58.6375, 1e-4)
    comprueba("pad 2, coordenada X", pos['2'][0], 55.5400, 1e-4)
    comprueba("pad 2, coordenada Y", pos['2'][1], 54.6375, 1e-4)


def prueba_ovalado_alto():
    """EL ERROR 2. Pad ovalado más alto que ancho: no debe ensancharse.

    1.8 de ancho × 3.3 de alto, dos pads con paso de 3.5 mm: la separación real
    es 3.5 - 1.8 = 1.7 mm. Con la fórmula vieja salía 0 (cápsula de 4.05 mm).
    """
    print("\n3) pad ovalado más alto que ancho, paso de 3.5 mm (el error 2)")
    t = placa(pad('J1', 70.2, 41.2, 180, [
        ('1', 'oval', 0, 0, 180, 1.8, 3.3, (1, 'A')),
        ('2', 'oval', 3.5, 0, 180, 1.8, 3.3, (2, 'B')),
    ]))
    comprueba("dos pads 1.8x3.3 a 3.5 mm", distancia(t, 'A', 'B'), 1.7, 1e-3)


def prueba_pista_con_ancho():
    """La pista cuenta con su ancho, no como línea."""
    print("\n4) la pista mide con su ancho")
    t = placa(pista(0, 0, 10, 0, 0.5, 1) + '\n' + pista(0, 2, 10, 2, 0.5, 2))
    comprueba("dos pistas de 0.5 a 2 mm de eje", distancia(t, 'A', 'B'), 1.5, 1e-3)


def prueba_se_tocan():
    """Dos cosas que se tocan dan 0, y eso también tiene que salir bien."""
    print("\n5) cobre que sí se toca da cero")
    t = placa(pista(0, 0, 10, 0, 1.0, 1) + '\n' + pista(0, 1, 10, 1, 1.0, 2))
    comprueba("pistas de 1.0 a 1 mm de eje (borde con borde)", distancia(t, 'A', 'B'), 0.0, 1e-9)


def prueba_roundrect_esquina():
    """EL ERROR 5. Un pad roundrect NO es un rectángulo: sus esquinas van cortadas.

    Aproximarlas como cuadradas mete cobre que no existe, y lo mete justo en la
    diagonal de la esquina -- que es donde las zonas se arriman. El resultado son
    violaciones INVENTADAS: el script reporta menos separación de la que hay.

    Pasó de verdad, el 2026-12-03, en el GATE_DRIVER_IRS2186: reportaba
    VS1 <-> 15V en 0.582 mm contra un criterio de 0.6, y el valor real era
    0.601. Los dos "contactos" caían exactamente en la esquina de un pad.

    Geometría de la prueba: pad A de 2x2 con rratio 0.25 (radio 0.5), así que
    su esquina es un arco con centro en (10.5, 10.5). Pad B, pequeño, con su
    esquina más cercana en (11.9, 11.9).

        con esquina cuadrada:  |(11.9,11.9) - (11,11)|      = 1.2728
        con esquina redonda:   |(11.9,11.9) - (10.5,10.5)| - 0.5 = 1.4799
    """
    print("\n7) esquinas de un pad roundrect (el error 5)")
    cuerpo = (
        '\t(footprint "prueba:A"\n\t\t(layer "F.Cu")\n\t\t(at 10 10 0)\n'
        '\t\t(property "Reference" "A" (at 0 0 0))\n'
        '\t\t(pad "1" smd roundrect\n\t\t\t(at 0 0 0)\n\t\t\t(size 2 2)\n'
        '\t\t\t(roundrect_rratio 0.25)\n'
        '\t\t\t(layers "F.Cu")\n\t\t\t(net 1 "A")\n\t\t)\n\t)\n'
        '\t(footprint "prueba:B"\n\t\t(layer "F.Cu")\n\t\t(at 12 12 0)\n'
        '\t\t(property "Reference" "B" (at 0 0 0))\n'
        '\t\t(pad "1" smd rect\n\t\t\t(at 0 0 0)\n\t\t\t(size 0.2 0.2)\n'
        '\t\t\t(layers "F.Cu")\n\t\t\t(net 2 "B")\n\t\t)\n\t)'
    )
    d = distancia(placa(cuerpo), 'A', 'B')
    comprueba("pad roundrect contra su vecino en diagonal", d, 1.4799, 2e-3)
    if d < 1.35:
        print("      (ese valor es el de una esquina CUADRADA: el radio no se aplicó)")


def prueba_conectividad_contra_geometria(pcb):
    """LA QUE IMPORTA. Cada extremo de pista cae sobre cobre de su propia red.

    No necesita conocer la respuesta: usa la conectividad que KiCad ya resolvió
    como patrón contra el cual comprobar la geometría calculada. Es la prueba
    que habría atrapado los dos errores de entrada.
    """
    print(f"\n6) conectividad contra geometría, sobre {os.path.basename(pcb)}")
    from shapely.geometry import Point
    crudo = open(pcb, encoding='utf-8').read()
    raiz = M.tokeniza(crudo)

    # ⚠️ EL PARSER TIENE QUE HABER LEÍDO LA PLACA ENTERA.
    # Un "ok" sobre cero elementos no es un ok: es una prueba que no probó nada.
    # Pasó de verdad: el tokenizador borraba desde '#' hasta el fin de línea
    # creyendo que era un comentario, se comía los paréntesis de cierre y
    # dejaba fuera 234 pistas de 234. La prueba decía "ok" sobre 0 extremos.
    for clave in ('segment', 'footprint', 'zone', 'via'):
        # con frontera de palabra: '(zone' tambien casaria con '(zone_connect',
        # y '(footprint' con '(footprints'. Contar de mas es una falsa alarma.
        en_texto = len(re.findall(r'\(' + clave + r'(?![A-Za-z0-9_])', crudo))
        leidos = len(M.hijos(raiz, clave))
        if leidos < en_texto:
            print(f"      FALLA  el parser leyó {leidos} de {en_texto} nodos '{clave}': "
                  f"la placa se truncó")
            fallos.append(f"parser incompleto en {os.path.basename(pcb)} ({clave})")
            return

    num2nom = {}
    for n in M.hijos(raiz, 'net'):
        if len(n) > 2:
            try:
                num2nom[int(n[1])] = n[2]
            except ValueError:
                pass
    geo = M.recoge(raiz, num2nom)

    malos, total = [], 0
    for seg in M.hijos(raiz, 'segment'):
        red = M.red_de(seg, num2nom)
        if red in (None, '', 'no_net'):
            continue
        capa = M.hijo(seg, 'layer')[1]
        propio = geo.get(capa, {}).get(red, [])
        if not propio:
            continue
        u = unary_union(propio)
        for extremo in ('start', 'end'):
            n = M.hijo(seg, extremo)
            p = Point(M.num(n[1]), M.num(n[2]))
            total += 1
            # el punto tiene que estar DENTRO del cobre de su propia red
            if u.distance(p) > 1e-6:
                malos.append((red, capa, p.x, p.y, u.distance(p)))

    print(f"      {total} extremos de pista revisados")
    if total == 0 and re.search(r'\(segment(?![A-Za-z0-9_])', crudo):
        print("      FALLA  la placa tiene pistas y no se revisó ni un extremo")
        fallos.append(f"revisión vacía en {os.path.basename(pcb)}")
        return
    if malos:
        for nm, capa, x, y, d in malos[:6]:
            print(f"      FALLA  red {nm} en {capa} ({x:.3f},{y:.3f}) queda a {d:.3f} mm de su propio cobre")
        print(f"      {len(malos)} extremos fuera de su red: la geometría NO coincide con la conectividad")
        fallos.append("conectividad contra geometría")
    else:
        print(f"      ok    los {total} extremos caen sobre cobre de su propia red")


def main():
    print("PRUEBA DE REGRESIÓN DE mide_separacion.py")
    prueba_sin_giro()
    prueba_giro_90()
    prueba_ovalado_alto()
    prueba_pista_con_ancho()
    prueba_se_tocan()
    prueba_roundrect_esquina()

    pcbs = sys.argv[1:]
    if not pcbs:
        raiz_repo = os.path.dirname(os.path.dirname(AQUI))
        for d, _, fs in os.walk(os.path.join(raiz_repo, 'hardware')):
            for f in fs:
                if f.endswith('.kicad_pcb'):
                    pcbs.append(os.path.join(d, f))
    for p in sorted(pcbs):
        prueba_conectividad_contra_geometria(p)

    print()
    if fallos:
        print(f"FALLARON {len(fallos)}: {', '.join(fallos)}")
        sys.exit(1)
    print("todas las pruebas pasaron.")


if __name__ == '__main__':
    main()
