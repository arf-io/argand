#!/usr/bin/env python3
"""tools/descriptions.py: a text goes into each language's literal and comes back the same, and a name nobody has
is refused."""
import importlib.util, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('descriptions', os.path.join(HERE, 'descriptions.py'))
d = importlib.util.module_from_spec(spec)
spec.loader.exec_module(d)
failed = 0
for text in ['plain', 'with "quotes" and it\'s', 'two\nlines', 'a back\\slash', 'É·中 and emoji 🌙', '$id and %s']:
    for quote, language in (('"', 'c'), ('"', 'js'), ("'", 'js'), ('"', 'py'), ("'", 'py')):
        back = d.decode(d.encode(text, quote), language)
        if back != text:
            failed += 1
            print('FAIL', repr(text), quote, language, repr(back))
print('C\'s \\x escapes:', d.decode('"panel \\xc2\\xb7 plot"', 'c'))
with tempfile.NamedTemporaryFile('w', suffix='.md', delete=False) as f:
    f.write('<!-- front/nothing/text -->\nno such\n')
done = subprocess.run([sys.executable, os.path.join(HERE, 'descriptions.py'), 'apply', f.name], capture_output=True, text=True)
os.remove(f.name)
if done.returncode == 0 or 'names what is not in the sources' not in done.stderr:
    failed += 1
    print('FAIL an unknown name was taken:', done.stderr)
print('descriptions: %s' % ('ok' if not failed else '%d failures' % failed))
sys.exit(failed != 0)
