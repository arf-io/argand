"""OBJ files for the model tests, written the way real exporters write them."""
import math


def small():
    """A coloured cube: CRLF lines, a comment, a material library and groups, vertex colours in 0..1, vt and vn,
    quads with negative (relative) indices."""
    lines = ['# a cube', 'mtllib cube.mtl', 'o Cube']
    corners = [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    for x, y, z in corners:
        lines.append(f'v {x} {y} {z} {0.5 + 0.5 * x:.3f} {0.5 + 0.5 * y:.3f} {0.5 + 0.5 * z:.3f}')
    lines += ['vt 0 0', 'vt 1 0', 'vt 1 1', 'vt 0 1', 'vn 0 0 1', 'usemtl Paint', 's off']
    # Each face as absolute corner numbers 1..8, written relative to the end of the vertex list.
    for face in ((1, 2, 4, 3), (5, 7, 8, 6), (1, 5, 6, 2), (3, 4, 8, 7), (1, 3, 7, 5), (2, 6, 8, 4)):
        lines.append('f ' + ' '.join(f'{c - 9}/{k - 4}/-1' for k, c in enumerate(face)))
    return '\r\n'.join(lines) + '\r\n'


def sphere(rings=48, segments=64, offset=(250.0, -40.0, 900.0), scale=120.0):
    """A UV sphere far from the origin and large, in 0..255 vertex colours, with quads and triangles at the poles:
    rings * segments faces (3072 by default)."""
    out = ['# a generated sphere', 'g sphere']
    for i in range(rings + 1):
        theta = math.pi * i / rings
        for j in range(segments):
            phi = 2 * math.pi * j / segments
            x, y, z = math.sin(theta) * math.cos(phi), math.cos(theta), math.sin(theta) * math.sin(phi)
            out.append(f'v {offset[0] + scale * x:.5f} {offset[1] + scale * y:.5f} {offset[2] + scale * z:.5f} '
                       f'{int(128 + 120 * x)} {int(128 + 120 * y)} {int(128 + 120 * z)}')
    out.append('vn 0 1 0')
    faces = 0
    for i in range(rings):
        for j in range(segments):
            a = i * segments + j + 1
            b = i * segments + (j + 1) % segments + 1
            c = a + segments
            d = b + segments
            if i == 0:
                out.append(f'f {a}//1 {d}//1 {c}//1')
            elif i == rings - 1:
                out.append(f'f {a}//1 {b}//1 {c}//1')
            else:
                out.append(f'f {a} {b} {d} {c}')
            faces += 1
    return '\n'.join(out) + '\n', faces


BAD = {
    'broken.obj': ('v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf 1 2 9\n', 'OBJ line 5: a face names a vertex'),
    'faceless.obj': ('v 0 0 0\nv 1 0 0\nv 0 1 0\n', 'has no faces'),
    'empty.obj': ('', 'is empty'),
}
