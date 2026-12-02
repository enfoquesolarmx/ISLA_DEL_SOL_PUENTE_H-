#!/usr/bin/env python3
"""
Revisa que la bitácora no prometa arreglos que no existen.

POR QUÉ EXISTE, con fecha y costo
---------------------------------
El 27-nov-2026 DC-036 encontró y midió un defecto de 16 bits con precisión
--261.9 ms contra 262.144 predichos-- y escribió:

    **Arreglo:** `reloj_4us_32()`, el mismo reloj en 32 bits...

y lo marcó con palomita en el resumen.

`reloj_4us_32()` nunca se escribió. El defecto siguió vivo en producción
CINCO DÍAS, en la función que decide la transferencia, y el 1-dic volvió a
aparecer de cero en el banco. Autor y revisor lo trataron como hallazgo nuevo
porque la bitácora decía que estaba cerrado.

   Una palomita que no corresponde a código es PEOR que no tener la entrada:
   impide que alguien vaya a mirar.

QUÉ REVISA
----------
En los renglones que hablan de un arreglo, toma cada identificador citado con
la forma `nombre()` y verifica que exista en el árbol de firmware.

Probado contra la bitácora del 1-dic: caza `reloj_4us_32()` y deja pasar
`sct_atender()`. Cero falsos positivos en 39 entradas.

Uso:  python3 herramientas/revisa_bitacora.py
"""
import re, sys, glob, os

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BITACORA = os.path.join(RAIZ, 'docs', 'decisiones_criticas.md')

#  Funciones de fuera del proyecto: el estándar de C, avr-libc y el núcleo de
#  Arduino. Citarlas en un arreglo es legítimo y no prueban nada de nuestro
#  árbol, así que no se revisan.
DE_AFUERA = {
    'cli', 'sei', 'millis', 'micros', 'delay', 'delayMicroseconds',
    'analogRead', 'analogWrite', 'digitalRead', 'digitalWrite', 'pinMode',
    'memcpy_P', 'pgm_read_byte', 'pgm_read_word', 'malloc', 'free',
    'printf', 'sprintf', 'snprintf', 'abs', 'min', 'max', 'map',
}

#  Renglones que están declarando un arreglo. Se buscan a propósito en
#  español y en las formas que la bitácora usa de verdad.
HABLA_DE_ARREGLO = re.compile(
    r'\*\*Arreglo[:\*]|\barreglad[oa]|\bse corrigi|\bse implement|\bqueda arregl|\bla solución fue',
    re.IGNORECASE)

CITA_FUNCION = re.compile(r'`([a-zA-Z_][a-zA-Z0-9_]*)\s*\(\s*\)`')


def codigo_del_arbol() -> str:
    """El código donde un arreglo prometido tiene que existir.

    ⚠️ SE EXCLUYE A SÍ MISMO, y no es paranoia: la primera versión leía
    `herramientas/**/*.py`, o sea se leía a sí misma, y como el comentario de
    arriba cita `reloj_4us_32()` como ejemplo, **el revisor se daba por bueno
    solo**. Lo cazó la prueba de regresión contra la bitácora del 1-dic, que
    es justo para lo que estaba escrita.
    """
    yo = os.path.abspath(__file__)
    partes = []
    for patron in ('firmware/**/*.h', 'firmware/**/*.cpp', 'firmware/**/*.ino',
                   'herramientas/**/*.py'):
        for p in glob.glob(os.path.join(RAIZ, patron), recursive=True):
            if os.path.abspath(p) == yo:
                continue
            try:
                with open(p, encoding='utf-8', errors='replace') as f:
                    partes.append(f.read())
            except OSError:
                pass
    return '\n'.join(partes)


def main() -> int:
    if not os.path.exists(BITACORA):
        print(f'no encuentro {BITACORA}')
        return 2

    with open(BITACORA, encoding='utf-8') as f:
        texto = f.read()

    prometidas = {}
    for n, linea in enumerate(texto.split('\n'), 1):
        if HABLA_DE_ARREGLO.search(linea):
            for nombre in CITA_FUNCION.findall(linea):
                if nombre not in DE_AFUERA:
                    prometidas.setdefault(nombre, []).append(n)

    if not prometidas:
        print('La bitácora no promete ningún arreglo con nombre de función.')
        return 0

    codigo = codigo_del_arbol()
    faltan = []
    for nombre, lineas in sorted(prometidas.items()):
        existe = re.search(r'\b' + re.escape(nombre) + r'\s*\(', codigo) is not None
        marca = 'ok ' if existe else 'FALTA'
        print(f'  {marca}  {nombre}()   bitácora línea(s) {lineas}')
        if not existe:
            faltan.append((nombre, lineas))

    if faltan:
        print()
        print('=' * 72)
        print('  LA BITÁCORA PROMETE ARREGLOS QUE NO EXISTEN EN EL ÁRBOL')
        print('=' * 72)
        for nombre, lineas in faltan:
            print(f'    {nombre}()  citada en la(s) línea(s) {lineas}')
        print()
        print('  Esto fue exactamente lo que pasó con reloj_4us_32() el 27-nov-2026:')
        print('  un defecto de seguridad dado por cerrado y vivo cinco días más.')
        print()
        print('  Dos salidas honestas:')
        print('    1. escribir la función, o')
        print('    2. corregir la entrada para que diga lo que de verdad pasó')
        print('       (ver la corrección del 2-dic-2026 en DC-036 como ejemplo).')
        return 1

    print(f'\n{len(prometidas)} arreglo(s) prometido(s), todos presentes en el árbol.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
