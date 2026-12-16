"""Compare two cell dumps ("x y scalar fg bg" lines): print how many cells
differ and the first few, for checking a scene against its example.

usage: celldiff.py A.tsv B.tsv [LABEL]"""
import sys

a = [line.split() for line in open(sys.argv[1])]
b = [line.split() for line in open(sys.argv[2])]
differ = [(x, y) for x, y in zip(a, b) if x != y]
label = sys.argv[3] if len(sys.argv) > 3 else ''
if len(a) != len(b): print(label, 'lengths differ', len(a), len(b))
print(label, 'identical' if not differ and len(a) == len(b) else f'{len(differ)} cells differ', differ[:4])
