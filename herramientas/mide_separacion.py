#!/usr/bin/env python3
"""
Mide cobre contra cobre en un .kicad_pcb, por capa, entre dos grupos de redes.

Nace el 2026-12-02 para comprobar una cosa que el DRC de KiCad NO comprobo en el
modulo GATE_DRIVER_IRS2186: el esquematico pide 0.6 mm entre el dominio HV
(VS1, VB1, HA_OUT, el catodo de D5) y el resto, pero el proyecto tiene una sola
clase de red con 0.2 mm y ninguna regla propia. Un DRC limpio no prueba que los
0.6 mm esten.

Toma en cuenta pads (con su forma y rotacion), segmentos de pista (con su ancho),
vias (en todas las capas) y los poligonos rellenos de las zonas.

Uso:  python3 -I mide_separacion.py PLACA.kicad_pcb  RED,RED,...  [pedido_mm]
"""
import sys, re, math
from shapely.geometry import Polygon, LineString, Point
from shapely.ops import unary_union


def tokeniza(t):
    """El .kicad_pcb es s-expresion; se parsea a listas anidadas."""
    # OJO: en s-expresion de KiCad '#' NO es comentario -- aparece dentro de
    # cadenas (#PWR, #FLG, colores). Borrarlo truncaba el archivo y se perdian
    # pistas enteras sin avisar. No se filtra nada aqui.
    out, i, n = [], 0, len(t)
    pila = [out]
    while i < n:
        c = t[i]
        if c == '(':
            nuevo = []
            pila[-1].append(nuevo)
            pila.append(nuevo)
            i += 1
        elif c == ')':
            pila.pop()
            i += 1
        elif c == '"':
            j = i + 1
            buf = []
            while j < n:
                if t[j] == '\\':
                    buf.append(t[j + 1]); j += 2; continue
                if t[j] == '"':
                    break
                buf.append(t[j]); j += 1
            pila[-1].append(''.join(buf))
            i = j + 1
        elif c.isspace():
            i += 1
        else:
            j = i
            while j < n and not t[j].isspace() and t[j] not in '()"':
                j += 1
            pila[-1].append(t[i:j])
            i = j
    return out[0]


def hijo(nodo, nombre):
    for x in nodo:
        if isinstance(x, list) and x and x[0] == nombre:
            return x
    return None


def hijos(nodo, nombre):
    return [x for x in nodo if isinstance(x, list) and x and x[0] == nombre]


def num(x):
    return float(x)


def red_de(nodo, num2nom):
    """Devuelve el NOMBRE de la red de un nodo. Hay tres formatos en circulacion:

         (net 7 "VB1")   KiCad 9 (20241229): numero y nombre
         (net 2)         el mismo archivo, en pistas: solo el numero
         (net "48V")     KiCad 20260206: ya no hay tabla numerica, solo nombre

    Indexar por nombre funciona con los tres, y es lo que el usuario lee.
    """
    n = hijo(nodo, 'net')
    if n is None or len(n) < 2:
        return None
    if len(n) > 2:
        return n[2]
    try:
        return num2nom.get(int(n[1]))
    except ValueError:
        return n[1]


def gira(px, py, ang):
    """KiCad: Y hacia abajo y angulo positivo antihorario en pantalla."""
    a = math.radians(ang)
    return (px * math.cos(a) + py * math.sin(a), -px * math.sin(a) + py * math.cos(a))


def polilinea_de_arco(a, m, b, paso_grados=4.0):
    """Convierte un arco de KiCad (principio, MEDIO, fin) en una polilinea.

    KiCad no guarda centro ni radio: guarda tres puntos. El centro es el
    circuncentro de esos tres, y el MEDIO es el que decide por cual de los dos
    caminos se va del principio al fin. Sin el, un arco de 30 grados y su
    complemento de 330 serian el mismo dato.

    Se aproxima por dentro y por fuera a la vez (los vertices caen SOBRE el
    arco), asi que el error es de una flecha de paso/2: con 4 grados son
    r*(1-cos(2 grados)) = 0.0006*r mm. En una pista de 10 mm de radio, 6 um.
    Despreciable contra las separaciones que se miden aqui (decimas de mm).
    """
    (ax, ay), (mx, my), (bx, by) = a, m, b
    d = 2.0 * (ax * (my - by) + mx * (by - ay) + bx * (ay - my))
    if abs(d) < 1e-12:
        # Los tres puntos en linea: no es arco, es recta. Pasa cuando KiCad
        # guarda un arco degenerado; tratarlo como circulo daria radio infinito.
        return [a, m, b]
    a2 = ax * ax + ay * ay
    m2 = mx * mx + my * my
    b2 = bx * bx + by * by
    cx = (a2 * (my - by) + m2 * (by - ay) + b2 * (ay - my)) / d
    cy = (a2 * (bx - mx) + m2 * (ax - bx) + b2 * (mx - ax)) / d
    r = math.hypot(ax - cx, ay - cy)

    t0 = math.atan2(ay - cy, ax - cx)
    tm = math.atan2(my - cy, mx - cx)
    t1 = math.atan2(by - cy, bx - cx)
    dosPi = 2.0 * math.pi
    barrido = (t1 - t0) % dosPi          # suponiendo sentido positivo
    hasta_medio = (tm - t0) % dosPi
    if hasta_medio > barrido:            # el medio NO cae en ese camino: es el otro
        barrido -= dosPi

    n = max(2, int(math.ceil(abs(barrido) / math.radians(paso_grados))))
    pts = [(cx + r * math.cos(t0 + barrido * i / n),
            cy + r * math.sin(t0 + barrido * i / n)) for i in range(n + 1)]
    pts[0], pts[-1] = a, b               # los extremos, exactos como los dio KiCad
    return pts


def forma_pad(pad, fx, fy, fang, num2nom):
    """Devuelve (poligono, [capas de cobre], red) de un pad."""
    tipo = pad[2] if len(pad) > 2 else ''
    forma = pad[3] if len(pad) > 3 else ''
    at = hijo(pad, 'at'); sz = hijo(pad, 'size')
    if at is None or sz is None:
        return None
    px, py = num(at[1]), num(at[2])
    pang = num(at[3]) if len(at) > 3 else 0.0
    w, h = num(sz[1]), num(sz[2])
    capas = hijo(pad, 'layers')
    capas = [c for c in (capas[1:] if capas else []) if c.endswith('.Cu') or c == '*.Cu']
    if '*.Cu' in capas:
        capas = ['F.Cu', 'B.Cu']
    red = red_de(pad, num2nom)
    rx, ry = gira(px, py, fang)
    cx, cy = fx + rx, fy + ry
    tot = pang   # en KiCad el angulo del pad YA viene absoluto: no se suma el de la huella
    if forma == 'circle':
        g = Point(cx, cy).buffer(w / 2, 64)
    else:  # rect, roundrect, oval, trapezoid: se aproxima al rectangulo girado
        esq = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)]
        pts = []
        for ex, ey in esq:
            gx, gy = gira(ex, ey, tot)
            pts.append((cx + gx, cy + gy))
        g = Polygon(pts)
        if forma == 'roundrect':
            # Las esquinas van redondeadas: aproximarlas como cuadradas mete
            # cobre que no existe y reporta separaciones MENORES que las reales,
            # justo en las esquinas -- que es donde las zonas se arriman.
            rr = hijo(pad, 'roundrect_rratio')
            if rr is not None:
                r = num(rr[1]) * min(w, h)
                if r > 0:
                    g = g.buffer(-r, join_style=2).buffer(r, 32, join_style=1)
        if forma == 'oval':
            if w >= h:
                ejes = [(-(w - h) / 2, 0.0), ((w - h) / 2, 0.0)]; radio = h / 2
            else:
                ejes = [(0.0, -(h - w) / 2), (0.0, (h - w) / 2)]; radio = w / 2
            pts2 = [(cx + gira(ex, ey, tot)[0], cy + gira(ex, ey, tot)[1]) for ex, ey in ejes]
            g = LineString(pts2).buffer(radio, 32)
    return g, capas, red


def recoge(raiz, num2nom=None):
    """{capa: {red: [geometrias]}}"""
    if num2nom is None:
        num2nom = {}
        for n in hijos(raiz, 'net'):
            if len(n) > 2:
                try:
                    num2nom[int(n[1])] = n[2]
                except ValueError:
                    pass
    geo = {}

    def mete(capa, red, g):
        if g is None or g.is_empty or red in (None, '', 'no_net'):
            return
        geo.setdefault(capa, {}).setdefault(red, []).append(g)

    for fp in hijos(raiz, 'footprint'):
        at = hijo(fp, 'at')
        fx, fy = num(at[1]), num(at[2])
        fang = num(at[3]) if len(at) > 3 else 0.0
        for pad in hijos(fp, 'pad'):
            r = forma_pad(pad, fx, fy, fang, num2nom)
            if r is None:
                continue
            g, capas, red = r
            for c in capas:
                mete(c, red, g)

    for seg in hijos(raiz, 'segment'):
        a, b = hijo(seg, 'start'), hijo(seg, 'end')
        w = num(hijo(seg, 'width')[1])
        capa = hijo(seg, 'layer')[1]
        red = red_de(seg, num2nom)
        g = LineString([(num(a[1]), num(a[2])), (num(b[1]), num(b[2]))]).buffer(w / 2, 16)
        mete(capa, red, g)

    # Pistas CURVAS. KiCad NO las guarda como (segment): las guarda como (arc),
    # con principio, MEDIO y fin. Mientras esto no existio, un ruteo con curvas
    # desaparecia de la medicion sin avisar: el 2026-12-03, en la version con
    # curvas del IRS2186, la herramienta leia 83 pistas e ignoraba 31 arcos
    # -- el 27% del cobre -- y aun asi reportaba "CUMPLE 0.601 mm".
    for ar in hijos(raiz, 'arc'):
        a, m, b = hijo(ar, 'start'), hijo(ar, 'mid'), hijo(ar, 'end')
        if a is None or m is None or b is None:
            continue
        w = num(hijo(ar, 'width')[1])
        capa = hijo(ar, 'layer')[1]
        red = red_de(ar, num2nom)
        pts = polilinea_de_arco((num(a[1]), num(a[2])),
                                (num(m[1]), num(m[2])),
                                (num(b[1]), num(b[2])))
        mete(capa, red, LineString(pts).buffer(w / 2, 16))

    for via in hijos(raiz, 'via'):
        at = hijo(via, 'at'); d = num(hijo(via, 'size')[1])
        red = red_de(via, num2nom)
        g = Point(num(at[1]), num(at[2])).buffer(d / 2, 32)
        for c in (hijo(via, 'layers')[1:] if hijo(via, 'layers') else ['F.Cu', 'B.Cu']):
            mete(c, red, g)

    for z in hijos(raiz, 'zone'):
        red = red_de(z, num2nom)
        for fp_ in hijos(z, 'filled_polygon'):
            capa = hijo(fp_, 'layer')[1]
            pts = hijo(fp_, 'pts')
            coords = [(num(p[1]), num(p[2])) for p in hijos(pts, 'xy')]
            if len(coords) >= 3:
                mete(capa, red, Polygon(coords).buffer(0))
    return geo


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    pcb, grupo = sys.argv[1], [x.strip() for x in sys.argv[2].split(',') if x.strip()]
    pedido = float(sys.argv[3]) if len(sys.argv) > 3 else None

    raiz = tokeniza(open(pcb, encoding='utf-8').read())
    geo = recoge(raiz)
    todas = sorted({r for d in geo.values() for r in d})
    A = [r for r in todas if r in grupo]
    faltan = [g for g in grupo if g not in todas]
    if faltan:
        print(f"⚠️  no existen en la placa: {', '.join(faltan)}")
    B = [r for r in todas if r not in grupo]
    print(f"grupo A ({len(A)}): {', '.join(A)}")
    print(f"grupo B ({len(B)}): {', '.join(B)}\n")

    from shapely.ops import nearest_points
    peor = None
    parejas = []
    for capa in sorted(geo):
        ga = [g for r in A for g in geo[capa].get(r, [])]
        gb = [g for r in B for g in geo[capa].get(r, [])]
        if not ga or not gb:
            print(f"   {capa:8s} sin pareja en esta capa")
            continue
        ua, ub = unary_union(ga), unary_union(gb)
        d = ua.distance(ub)
        pa, _ = nearest_points(ua, ub)
        print(f"   {capa:8s} minimo cobre-cobre = {d:.3f} mm  en ({pa.x:.2f}, {pa.y:.2f})")
        if peor is None or d < peor[1]:
            peor = (capa, d)
        for ra in A:
            for rb in B:
                xa = [g for g in geo[capa].get(ra, [])]
                xb = [g for g in geo[capa].get(rb, [])]
                if xa and xb:
                    u1, u2 = unary_union(xa), unary_union(xb)
                    p1, _ = nearest_points(u1, u2)
                    parejas.append((u1.distance(u2), capa, ra, rb, p1.x, p1.y))

    if parejas:
        parejas.sort()
        print("\n   las parejas mas justas:")
        for d, capa, ra, rb, x, y in parejas[:6]:
            m = "   <- por debajo de lo pedido" if pedido is not None and d < pedido - 1e-9 else ""
            print(f"      {d:6.3f} mm  {capa:6s}  {ra:14s} <-> {rb:14s}  ({x:6.2f},{y:6.2f}){m}")

    if peor:
        print(f"\n   PEOR DE LA PLACA: {peor[1]:.3f} mm  (capa {peor[0]})")
        if pedido is not None:
            ok = peor[1] >= pedido - 1e-9
            print(f"   pedido: {pedido} mm   ->  {'CUMPLE' if ok else '⚠️  NO CUMPLE'}")
            sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
