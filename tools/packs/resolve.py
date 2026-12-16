"""Pack format 2 for the tools that read pack files: each component that is made from another (its "base") worked out
into an ordinary component, by the rules the library uses (src/scene_pack.c, docs/PACKS.md). What the library refuses
these tools need not: a pack in packs/ has been registered by the library's own tests."""
import copy


def plain(value):
    return isinstance(value, dict) and "expression" not in value


def merge(base, over):
    """over on base: plain objects member by member, null taking a member away, anything else whole."""
    if not (plain(base) and plain(over)):
        return copy.deepcopy(over)
    out = {}
    for key, value in base.items():
        if key in over:
            if over[key] is not None:
                out[key] = merge(value, over[key])
        else:
            out[key] = copy.deepcopy(value)
    for key, value in over.items():
        if key not in base and value is not None:
            out[key] = copy.deepcopy(value)
    return out


def within(commands, command, part):
    """Whether the command is the part or lies inside it."""
    by_id = {c["id"]: c for c in commands}
    while command is not None:
        if command["id"] == part:
            return True
        command = by_id.get(command.get("parent"))
    return False


def resolve_component(packs, pack, component, seen=()):
    """The component of pack (a name), with every base worked out. packs: name -> pack document."""
    if "base" not in component:
        return component
    base = component["base"]
    key = (base.get("pack", pack), base["component"])
    assert key not in seen, f"made from itself: {key}"
    found = next(c for c in packs[key[0]]["components"] if c["name"] == key[1])
    b = resolve_component(packs, key[0], found, seen + ((pack, component["name"]),))
    without = component.get("without", [])
    parts = component.get("parts", {})
    out = {k: component[k] for k in ("name", "title", "description")}
    for k in ("size", "preview"):
        if k in component or k in b:
            out[k] = copy.deepcopy(component.get(k, b.get(k)))
    if "params" in component or "params" in b:
        out["params"] = merge(b.get("params", {}), component.get("params", {})) if "params" in b else copy.deepcopy(component["params"])
    if "commands" in b or "commands" in component:
        commands = []
        base_commands = b.get("commands", [])
        for c in base_commands:
            if any(within(base_commands, c, gone) for gone in without):
                continue
            if "items" in c:
                children = [x for x in base_commands if x.get("parent") == c["id"]]
                c = dict(c, items=[item for i, item in enumerate(c["items"])
                                   if i >= len(children) or not any(within(base_commands, children[i], gone) for gone in without)])
            commands.append(merge(c, parts[c["id"]]) if c["id"] in parts else copy.deepcopy(c))
        commands += copy.deepcopy(component.get("commands", []))
        out["commands"] = commands
    if "targets" in component or "targets" in b:
        out["targets"] = merge(b.get("targets", {}), component.get("targets", {})) if "targets" in b else copy.deepcopy(component["targets"])
    for k in ("hidden", "rules"):
        if k in component or k in b:
            out[k] = copy.deepcopy(component.get(k, b.get(k)))
    return out


def resolve(packs):
    """Every pack (name -> document) with its components worked out, as format 1."""
    return {name: dict(doc, format="argand.pack.v1", components=[resolve_component(packs, name, c) for c in doc["components"]])
            for name, doc in packs.items()}
