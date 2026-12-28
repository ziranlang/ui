# Retained UI composition

`composition.c` builds a ZX UI child binding with `composeView(root)`. Pass a
render function and a frame request callback to `createComposition`. Schedule
an evaluation on the next frame in that callback. Its argument is true when the
change came from the composition itself, such as from an effect that has just
started. The host is then still building the tree and won't see the change, so
ask again from a new task. Mount the binding once and
call `disposeComposition(root)` when the host removes it.

The `image` variant of `emitMaterial` accepts a bundled bitmap as `painter`.
Use `fit` (default), `crop` or `fill-bounds` with a Box alignment. The default
is center. Start and end currently assume left-to-right layout. A null
`contentDescription` marks a decorative image.

`composeGroup(scope, site, key, inputs, render)` gives its renderer a child
scope. Use stable call-site IDs, sibling keys for movable children, and a fresh
array of captured inputs. Unchanged groups reuse their previous elements.
`remember(scope, site, keys, init, dispose)` retains the initializer's value
until its keys change or the slot leaves composition. Repeated sites match in
encounter order. Put repeated movable slots inside keyed groups. Keys, inputs
and observable values use ZX value equality, with identity for objects.

`composeEffect(scope, site, keys, start)` schedules work for `LaunchedEffect`
and `produceState`. The callback runs after the entire root or measured list
window renders successfully. It must return a zero-argument cancellation
function. An empty key array starts work once per mounted slot. The slot
captures the key array at registration and compares each value as above.
Skipped groups retain their running effects. Changed keys cancel the old work
before starting its replacement. Removal and root disposal cancel work once.
A failed render leaves running effects in place and discards pending starts.

For `produceState`, retain the state cell with `remember` and have the producer
write to it with `writeState`. The caller owns the asynchronous work and its
cancellation. Effects reuse the native group and slot lifecycle, including
keyed moves, and stay out of saved state. See `tests/effect.ts`.

`composeKeyed(scope, site, keys, render)` retains content by an ordered tuple
of keys. Each component follows ZX equality. Equal tuples at the same site
match in encounter order. The tuple is captured at the call, so later edits
to the caller's array cannot change the group identity. Saved groups require
scalar components. See `tests/keyed.ts` for reorder and recreation checks.

`readState(scope, state)` subscribes the rendering group until its next render
or removal. Event handlers can use `readState(null, state)` without subscribing.
`writeState(state, value)` invalidates readers and their ancestors and requests
one frame per affected root. Render callbacks run synchronously.

`composeList(scope, site, props)` uses the virtual list in `content.c` to
measure rows after rendering. Pass `count`, `rowHeight`, `id`, a stable
`rowKey(index)` and `render(rowScope, index)`. A row keeps its own remembered
values across moves while mounted. Removing a row disposes its slots. Use
`version` to invalidate a stable renderer when its external inputs change.
Fixed and variable height lists can supply `mountedRows`. The list subscribes to row
reads and schedules the parent root when the row changes.

Run `../../ziran run tests/composition-list.ts` for list movement, viewport
removal and stale callbacks. Run `../../ziran run tests/composition.tsx` here. The test evaluates the actual
ZX bindings on TSX elements and checks cleanup and independent root lifetimes.

The implementation reuses the BSD-3-Clause UI value helpers in `components.h`
and the binding mechanism used by `ziran/react` at `684fb27`. React's hook
ordering and active frame are specific to React. Explicit parent scopes and
keyed slots allow independent composition trees without a global renderer.

`composeLazyList(scope, site, window, sections)` concatenates sections without
expanding their rows. Supply the same geometry as `composeList`. Each section
has `items` (a collection or an integer count), `render(scope, item)` and
optional `key(item)` and `contentType(item)` callbacks. A count supplies a
zero-based local index. Use a count of one for a header. Replace the section
list on composition when collection sizes change. Keys are unique across the
mounted window. Numbers, strings and unkeyed global positions are distinct.

A composition that uses `emitLazyColumn` supplies a layout callback as the
third argument to `createComposition`. It receives the call site, layout
options and sections and returns the list id and row geometry. Include
`contentPadding` and `verticalArrangement` in row geometry. The list applies
`modifier` and the four live `scaffoldPadding` edges to its own viewport.
Keep those edges out of row heights. Missing layout
is an error. The root view exposes emitted nodes in source order, including
nodes retained by a nested group that skipped rendering. A single emitted
node is returned directly. Run `../../ziran run tests/lazy-layout.ts` and
`../../ziran run tests/lazy-sections.ts` to check both layers.

`emitScaffold(scope, site, slots, content)` renders content under optional
`topBar`, `bottomBar` and `snackbarHost` layers. Pass a unique site for each
mounted scaffold. Content receives the child scope and four padding edges.
Edges with bars are live height bindings evaluated during layout. Other edges
use the supplied `contentWindowInsets` or zero for an uninset surface. The
snackbar uses the same bottom edge. The host must provide system insets and
apply content padding in the layout modifier. Run `../../ziran run tests/scaffold.ts`
for slot order, nested list emission, state changes and disposal.

`rememberSaveableState(scope, site, keys, init)` retains a mutable state cell.
Call `saveComposition(root)` between frames and pass the resulting array to
`restoreComposition(newRoot, saved)` before the new root's first render.
The host can round-trip the snapshot through JSON. Each cell restores its
latest string, finite number, boolean or null into a fresh observable. Other
values require a serializer and are rejected. Inputs reset the cell when they
change within a live composition. They are not persisted across recreation.
Groups match by site, scalar key and occurrence. Lists include mounted rows,
including a pending restore before measurement. The host owns persistence and
must dispose the old root. Run `../../ziran run tests/saveable.ts` here.

`emitLinear(scope, site, axis, options)` emits a row or column and groups
its children's nodes in order. The content callback receives the child scope
and an axis receiver. Use `verticalArrangement` and `horizontalAlignment`
for a column, or `horizontalArrangement` and `verticalAlignment` for a row.
Arrangements accept a nonnegative pixel gap, start, center, end, space-between,
space-around or space-evenly. Alignment accepts start, center or end. The
optional modifier is a resolved ZX style string. Test with
`../../ziran run tests/linear.ts` from this directory.

## Wrapping rows

`emitFlowRow(scope, site, options)` calls `content(childScope, flowRowScope)`
with its own receiver. The native flex renderer wraps direct children at the
available width. `horizontalArrangement` spaces items within each line and
`verticalArrangement` spaces the lines. Both accept the arrangements above.
`itemVerticalAlignment` aligns each item within its line (start, center or end).
All three default to start. Use `modifier` for resolved styles such as `width:100%`.

Run `../../ziran run tests/flow.ts` and build `tests/flow-layout.tsx` to
`build/flow-layout.zx`. Run `python3 tests/flow-layout.py build/flow-layout.zx`
to check native placement on a private X display.

## Box overlays

`emitBox(scope, site, options)` emits one native grid. Each direct child
occupies the same cell, so later children paint above earlier ones. This
reuses the ZX grid renderer for measurement, placement and text direction.
An optional `modifier` supplies resolved style declarations. Omit `content`
for a decorative box. Otherwise `content(childScope, boxScope)` can emit
nested layouts or return elements. The receiver is opaque. Per-child
`align` and `matchParentSize` modifiers are outside this interface.

`contentAlignment` defaults to `top-start`. Use `top`, `center` or `bottom`
with `-start`, `-center` or `-end`, spelling the middle position `center`.
The containing layout supplies width constraints. Use an explicit width
when a block container would otherwise take the available width.

Run `../../ziran run tests/box.ts` for composition checks. Build
`tests/box-layout.tsx` to `build/box-layout.zx` and run
`python3 tests/box-layout.py build/box-layout.zx` from this checkout in the
SDK to check sizing, alignment and paint order on a private X display.

## Alert dialogs

Call `emitAlertDialog(scope, site, options)` while the dialog should be open.
The native `dialog` routes Back, Escape and outside presses to the required
`onDismissRequest()` callback. Change the visibility state there to close it.
The required `confirmButton` and optional `dismissButton` render their own
controls and handle their own clicks. Neither action closes the dialog automatically.

Each button, `icon`, `title` and `text` receives a separate scope keyed by site
and slot name. Slots can return nodes or emit nested layouts. Removing a slot
releases its remembered values. Removing the dialog releases all its slots.
See `tests/alert-dialog.tsx` for a runnable example.

## Material buttons

`emitButton(scope, site, variant, options)` renders a native button. The
`text`, `outlined`, `filled`, `tonal` and `icon` variants accept a deferred
`onClick` and composable `content`. Setting `enabled` to false removes the click
handler and disables keyboard activation. `colors` accepts unsigned sRGB
ARGB values for the container and content in enabled and disabled states.
`shape` is a uniform corner radius and `contentPadding` is a uniform inset
in resolved layout units. Run `../../ziran run tests/buttons.ts` to check
activation, state retention, sizing and color selection. The `icon` variant
uses a 48-unit square touch target and inherits its foreground color.

`emitOutlinedField` uses the native input or multiline editor. Display masking
is controlled by `visualTransformation`, independently of the keyboard hint.
The caller owns the draft and receives edits through `onValueChange`. Label,
leading and trailing controls, placeholder and supporting text each compose
in their own group. Run `../../ziran run tests/outlined-field.ts`.

## Scoped Material content

`emitMaterial(scope, site, variant, options)` supports `theme`, `surface`,
`card`, `list-item`, `text`, `icon`, `divider`, `navigation`, `destination`,
`filter`, `slider`, `switch` and `canvas`. A theme adds no layout node.
`materialValue` reads
`colorScheme`, `shapes` or `typography` from the nearest group that supplies
that property, returning `undefined` when no provider supplies it. Pass new
objects to change a theme. Nested groups retain remembered state.

Surface stacks children. Card supplies a column receiver. List items place
leading and trailing controls around the overline, headline and supporting
text. `../../ziran run tests/material.ts` checks theme updates, scoped shape
selection, slot order and action delivery.

Text resolves explicit attributes before the supplied style or the scoped
body typography. Single-line ellipsis uses native text overflow. Destination
and filter labels compose separately from activation callbacks. Sliders send
input during motion and commit on change. Their step count excludes both ends.
Switches deliver a boolean. Both controls keep a remembered identity and omit
input handlers while disabled.

An `icon` renders an array of SVG path strings on a 24-unit square. Set `tint`
to an ARGB color or omit it to inherit the foreground. A null
`contentDescription` hides decorative paths from accessibility services.

A horizontal `divider` uses the theme’s `outlineVariant` color and a default
thickness of one logical unit. Its outer container applies the modifier so
padding leaves the line thickness unchanged. `materialColor` converts a packed
unsigned ARGB value to an RGBA string for use in layout modifiers.

A `canvas` measures its content after padding. The `onDraw` callback receives
`size`, `center` and a fresh `commands` array. Append ordered `line`, `rect`
and `circle` records in logical units. A numeric `style` strokes a shape with
that width. Without it rectangles and circles are filled. Equal measurements
leave the scope clean. The host renders the resulting SVG nodes directly.

Use `emitMaterial` with `linear-progress` and a `progress` callback for a
bounded task such as a step count. Each render reads the fraction once and
clamps it to 0 through 1 for both the fill and accessible value. The shared
Material renderer supplies theme colors, layout modifiers and semantics for
Kotlin and TypeScript callers. `color` and `trackColor` override the theme.
`stateDescription` describes the current state separately from the label.
