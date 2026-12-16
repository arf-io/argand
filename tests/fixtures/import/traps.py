"""Literals a reader can get wrong, in Python."""
import json

PACK = '''{"format": "nocturne.pack.v1", "name": "mine", "version": "1.0.0",
 "title": "Mine", "components": []}'''
PLACE = '{"op":"place","pack":"mine","component":"tile","id":"tile1"}'
WHO = "first"
WHO = "second"
LIVE = '[{"op":"label","id":"clock","field":"text","source":"clock"}]'


def send(scene, who, values):
    scene.command('{"op":"label","id":"%(who)s"}' % values)
    scene.command('{"op":"label","id":"again","text":"%s"}' % WHO)
    scene.command("{\"op\":\"label\",\"id\":\"esc\",\"text\":\"\N{BULLET}\x41\101\u00e9\U0001F319\
\"}")
    scene.command(Rb'{"op":"label","id":"raw","text":"\n"}')
    scene.command(F"{{\"op\":\"label\",\"id\":\"spec\",\"text\":\"{who!r:>10}\"}}")
    scene.command('{"op":"label","id":"%s","text":"%s"}' % who)
    scene.command('{"op":"label","id":"cut","text":"' + who.upper() + '"' + "}")
    return json.dumps({"op": "label"})
