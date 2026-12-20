"""Where an Argand Stage project may hold a command of each op the scene registers, written down so that an op added to the
SDK later is noticed: studio_project_ops runs `argand-stage --check-ops`, which reads the scene's own vocabulary
(argand_scene_help), and fails until the op is added here, in its kind. The places follow from the kind, which comes from the
vocabulary (project_op_places in project.c):

Resources (11), held among the screen's own commands and a piece's parts:
    art tdf-font tdf-text outline-font outline-text palette-set paint material frame mesh image

Elements (56), held as a piece and among a piece's parts:
    panel label rule box button item checkbox choice cursor wait progress scrollbar color-reduction plot
    digits notification workspace window viewport editor content cell-art text-effect mix-text mix-frame
    shade status-area prompt modal-stack modal-layer window-chrome particle-view particle-effect panel-mesh
    graph model-view graph-scene backdrop layer-view simulation-view
    color-picker color-field color-wheel color-track color-swatches menu tabs slider split tooltip popover accordion breadcrumb pages toasts palette-command

Commands of the scene (24), held nowhere: a project that holds one, at any depth, is refused:
    define set bind remove-value trigger remove-trigger schedule cancel-schedule batch emit-intent
    ack-intent style-rule remove-style-rule remove focus pointer wheel key text paste time remove-resource
    reset place
"""

PLACES = {'resource': {'commands', 'parts'}, 'element': {'pieces', 'parts'}, 'command': set()}

RESOURCES = {
    'art', 'frame', 'image', 'material', 'mesh', 'outline-font', 'outline-text', 'paint', 'palette-set',
    'tdf-font', 'tdf-text'
}

ELEMENTS = {
    'accordion', 'backdrop', 'box', 'breadcrumb', 'button', 'cell-art', 'checkbox', 'choice', 'color-field', 'color-picker',
    'color-reduction', 'color-swatches', 'color-track', 'color-wheel', 'content', 'cursor',
    'digits', 'editor', 'graph', 'graph-scene', 'item', 'label', 'layer-view', 'menu', 'mix-frame', 'mix-text',
    'modal-layer', 'modal-stack', 'model-view', 'notification', 'pages', 'palette-command', 'panel', 'panel-mesh', 'particle-effect',
    'particle-view', 'plot', 'popover', 'progress', 'prompt', 'rule', 'scrollbar', 'shade', 'simulation-view',
    'slider', 'split', 'status-area', 'tabs', 'text-effect', 'toasts', 'tooltip', 'viewport', 'wait', 'window', 'window-chrome', 'workspace'
}

COMMANDS = {
    'ack-intent', 'batch', 'bind', 'cancel-schedule', 'define', 'emit-intent', 'focus', 'key', 'look', 'paste',
    'place', 'pointer', 'remove', 'remove-resource', 'remove-style-rule', 'remove-trigger', 'remove-value',
    'reset', 'schedule', 'set', 'style-rule', 'text', 'time', 'trigger', 'wheel'
}
