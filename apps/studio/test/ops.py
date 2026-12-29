"""Where an Argand Stage project may hold a command of each op the scene registers, written down so that an op added to the
SDK later is noticed: studio_project_ops runs `argand-stage --check-ops`, which reads the scene's own vocabulary
(argand_scene_help), and fails until the op is added here, in its kind. The places follow from the kind, which comes from the
vocabulary (project_op_places in project.c):

Resources (12), held among the screen's own commands and a piece's parts:
    art tdf-font tdf-text outline-font outline-text palette-set paint material frame mesh image rows

Elements (69), held as a piece and among a piece's parts:
    panel label rule box button item checkbox choice cursor wait progress scrollbar color-reduction plot
    digits notification workspace window viewport editor content cell-art image-view text-effect mix-text mix-frame
    shade status-area prompt modal-stack modal-layer window-chrome particle-view particle-effect panel-mesh
    graph model-view graph-scene backdrop layer-view simulation-view
    color-picker color-field color-wheel color-track color-swatches menu tabs slider split tooltip popover accordion breadcrumb pages toasts palette-command table code markdown
    form lane-view diff-view terminal-view
    gradient-fill gradient-text glass-panel
    pins pin

Commands of the scene (31), held nowhere: a project that holds one, at any depth, is refused:
    define set bind remove-value trigger remove-trigger schedule cancel-schedule batch emit-intent
    ack-intent style-rule remove-style-rule remove focus pointer wheel key text paste time remove-resource
    reset place rows-write terminal-write look timer stop-timer hide show
"""

PLACES = {'resource': {'commands', 'parts'}, 'element': {'pieces', 'parts'}, 'command': set()}

RESOURCES = {
    'art', 'frame', 'image', 'material', 'mesh', 'outline-font', 'outline-text', 'paint', 'palette-set', 'rows',
    'tdf-font', 'tdf-text'
}

ELEMENTS = {
    'accordion', 'backdrop', 'box', 'breadcrumb', 'button', 'cell-art', 'checkbox', 'choice', 'color-field', 'color-picker',
    'code', 'color-reduction', 'color-swatches', 'color-track', 'color-wheel', 'content', 'cursor', 'diff-view',
    'digits', 'editor', 'form', 'glass-panel', 'gradient-fill', 'gradient-text', 'graph', 'graph-scene', 'image-view', 'item', 'label', 'lane-view', 'layer-view', 'markdown', 'menu', 'mix-frame', 'mix-text',
    'modal-layer', 'modal-stack', 'model-view', 'notification', 'pages', 'palette-command', 'panel', 'panel-mesh', 'particle-effect',
    'particle-view', 'pin', 'pins', 'plot', 'popover', 'progress', 'prompt', 'rule', 'scrollbar', 'shade', 'simulation-view',
    'slider', 'split', 'status-area', 'table', 'tabs', 'terminal-view', 'text-effect', 'toasts', 'tooltip', 'viewport', 'wait', 'window', 'window-chrome', 'workspace'
}

COMMANDS = {
    'ack-intent', 'batch', 'bind', 'cancel-schedule', 'define', 'emit-intent', 'focus', 'hide', 'key', 'look', 'paste',
    'place', 'pointer', 'remove', 'remove-resource', 'remove-style-rule', 'remove-trigger', 'remove-value',
    'reset', 'rows-write', 'schedule', 'set', 'show', 'stop-timer', 'style-rule', 'terminal-write', 'text', 'time', 'timer', 'trigger', 'wheel'
}
