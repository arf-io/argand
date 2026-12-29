//! The JSON scene layer: a retained scene driven by JSON commands, with ops
//! and named callbacks implemented in Rust.
//!
//! Every [`Scene::command`] is one transaction: on any failure nothing
//! observable changes and [`Scene::error`] explains why. See `docs/SCENE.md`
//! for the vocabulary, clock and rollback contracts.

use crate::component::{callback, CallbackFailure, CallbackFailures, CallbackPhase};
use crate::hook::{HookState, PaintHookMembers};
use crate::plot::{
    digits_ink_instance, digits_ink_template, native_digits_ink, DigitsInkFn, DigitsState,
};
use crate::scene_function::{FnState, FunctionKind, SceneFunction};
use crate::{
    bytes, ensure_abi, native_error, raw, status, view_str, DispatchPolicy, Frame, Input,
    LabelStyle, MountOptions, NativeError, PaintHook, Rgba, Size, TerminalColors,
};
use std::cell::RefCell;
use std::collections::HashMap;
use std::ffi::{c_void, CStr, CString};
use std::fmt;
use std::marker::PhantomData;
use std::ptr::{self, NonNull};
use std::rc::Rc;

pub use raw::{ArgandNodeId as RawNodeId, ArgandPackLimits as PackLimits, ArgandSceneOptions as SceneOptions};

/// A scene command that failed: the native status, the scene's own
/// "where: why" message and any Rust callback failures.
#[derive(Debug)]
pub struct SceneError {
    pub native: Option<NativeError>,
    /// "where: why" for the failure, such as `$[2].fill: expected a color`.
    pub message: String,
    pub callbacks: Vec<CallbackFailure>,
}

impl fmt::Display for SceneError {
    fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
        match (self.native, self.message.is_empty()) {
            (Some(error), true) => write!(out, "{error}"),
            (Some(error), false) => write!(out, "{error}: {}", self.message),
            (None, _) => write!(out, "{} scene callback failure(s)", self.callbacks.len()),
        }
    }
}

impl std::error::Error for SceneError {}

/// One field of an op's vocabulary: its name, type, flags and limits.
#[derive(Clone, Debug)]
pub struct SceneField {
    pub name: String,
    /// `raw::ARGAND_SCENE_NUMBER` and the rest of `ArgandSceneType`.
    pub kind: raw::ArgandSceneType,
    /// `raw::ARGAND_SCENE_REQUIRED | ARGAND_SCENE_LIST | ARGAND_SCENE_DYNAMIC | ...`.
    pub flags: u32,
    pub minimum: f64,
    pub maximum: f64,
    /// Space-separated names of a choice, or the ops of a resource.
    pub choices: Option<String>,
    /// JSON text used when the field is absent.
    pub fallback: Option<String>,
    pub help: Option<String>,
    /// Members of an object, map or tuple.
    pub fields: Vec<SceneField>,
    pub min_items: usize,
    /// Zero selects 4096.
    pub max_items: usize,
    /// Element fields: a change writes this node property instead of realizing.
    pub property: u32,
}

impl SceneField {
    pub fn new(name: &str, kind: raw::ArgandSceneType) -> Self {
        Self {
            name: name.to_owned(),
            kind,
            flags: 0,
            minimum: 0.,
            maximum: 0.,
            choices: None,
            fallback: None,
            help: None,
            fields: Vec::new(),
            min_items: 0,
            max_items: 0,
            property: 0,
        }
    }

    pub fn flags(mut self, flags: u32) -> Self {
        self.flags |= flags;
        self
    }

    pub fn required(self) -> Self {
        self.flags(raw::ARGAND_SCENE_REQUIRED)
    }

    pub fn dynamic(self) -> Self {
        self.flags(raw::ARGAND_SCENE_DYNAMIC)
    }

    pub fn range(mut self, minimum: f64, maximum: f64) -> Self {
        self.flags |= raw::ARGAND_SCENE_BOUNDED;
        self.minimum = minimum;
        self.maximum = maximum;
        self
    }

    pub fn choices(mut self, choices: &str) -> Self {
        self.choices = Some(choices.to_owned());
        self
    }

    pub fn fallback(mut self, json: &str) -> Self {
        self.fallback = Some(json.to_owned());
        self
    }

    pub fn help(mut self, help: &str) -> Self {
        self.help = Some(help.to_owned());
        self
    }

    pub fn fields(mut self, fields: Vec<SceneField>) -> Self {
        self.fields = fields;
        self
    }
}

/// The native field table of one op and the strings it points at.
struct FieldTable {
    native: Vec<raw::ArgandSceneField>,
    _strings: Vec<CString>,
    _children: Vec<FieldTable>,
}

fn c_string(text: &str) -> Result<CString, NativeError> {
    CString::new(text).map_err(|_| native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))
}

fn field_table(fields: &[SceneField]) -> Result<FieldTable, NativeError> {
    let mut table = FieldTable {
        native: Vec::with_capacity(fields.len()),
        _strings: Vec::new(),
        _children: Vec::with_capacity(fields.len()),
    };
    for field in fields {
        let mut text =
            |value: &Option<String>| -> Result<*const std::os::raw::c_char, NativeError> {
                match value {
                    Some(value) => {
                        let value = c_string(value)?;
                        let pointer = value.as_ptr();
                        table._strings.push(value);
                        Ok(pointer)
                    }
                    None => Ok(ptr::null()),
                }
            };
        let choices = text(&field.choices)?;
        let fallback = text(&field.fallback)?;
        let help = text(&field.help)?;
        let name = c_string(&field.name)?;
        let name_pointer = name.as_ptr();
        table._strings.push(name);
        let children = field_table(&field.fields)?;
        table.native.push(raw::ArgandSceneField {
            name: name_pointer,
            type_: field.kind,
            flags: field.flags,
            minimum: field.minimum,
            maximum: field.maximum,
            choices,
            fallback,
            help,
            fields: children.native.as_ptr(),
            field_count: children.native.len(),
            min_items: field.min_items,
            max_items: field.max_items,
            property: field.property,
        });
        table._children.push(children);
    }
    Ok(table)
}

/// One validated argument of a command or element: a view of one value.
/// Absent values read as zero, false, empty or the stock glyph, after the
/// field's fallback.
#[derive(Clone, Copy)]
pub struct SceneArg<'a> {
    native: raw::ArgandSceneArg,
    lifetime: PhantomData<&'a ()>,
}

impl<'a> SceneArg<'a> {
    pub fn is_present(&self) -> bool {
        unsafe { raw::argand_scene_present(self.native) }
    }

    /// A member of an object argument.
    pub fn member(&self, name: &str) -> SceneArg<'a> {
        let name = CString::new(name).unwrap_or_default();
        Self::wrap(unsafe { raw::argand_scene_member(self.native, name.as_ptr()) })
    }

    /// The number of items of a list or the positions of a tuple.
    pub fn len(&self) -> usize {
        unsafe { raw::argand_scene_items(self.native) }
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn item(&self, index: usize) -> SceneArg<'a> {
        Self::wrap(unsafe { raw::argand_scene_item(self.native, index) })
    }

    pub fn number(&self) -> f64 {
        unsafe { raw::argand_scene_number(self.native) }
    }

    pub fn integer(&self) -> i64 {
        unsafe { raw::argand_scene_integer(self.native) }
    }

    pub fn boolean(&self) -> bool {
        unsafe { raw::argand_scene_bool(self.native) }
    }

    /// Decoded text; it stays valid for the callback.
    pub fn text(&self) -> &'a str {
        unsafe { view_str(raw::argand_scene_text(self.native)) }
    }

    /// The index of a choice value in its choices.
    pub fn choice(&self) -> usize {
        unsafe { raw::argand_scene_choice(self.native) }
    }

    pub fn color(&self) -> Rgba {
        unsafe { raw::argand_scene_color(self.native) }
    }

    pub fn glyph(&self) -> crate::Glyph {
        unsafe { raw::argand_scene_glyph(self.native) }
    }

    fn wrap(native: raw::ArgandSceneArg) -> Self {
        Self {
            native,
            lifetime: PhantomData,
        }
    }
}

/// The validated arguments of one op invocation.
pub struct SceneArgs<'a> {
    native: *const raw::ArgandSceneArgs,
    lifetime: PhantomData<&'a raw::ArgandSceneArgs>,
}

impl<'a> SceneArgs<'a> {
    /// One argument by field name.
    pub fn get(&self, name: &str) -> SceneArg<'a> {
        let name = CString::new(name).unwrap_or_default();
        SceneArg::wrap(unsafe { raw::argand_scene_get(self.native, name.as_ptr()) })
    }
}

/// The context of one op invocation, valid for the callback.
pub struct SceneContext<'a> {
    native: *mut raw::ArgandSceneContext,
    lifetime: PhantomData<&'a mut raw::ArgandSceneContext>,
}

impl SceneContext<'_> {
    /// Record why the op failed, at a field (or `None` for the op), and return
    /// the status to fail with.
    pub fn fail(&mut self, at: Option<&str>, message: &str) -> NativeError {
        let at = at.map(|at| CString::new(at).unwrap_or_default());
        let message = CString::new(message).unwrap_or_default();
        let code = unsafe {
            raw::argand_scene_context_fail(
                self.native,
                at.as_ref().map_or(ptr::null(), |at| at.as_ptr()),
                message.as_ptr(),
            )
        };
        native_error(code)
    }

    /// The scene time of the transaction, in microseconds.
    pub fn time(&self) -> u64 {
        unsafe { raw::argand_scene_context_time(self.native) }
    }

    /// Run another command inside this transaction, so an op can be defined
    /// in terms of other ops.
    pub fn command(&mut self, json: &str) -> Result<(), NativeError> {
        status(unsafe { raw::argand_scene_context_command(self.native, bytes(json)) })
    }

    /// Element ops: the element's id.
    pub fn element(&self) -> &str {
        let id = unsafe { raw::argand_scene_context_element(self.native) };
        if id.is_null() {
            ""
        } else {
            unsafe { CStr::from_ptr(id) }.to_str().unwrap_or("")
        }
    }

    /// Element ops: the node of the parent element, or a zero id for the root.
    pub fn parent(&self) -> RawNodeId {
        unsafe { raw::argand_scene_context_parent(self.native) }
    }

    /// Element ops: the node realized before, or a zero id the first time.
    pub fn node(&self) -> RawNodeId {
        unsafe { raw::argand_scene_context_node(self.native) }
    }

    /// Report the element's node after mounting or replacing it.
    pub fn bind(&mut self, node: RawNodeId) -> Result<(), NativeError> {
        status(unsafe { raw::argand_scene_context_bind(self.native, node) })
    }

    pub fn mount_options(&self) -> MountOptions {
        unsafe { raw::argand_scene_context_mount(self.native) }
    }

    /// The node of any element of the trial model by id.
    pub fn lookup(&self, id: &str) -> Result<RawNodeId, NativeError> {
        let id = c_string(id)?;
        let mut out = RawNodeId::default();
        status(unsafe { raw::argand_scene_context_lookup(self.native, id.as_ptr(), &mut out) })?;
        Ok(out)
    }

    /// Element ops: the scene time of the last command that changed this
    /// element's fields.
    pub fn authored_time(&self) -> u64 {
        unsafe { raw::argand_scene_context_authored_time(self.native) }
    }

    /// The number of elements of the trial model, in creation order.
    pub fn element_count(&self) -> usize {
        unsafe { raw::argand_scene_context_element_count(self.native) }
    }

    /// The id and op name of the element at a creation-order index.
    pub fn element_at(&self, index: usize) -> Option<(String, String)> {
        let mut op = ptr::null();
        let id = unsafe { raw::argand_scene_context_element_at(self.native, index, &mut op) };
        if id.is_null() {
            return None;
        }
        let text = |pointer: *const std::os::raw::c_char| {
            if pointer.is_null() {
                String::new()
            } else {
                unsafe { CStr::from_ptr(pointer) }
                    .to_str()
                    .unwrap_or("")
                    .to_owned()
            }
        };
        Some((text(id), text(op)))
    }

    /// An element's authored fields as JSON (the members of every command for
    /// it merged in order, before expressions and fallbacks resolve), and its op.
    pub fn authored(&self, id: &str) -> Result<(String, String), NativeError> {
        let id = c_string(id)?;
        let mut json = ptr::null();
        let mut op = ptr::null();
        status(unsafe {
            raw::argand_scene_context_authored(self.native, id.as_ptr(), &mut json, &mut op)
        })?;
        let text = unsafe { view_str(raw::argand_json_span(json, 0)) }.to_owned();
        let op = if op.is_null() {
            String::new()
        } else {
            unsafe { CStr::from_ptr(op) }
                .to_str()
                .unwrap_or("")
                .to_owned()
        };
        Ok((text, op))
    }

    /// Raise the event `/element/<id>/<what>` with a value and an optional JSON
    /// payload, delivered to event rules in the same transaction.
    pub fn emit(&mut self, what: &str, value: f64, payload: &str) -> Result<(), NativeError> {
        let what = c_string(what)?;
        status(unsafe {
            raw::argand_scene_context_emit(self.native, what.as_ptr(), value, bytes(payload))
        })
    }

    /// The scene's tree, for native calls on the nodes the op realizes. Using
    /// it needs `unsafe` and the C contracts.
    pub fn tree_ptr(&mut self) -> *mut raw::ArgandTree {
        unsafe { raw::argand_scene_context_tree(self.native) }
    }

    /// Element ops: realize this element as a stock label, mounting it the
    /// first time and updating the node afterwards, and bind it.
    pub fn realize_label(&mut self, text: &str, style: LabelStyle) -> Result<(), NativeError> {
        let options = raw::ArgandLabelOptions {
            text: bytes(text),
            style,
            link: bytes(""),
            letters: 0,
            keys: false,
        };
        let tree = self.tree_ptr();
        let node = self.node();
        if !node.tree.is_null() {
            return status(unsafe { raw::argand_label_set(tree, node, &options) });
        }
        let mut out = RawNodeId::default();
        status(unsafe {
            raw::argand_label_mount(
                tree,
                self.parent(),
                self.mount_options(),
                &options,
                &mut out,
            )
        })?;
        self.bind(out)
    }
}

/// Realizes or runs one op invocation.
pub type SceneApplyFn = dyn FnMut(&mut SceneContext<'_>, &SceneArgs<'_>) -> Result<(), NativeError>;

/// A host-defined op: a command, an element or a resource.
pub struct SceneOp {
    pub name: String,
    pub help: String,
    /// `raw::ARGAND_SCENE_OP_COMMAND`, `ARGAND_SCENE_OP_ELEMENT` or `ARGAND_SCENE_OP_RESOURCE`.
    pub kind: raw::ArgandSceneOpKind,
    pub fields: Vec<SceneField>,
    /// `raw::ARGAND_SCENE_OP_TOP_LEVEL` and friends.
    pub flags: u32,
    /// Space-separated public C functions the op drives, listed in help.
    pub realizes: String,
    apply: Box<SceneApplyFn>,
    check: Option<Box<SceneApplyFn>>,
}

impl SceneOp {
    pub fn new(
        name: &str,
        kind: raw::ArgandSceneOpKind,
        fields: Vec<SceneField>,
        apply: impl FnMut(&mut SceneContext<'_>, &SceneArgs<'_>) -> Result<(), NativeError> + 'static,
    ) -> Self {
        Self {
            name: name.to_owned(),
            help: String::new(),
            kind,
            fields,
            flags: 0,
            realizes: String::new(),
            apply: Box::new(apply),
            check: None,
        }
    }

    pub fn help(mut self, help: &str) -> Self {
        self.help = help.to_owned();
        self
    }

    /// Cross-field validation after the field table.
    pub fn check(
        mut self,
        check: impl FnMut(&mut SceneContext<'_>, &SceneArgs<'_>) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.check = Some(Box::new(check));
        self
    }
}

/// What a registered op keeps: its closures, strings and field table.
struct OpState {
    apply: Box<SceneApplyFn>,
    check: Option<Box<SceneApplyFn>>,
    failures: CallbackFailures,
}

struct OpStorage {
    _state: Box<OpState>,
    _fields: FieldTable,
    _strings: [CString; 3],
}

fn apply_with(
    user: *mut c_void,
    context: *mut raw::ArgandSceneContext,
    args: *const raw::ArgandSceneArgs,
    check: bool,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<OpState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Scene, || {
        let mut context = SceneContext {
            native: context,
            lifetime: PhantomData,
        };
        let args = SceneArgs {
            native: args,
            lifetime: PhantomData,
        };
        let op = if check {
            state.check.as_mut()
        } else {
            Some(&mut state.apply)
        };
        match op {
            Some(op) => op(&mut context, &args),
            None => Ok(()),
        }
    })
}

unsafe extern "C" fn op_apply(
    context: *mut raw::ArgandSceneContext,
    args: *const raw::ArgandSceneArgs,
    user: *mut c_void,
) -> raw::ArgandResult {
    apply_with(user, context, args, false)
}

unsafe extern "C" fn op_check(
    context: *mut raw::ArgandSceneContext,
    args: *const raw::ArgandSceneArgs,
    user: *mut c_void,
) -> raw::ArgandResult {
    apply_with(user, context, args, true)
}

/// A named callback documents can refer to while staying pure data.
pub enum SceneCallbackKind {
    /// A whole paint hook; elements name it in `paintHook`.
    PaintHook(PaintHook),
    /// A segment ink for the digits face.
    DigitsInk {
        repaint_us: u64,
        ink: Box<DigitsInkFn>,
    },
    /// A function a document's ops interpret by its signature.
    Function(SceneFunction),
    /// A callback that makes a fresh instance for each element that names it,
    /// from the JSON `params` the document gives (`None` when absent).
    Factory(Factory),
}

/// What a factory makes. The registration declares the shape, and every
/// instance must have it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FactoryShape {
    /// Paint hooks with exactly these members and flags.
    PaintHook(PaintHookMembers),
    /// Digits inks repainting on this cadence.
    DigitsInk { repaint_us: u64 },
    /// Functions of one signature.
    Function(FunctionKind),
}

/// One instance a factory made.
pub enum Instance {
    PaintHook(crate::PaintHook),
    DigitsInk(Box<DigitsInkFn>),
    Function(SceneFunction),
}

/// Makes an instance from the parameters of one element's callback field.
pub type MakeFn = dyn FnMut(Option<&str>) -> Result<Instance, NativeError>;

/// Builds one callback instance at each realization of an authored element.
pub struct Factory {
    pub shape: FactoryShape,
    make: Box<MakeFn>,
}

impl Factory {
    /// Declare the shape and a closure that receives the raw JSON parameters.
    pub fn new(
        shape: FactoryShape,
        make: impl FnMut(Option<&str>) -> Result<Instance, NativeError> + 'static,
    ) -> Self {
        Self {
            shape,
            make: Box::new(make),
        }
    }
}

/// What a registered factory keeps: its closure and the shape it makes.
struct FactoryState {
    shape: FactoryShape,
    make: Box<MakeFn>,
    failures: CallbackFailures,
}

unsafe extern "C" fn make_trampoline(
    user: *mut c_void,
    _element: *const raw::ArgandSceneArgs,
    params: *const raw::ArgandJson,
    params_index: u32,
    instance: *mut *mut c_void,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<FactoryState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Scene, || {
        let text = (!params.is_null())
            .then(|| unsafe { view_str(raw::argand_json_span(params, params_index)) });
        let made = (state.make)(text)?;
        let invalid = || native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT);
        let pointer: *mut c_void = match (&state.shape, made) {
            (FactoryShape::PaintHook(members), Instance::PaintHook(hook)) => {
                if hook.members() != *members {
                    return Err(invalid());
                }
                Box::into_raw(HookState::new(hook, failures.clone())).cast()
            }
            (FactoryShape::DigitsInk { .. }, Instance::DigitsInk(ink)) => {
                Box::into_raw(digits_ink_instance(ink, failures.clone())).cast()
            }
            (FactoryShape::Function(kind), Instance::Function(function)) => {
                if function.kind() != *kind {
                    return Err(invalid());
                }
                Box::into_raw(FnState::new(function, failures.clone())).cast()
            }
            _ => return Err(invalid()),
        };
        unsafe { *instance = pointer };
        Ok(())
    })
}

unsafe extern "C" fn release_trampoline(user: *mut c_void, instance: *mut c_void) {
    let state = unsafe { &*user.cast::<FactoryState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Scene, || {
        unsafe {
            match state.shape {
                FactoryShape::PaintHook(_) => drop(Box::from_raw(instance.cast::<HookState>())),
                FactoryShape::DigitsInk { .. } => {
                    drop(Box::from_raw(instance.cast::<DigitsState>()))
                }
                FactoryShape::Function(_) => drop(Box::from_raw(instance.cast::<FnState>())),
            }
        }
        Ok(())
    });
}

pub struct SceneCallback {
    pub name: String,
    pub help: String,
    pub kind: SceneCallbackKind,
}

impl SceneCallback {
    pub fn paint_hook(name: &str, hook: PaintHook) -> Self {
        Self {
            name: name.to_owned(),
            help: String::new(),
            kind: SceneCallbackKind::PaintHook(hook),
        }
    }

    pub fn digits_ink(
        name: &str,
        repaint_us: u64,
        ink: impl FnMut(raw::ArgandDigitsSegment, Rgba) -> Result<Rgba, NativeError> + 'static,
    ) -> Self {
        Self {
            name: name.to_owned(),
            help: String::new(),
            kind: SceneCallbackKind::DigitsInk {
                repaint_us,
                ink: Box::new(ink),
            },
        }
    }

    /// A named function of one signature.
    pub fn function(name: &str, function: SceneFunction) -> Self {
        Self {
            name: name.to_owned(),
            help: String::new(),
            kind: SceneCallbackKind::Function(function),
        }
    }

    /// A callback that makes an instance per element, from its parameters.
    pub fn factory(name: &str, factory: Factory) -> Self {
        Self {
            name: name.to_owned(),
            help: String::new(),
            kind: SceneCallbackKind::Factory(factory),
        }
    }

    pub fn help(mut self, help: &str) -> Self {
        self.help = help.to_owned();
        self
    }
}

struct CallbackStorage {
    _state: Box<dyn std::any::Any>,
    _strings: [CString; 2],
    _signature: Option<CString>,
}

/// An owned retained scene. It owns its tree, value store, triggers,
/// scheduled commands, delivered events and elements.
pub struct Scene {
    native: Option<NonNull<raw::ArgandScene>>,
    failures: CallbackFailures,
    // The native scene borrows this state; it is released after destruction.
    ops: HashMap<String, OpStorage>,
    // Mounted nodes can retain callback user pointers after a registration
    // changes. Native scene teardown ends all those borrows.
    callbacks: Vec<CallbackStorage>,
    // What draws its shaders and models ends after the programs the scene has in it.
    #[cfg(feature = "gpu")]
    painter: Option<crate::Gpu>,
}

impl Scene {
    /// A scene with stock limits (120 value steps per second, 64 values, 32
    /// triggers, 4096 elements, ...). Zero members of `options` select stock.
    pub fn new(options: SceneOptions) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_scene_create(ptr::null(), &options, &mut handle) })?;
        Ok(Self {
            native: Some(
                NonNull::new(handle).expect("successful scene creation returned no handle"),
            ),
            failures: Rc::new(RefCell::new(Vec::new())),
            ops: HashMap::new(),
            callbacks: Vec::new(),
            #[cfg(feature = "gpu")]
            painter: None,
        })
    }

    /// Draw every picture of the scene in one `raw::ARGAND_GLYPHS_*` style.
    /// `ARGAND_GLYPHS_SHAPES` has its models drawn by the graphics processor it
    /// was given, and `ARGAND_GLYPHS_AS_DRAWN` leaves each its own sampling. A
    /// restore keeps it.
    pub fn set_glyph_style(&mut self, style: raw::ArgandGlyphStyle) -> Result<(), SceneError> {
        let result =
            unsafe { raw::argand_tree_set_glyph_style(raw::argand_scene_tree(self.raw()), style) };
        self.finish(result)
    }

    pub fn glyph_style(&self) -> raw::ArgandGlyphStyle {
        unsafe { raw::argand_tree_glyph_style(raw::argand_scene_tree(self.raw())) }
    }

    /// Say how many pixels a cell has where the scene is shown, so that its
    /// pictures keep their shape. Zero is unknown, which counts as eight by
    /// sixteen.
    pub fn set_cell_pixels(&mut self, cell: Size) -> Result<(), SceneError> {
        let result =
            unsafe { raw::argand_tree_set_cell_pixels(raw::argand_scene_tree(self.raw()), cell) };
        self.finish(result)
    }

    /// Say what the terminal shows, as [`crate::Tree::set_terminal_colors`]
    /// does.
    pub fn set_terminal_colors(&mut self, colors: &TerminalColors) -> Result<(), SceneError> {
        let result = unsafe {
            raw::argand_tree_set_terminal_colors(
                raw::argand_scene_tree(self.raw()),
                &colors.native(),
            )
        };
        self.finish(result)
    }

    /// Draw the scene's shaders and 3D models with a graphics processor, or
    /// with `None`: then a shader shows what its element names beside it, and
    /// a model is drawn by the processor. `restore` and a reset keep it.
    #[cfg(feature = "gpu")]
    pub fn set_shader_painter(&mut self, gpu: Option<&crate::Gpu>) -> Result<(), NativeError> {
        let painter = gpu.map(crate::Gpu::painter);
        let given = painter
            .as_ref()
            .map_or(ptr::null(), |value| value as *const _);
        status(unsafe { raw::argand_scene_set_shader_painter(self.raw(), given) })?;
        self.painter = gpu.cloned();
        Ok(())
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandScene {
        self.native.expect("live scene").as_ptr()
    }

    /// Register the value layer and every stock component's element op.
    pub fn register_stock(&mut self) -> Result<(), NativeError> {
        status(unsafe { raw::argand_scene_register_stock(self.raw()) })
    }

    /// Register the graph view element op. Needs the `graph` feature.
    #[cfg(feature = "graph")]
    pub fn register_graph(&mut self) -> Result<(), NativeError> {
        status(unsafe { raw::argand_scene_register_graph(self.raw()) })
    }

    /// Register the spatial vocabulary: meshes, model view, 3D graph, backdrops,
    /// camera poses and the layer view. Needs the `spatial` feature.
    #[cfg(feature = "spatial")]
    pub fn register_spatial(&mut self) -> Result<(), NativeError> {
        status(unsafe { raw::argand_scene_register_spatial(self.raw()) })
    }

    /// Register the simulation view element op. Needs the `simulation` feature.
    #[cfg(feature = "simulation")]
    pub fn register_simulation(&mut self) -> Result<(), NativeError> {
        status(unsafe { raw::argand_scene_register_simulation(self.raw()) })
    }

    pub(crate) fn finish(&mut self, result: raw::ArgandResult) -> Result<(), SceneError> {
        let callbacks = std::mem::take(&mut *self.failures.borrow_mut());
        let native = status(result).err();
        if native.is_none() && callbacks.is_empty() {
            return Ok(());
        }
        Err(SceneError {
            native,
            message: self.error().to_owned(),
            callbacks,
        })
    }

    /// Run one command object, or an array of them, as one transaction.
    pub fn command(&mut self, json: &str) -> Result<(), SceneError> {
        let result = unsafe { raw::argand_scene_command(self.raw(), bytes(json)) };
        self.finish(result)
    }

    /// "where: why" for the last failure, or "" after a success.
    pub fn error(&self) -> &str {
        let message = unsafe { raw::argand_scene_error(self.raw()) };
        if message.is_null() {
            ""
        } else {
            unsafe { CStr::from_ptr(message) }.to_str().unwrap_or("")
        }
    }

    /// Run value steps up to `now` (scheduled commands, then triggers), then
    /// tick the tree. Time is monotonic; a failure rolls the advance back.
    pub fn advance(&mut self, now: u64, motion: raw::ArgandMotionPolicy) -> Result<(), SceneError> {
        let result = unsafe { raw::argand_scene_advance(self.raw(), now, motion) };
        self.finish(result)
    }

    pub fn time(&self) -> u64 {
        unsafe { raw::argand_scene_time(self.raw()) }
    }

    /// When the scene has to be advanced and rendered next: when something in
    /// it moves, or a scheduled command falls due. `None`: not until a command
    /// or an input comes.
    pub fn next_update(&self) -> Option<u64> {
        let deadline = unsafe { raw::argand_scene_next_update(self.raw()) };
        deadline.scheduled.then_some(deadline.at)
    }

    /// [`Tree::pending`](crate::Tree::pending) for a scene.
    pub fn pending(&self) -> raw::ArgandInvalidation {
        unsafe { raw::argand_tree_pending(self.tree()) }
    }

    /// The frame rendered last. `None` before the first.
    pub fn frame(&self) -> Option<Frame<'_>> {
        let frame = unsafe { raw::argand_tree_frame(self.tree()) };
        (!frame.is_null()).then(|| unsafe { Frame::from_raw(frame) })
    }

    /// [`Tree::damage`](crate::Tree::damage) for a scene.
    pub fn damage(&self) -> Result<crate::Damage, NativeError> {
        unsafe { crate::damage::read(self.tree()) }
    }

    /// [`Tree::takes_text`](crate::Tree::takes_text) for a scene.
    pub fn takes_text(&mut self) -> Result<bool, SceneError> {
        let takes = unsafe { raw::argand_tree_takes_text(self.tree()) };
        self.finish(raw::ARGAND_RESULT_OK).map(|()| takes)
    }

    /// [`Tree::set_focus_options`](crate::Tree::set_focus_options) for a scene.
    pub fn set_focus_options(&mut self, options: &crate::FocusOptions) -> Result<(), SceneError> {
        let native = options.native();
        let result = unsafe { raw::argand_tree_set_focus_options(self.tree(), &native) };
        self.finish(result)
    }

    /// [`Tree::focus_options`](crate::Tree::focus_options) for a scene.
    pub fn focus_options(&self) -> crate::FocusOptions {
        unsafe { raw::argand_tree_focus_options(self.tree()) }.into()
    }

    /// [`Tree::focus_by_key`](crate::Tree::focus_by_key) for a scene.
    pub fn focus_by_key(&self) -> bool {
        unsafe { raw::argand_tree_focus_by_key(self.tree()) }
    }

    /// [`Tree::tab_leaves`](crate::Tree::tab_leaves) for a scene.
    pub fn tab_leaves(&mut self, reverse: bool) -> Result<bool, SceneError> {
        let leaves = unsafe { raw::argand_tree_tab_leaves(self.tree(), reverse) };
        self.finish(raw::ARGAND_RESULT_OK).map(|()| leaves)
    }

    /// [`Tree::focus_outside`](crate::Tree::focus_outside) for a scene.
    pub fn focus_outside(&mut self) -> Result<(), SceneError> {
        let result = unsafe { raw::argand_tree_focus_outside(self.tree()) };
        self.finish(result)
    }

    fn tree(&self) -> *mut raw::ArgandTree {
        unsafe { raw::argand_scene_tree(self.raw()) }
    }

    /// Publish the tree at `size`. The frame borrows from the scene.
    pub fn render(&mut self, size: Size) -> Result<Frame<'_>, SceneError> {
        let mut frame = ptr::null();
        let result = unsafe { raw::argand_scene_render(self.raw(), size, &mut frame) };
        self.finish(result)?;
        Ok(unsafe { Frame::from_raw(frame) })
    }

    /// Route one input event through the tree, turn the intents it raised
    /// into scene events and run one value tick.
    pub fn dispatch(
        &mut self,
        at: u64,
        input: Input<'_>,
        policy: DispatchPolicy<'_>,
    ) -> Result<SceneDispatch, SceneError> {
        let (event, text) = input.native(at);
        let policy = policy.native();
        let mut out = raw::ArgandDispatchResult::default();
        let result =
            unsafe { raw::argand_scene_dispatch(self.raw(), &event, text, &policy, &mut out) };
        self.finish(result)?;
        Ok(SceneDispatch {
            reserved: out.reserved,
            consumed: out.consumed,
            text_delivered: out.text_delivered,
            copied: out.copied,
        })
    }

    /// The text last copied or cut in the scene, empty before the first.
    pub fn copied(&self) -> &str {
        unsafe { view_str(raw::argand_tree_copied(raw::argand_scene_tree(self.raw()))) }
    }

    /// [`Tree::read`](crate::Tree::read) for a scene. An element is named with
    /// `"says"`.
    pub fn read(&self, front_only: bool) -> Result<crate::Reading, NativeError> {
        unsafe { crate::reading::read(raw::argand_scene_tree(self.raw()), front_only, |_| None) }
    }

    fn document(
        &self,
        write: impl FnOnce(*mut raw::ArgandJsonWriter) -> raw::ArgandResult,
    ) -> Result<String, NativeError> {
        let mut writer = ptr::null_mut();
        status(unsafe { raw::argand_json_writer_create(ptr::null(), 0, &mut writer) })?;
        let result = status(write(writer));
        let text = unsafe { view_str(raw::argand_json_writer_view(writer)) }.to_owned();
        unsafe { raw::argand_json_writer_destroy(writer) };
        result.map(|()| text)
    }

    /// A JSON description of the elements, values, triggers, intents and
    /// pending schedules.
    pub fn info(&mut self) -> Result<String, NativeError> {
        let scene = self.raw();
        self.document(|writer| unsafe { raw::argand_scene_info(scene, writer) })
    }

    /// A JSON description of every registered op, with its fields, and every
    /// registered callback.
    pub fn help(&self) -> Result<String, NativeError> {
        let scene = self.raw();
        self.document(|writer| unsafe { raw::argand_scene_help(scene, writer) })
    }

    /// The parts that the scene has and its last picture does not show, as a
    /// JSON list of `id`, `op`, `why` (`no-room` or `nothing-drawn`) and
    /// `bounds` (`[column, row, columns, rows]`). Render first.
    pub fn blank(&mut self) -> Result<String, NativeError> {
        let scene = self.raw();
        self.document(|writer| unsafe { raw::argand_scene_blank(scene, writer) })
    }

    /// The whole model and runtime state as JSON.
    pub fn snapshot(&mut self) -> Result<String, NativeError> {
        let scene = self.raw();
        self.document(|writer| unsafe { raw::argand_scene_snapshot(scene, writer) })
    }

    /// Replace the scene with a snapshot in a new tree, or fail and leave the
    /// scene unchanged. Restoring an earlier snapshot is how time goes backward.
    pub fn restore(&mut self, snapshot: &str) -> Result<(), SceneError> {
        let result = unsafe { raw::argand_scene_restore(self.raw(), bytes(snapshot)) };
        self.finish(result)
    }

    /// Read a component pack (docs/PACKS.md, `argand.pack.v1`) and keep
    /// it, replacing a pack of the same name: the `place` op then makes its
    /// components by name. Packs are vocabulary; snapshots never hold them.
    pub fn register_pack(&mut self, pack: &str) -> Result<(), SceneError> {
        let result = unsafe { raw::argand_scene_register_pack(self.raw(), bytes(pack)) };
        self.finish(result)
    }

    /// Forget a pack; what was placed from it stays.
    pub fn unregister_pack(&mut self, name: &str) -> Result<(), NativeError> {
        let c_name = c_string(name)?;
        status(unsafe { raw::argand_scene_unregister_pack(self.raw(), c_name.as_ptr()) })
    }

    /// Put one component (JSON, as a pack of format 2 holds it) into the pack
    /// of that name, in place of one of the same name; the pack is made when
    /// there is none. A refusal changes no pack.
    pub fn pack_put(&mut self, pack: &str, component: &str) -> Result<(), SceneError> {
        let name = c_string(pack).map_err(|native| SceneError {
            native: Some(native),
            message: "the pack's name holds a NUL".to_owned(),
            callbacks: Vec::new(),
        })?;
        let result = unsafe { raw::argand_scene_pack_put(self.raw(), name.as_ptr(), bytes(component)) };
        self.finish(result)
    }

    /// Take one component out of a pack; a pack left with none is unregistered.
    pub fn pack_remove(&mut self, pack: &str, component: &str) -> Result<(), SceneError> {
        let (name, which) = match (c_string(pack), c_string(component)) {
            (Ok(name), Ok(which)) => (name, which),
            (Err(native), _) | (_, Err(native)) => {
                return Err(SceneError { native: Some(native), message: "a name holds a NUL".to_owned(), callbacks: Vec::new() })
            }
        };
        let result = unsafe { raw::argand_scene_pack_remove(self.raw(), name.as_ptr(), which.as_ptr()) };
        self.finish(result)
    }

    /// A component made from an element of the scene and what is inside it
    /// (docs/PACKS.md), as JSON ready for `pack_put`.
    pub fn make_component(&mut self, request: &str) -> Result<String, SceneError> {
        let scene = self.raw();
        self.document(|writer| unsafe { raw::argand_scene_make_component(scene, bytes(request), writer) })
            .map_err(|native| SceneError {
                native: Some(native),
                message: self.error().to_owned(),
                callbacks: Vec::new(),
            })
    }

    /// A pack's document, as JSON, to keep in a file and register another day.
    pub fn pack_write(&mut self, pack: &str) -> Result<String, SceneError> {
        let scene = self.raw();
        let name = c_string(pack).map_err(|native| SceneError {
            native: Some(native),
            message: "the pack's name holds a NUL".to_owned(),
            callbacks: Vec::new(),
        })?;
        self.document(|writer| unsafe { raw::argand_scene_pack_write(scene, name.as_ptr(), writer) })
            .map_err(|native| SceneError {
                native: Some(native),
                message: self.error().to_owned(),
                callbacks: Vec::new(),
            })
    }

    /// What a `place` request would run, without running it, as JSON: the
    /// component's commands with its tokens replaced, its hidden parts, its
    /// rules and, with `targetOp`, the fields it merges into a target.
    pub fn expand(&mut self, request: &str) -> Result<String, SceneError> {
        let scene = self.raw();
        self.document(|writer| unsafe { raw::argand_scene_expand(scene, bytes(request), writer) })
            .map_err(|native| SceneError {
                native: Some(native),
                message: self.error().to_owned(),
                callbacks: Vec::new(),
            })
    }

    /// Read the scene commands in the source of a program in C, Rust, Go,
    /// Python or TypeScript (chosen by the extension of `name`) without
    /// running it, as JSON: the commands with their lines, live data, packs,
    /// an Argand Stage project carried in comments, and each part the import could
    /// not read or took a value for, by line. A refusal's message says why.
    pub fn import(&mut self, name: &str, source: &[u8]) -> Result<String, SceneError> {
        let scene = self.raw();
        let file = c_string(name).map_err(|native| SceneError {
            native: Some(native),
            message: "the name holds a NUL".to_owned(),
            callbacks: Vec::new(),
        })?;
        let view = raw::ArgandByteView {
            data: source.as_ptr().cast(),
            count: source.len(),
        };
        self.document(|writer| unsafe {
            raw::argand_scene_import(scene, file.as_ptr(), view, writer)
        })
        .map_err(|native| SceneError {
            native: Some(native),
            message: self.error().to_owned(),
            callbacks: Vec::new(),
        })
    }

    /// Register an op, replacing one of the same name.
    pub fn register_op(&mut self, op: SceneOp) -> Result<(), NativeError> {
        let name = c_string(&op.name)?;
        let help = c_string(&op.help)?;
        let realizes = c_string(&op.realizes)?;
        let fields = field_table(&op.fields)?;
        let mut state = Box::new(OpState {
            apply: op.apply,
            check: op.check,
            failures: Rc::clone(&self.failures),
        });
        let native = raw::ArgandSceneOp {
            name: name.as_ptr(),
            help: help.as_ptr(),
            kind: op.kind,
            fields: fields.native.as_ptr(),
            field_count: fields.native.len(),
            check: state.check.is_some().then_some(op_check as _),
            apply: Some(op_apply),
            user: ptr::from_mut(&mut *state).cast(),
            flags: op.flags,
            realizes: realizes.as_ptr(),
            ..Default::default()
        };
        status(unsafe { raw::argand_scene_register(self.raw(), &native) })?;
        // The record is copied; field tables and strings stay borrowed until
        // the op is replaced or the scene goes.
        self.ops.insert(
            op.name,
            OpStorage {
                _state: state,
                _fields: fields,
                _strings: [name, help, realizes],
            },
        );
        Ok(())
    }

    /// Unregister an op. `ARGAND_RESULT_WRONG_PHASE` while an element uses it.
    pub fn unregister_op(&mut self, name: &str) -> Result<(), NativeError> {
        let c_name = c_string(name)?;
        status(unsafe { raw::argand_scene_unregister(self.raw(), c_name.as_ptr()) })?;
        self.ops.remove(name);
        Ok(())
    }

    /// Whether an op of this name is registered.
    pub fn has_op(&self, name: &str) -> bool {
        c_string(name)
            .map(|name| !unsafe { raw::argand_scene_find_op(self.raw(), name.as_ptr()) }.is_null())
            .unwrap_or(false)
    }

    /// Register a named callback, replacing one of the same name for future
    /// realizations. Existing realizations can still use the prior callback.
    pub fn register_callback(&mut self, callback: SceneCallback) -> Result<(), NativeError> {
        let name = c_string(&callback.name)?;
        let help = c_string(&callback.help)?;
        let mut native = raw::ArgandSceneCallback {
            name: name.as_ptr(),
            help: help.as_ptr(),
            ..Default::default()
        };
        let mut signature: Option<CString> = None;
        let state: Box<dyn std::any::Any> = match callback.kind {
            SceneCallbackKind::PaintHook(hook) => {
                native.kind = raw::ARGAND_SCENE_CALLBACK_PAINT_HOOK;
                let mut state = HookState::new(hook, Rc::clone(&self.failures));
                native.paint = state.native();
                state
            }
            SceneCallbackKind::DigitsInk { repaint_us, ink } => {
                native.kind = raw::ARGAND_SCENE_CALLBACK_DIGITS_INK;
                let (ink, state) = native_digits_ink(ink, repaint_us, Rc::clone(&self.failures));
                native.ink = ink;
                state
            }
            SceneCallbackKind::Function(function) => {
                native.kind = raw::ARGAND_SCENE_CALLBACK_FUNCTION;
                signature = Some(c_string(function.kind().signature())?);
                native.function = Some(function.kind().pointer());
                let mut state = FnState::new(function, Rc::clone(&self.failures));
                native.user = ptr::from_mut(&mut *state).cast();
                state
            }
            SceneCallbackKind::Factory(factory) => {
                let mut state = Box::new(FactoryState {
                    shape: factory.shape,
                    make: factory.make,
                    failures: Rc::clone(&self.failures),
                });
                match &state.shape {
                    FactoryShape::PaintHook(members) => {
                        native.kind = raw::ARGAND_SCENE_CALLBACK_PAINT_HOOK;
                        native.paint = members.template();
                    }
                    FactoryShape::DigitsInk { repaint_us } => {
                        native.kind = raw::ARGAND_SCENE_CALLBACK_DIGITS_INK;
                        native.ink = digits_ink_template(*repaint_us);
                    }
                    FactoryShape::Function(kind) => {
                        native.kind = raw::ARGAND_SCENE_CALLBACK_FUNCTION;
                        signature = Some(c_string(kind.signature())?);
                        native.function = Some(kind.pointer());
                    }
                }
                native.user = ptr::from_mut(&mut *state).cast();
                native.make = Some(make_trampoline);
                native.release = Some(release_trampoline);
                state
            }
        };
        if let Some(signature) = signature.as_ref() {
            native.signature = signature.as_ptr();
        }
        status(unsafe { raw::argand_scene_register_callback(self.raw(), &native) })?;
        self.callbacks.push(CallbackStorage {
            _state: state,
            _strings: [name, help],
            _signature: signature,
        });
        Ok(())
    }

    pub fn unregister_callback(&mut self, name: &str) -> Result<(), NativeError> {
        let c_name = c_string(name)?;
        status(unsafe { raw::argand_scene_unregister_callback(self.raw(), c_name.as_ptr()) })?;
        Ok(())
    }

    pub fn has_callback(&self, name: &str) -> bool {
        c_string(name)
            .map(|name| {
                !unsafe { raw::argand_scene_find_callback(self.raw(), name.as_ptr()) }.is_null()
            })
            .unwrap_or(false)
    }
}

/// The part of a routed event a scene reports.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SceneDispatch {
    pub reserved: bool,
    pub consumed: bool,
    pub text_delivered: bool,
    /// Text was copied or cut: [`Scene::copied`] has it.
    pub copied: bool,
}

impl Drop for Scene {
    fn drop(&mut self) {
        if let Some(scene) = self.native.take() {
            unsafe { raw::argand_scene_destroy(scene.as_ptr()) };
        }
    }
}

/// Live data for a scene, described as data (`<argand/scene_feed.h>`): a
/// JSON array whose entries name an element, the option it writes and where
/// the value comes from. `run` sends what is due before each advance.
pub struct SceneFeeds {
    native: NonNull<raw::ArgandSceneFeeds>,
}

/// What the clock source shows at scene time zero: `wall_seconds` (Unix
/// time) shifted by `utc_offset_seconds`. Default shows midnight, 1 January
/// 1970, plus the scene's time, the same on every machine.
pub use raw::ArgandSceneFeedOptions as SceneFeedOptions;

impl SceneFeeds {
    /// Read a list; an invalid one is refused with `INVALID_ARGUMENT`.
    pub fn new(json: &str, options: SceneFeedOptions) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe {
            raw::argand_scene_feeds_create(ptr::null(), bytes(json), &options, &mut handle)
        })?;
        Ok(Self {
            native: NonNull::new(handle).expect("successful feed creation returned no handle"),
        })
    }

    /// The number of entries.
    pub fn len(&self) -> usize {
        unsafe { raw::argand_scene_feeds_count(self.native.as_ptr()) }
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    /// Send what is due at `now` (the scene's time in microseconds). Every
    /// due source runs; a refused write is returned and `error` says which.
    pub fn run(&mut self, scene: &mut Scene, now: u64) -> Result<(), NativeError> {
        status(unsafe { raw::argand_scene_feeds_run(self.native.as_ptr(), scene.raw(), now) })
    }

    /// "<id>.<field>: <the scene's reason>" for the last refused run, or "".
    pub fn error(&self) -> &str {
        let message = unsafe { raw::argand_scene_feeds_error(self.native.as_ptr()) };
        if message.is_null() {
            ""
        } else {
            unsafe { CStr::from_ptr(message) }.to_str().unwrap_or("")
        }
    }
}

impl Drop for SceneFeeds {
    fn drop(&mut self) {
        unsafe { raw::argand_scene_feeds_destroy(self.native.as_ptr()) };
    }
}
