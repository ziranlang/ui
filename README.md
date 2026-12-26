# UI components

These C99 components and interaction policies compile to portable ZX. The typed
TS/TSX entries expose the same API to applications on desktop and in the browser.
Components build ordinary elements with ZX values and capture state in ZX
callbacks. Their styles remain CSS resources.

`RichEditor` keeps its active block and both UTF-16 selection endpoints when a
controlled `value` changes. Shorter replacement text clamps each endpoint to a
valid character boundary. Equal value echoes retain the current editing state.
Use a new `richEditorState()` when opening a different document. Run
`../../ziran run tests/selection.ts` from this module for controlled middle-text
corrections, value echoes, external updates and Unicode selection checks.

`components.h` is the shared portable C builder. Use `u_node` with a class and
an optional child, or `u_element` with an existing tag, props and child array.
`u_copy_attrs(node, props, keys, u_count(keys))` forwards a local array of
accepted property names without evaluating callback or binding values.

The `ziran` UI host supplies layout measurements, focus, top layers,
input and frame scheduling. Pure policies (`gridRows`, `rowWindow`,
`scroll-motion`, `time-picker-state` and the animation clock) do not query or
initialize that host. Text-fitting policy stays in `text/fit`; clock and picker
policy stay in `time`; document scrolling uses `scroll`. Thin entries connect
those dependencies to the C components without copying their logic.

`animationClock` in `ui/animation` returns an elapsed-millisecond binding and a
`frame` handler for an element's `onFrame`. Time starts at its first callback.
Frames run while that element is rendered; `when` removal or `display:none` on
an ancestor stops scheduling. On reappearance, elapsed time includes the gap.
All active callbacks run before at most one reactive update. Returning `false`
marks an unchanged callback; if every callback does so, the host schedules the
next frame without rebuilding or repainting the UI. Returning void or true
requests the normal update. This lives in the UI host and adds no instructions, builtins or timer service to the runtime.

```tsx
const clock=animationClock();
<div onFrame={clock.frame}>{clock.elapsed()}</div>;
```

`VirtualList` preserves the complete document height while rendering the visible
rows and two extra rows on each side. `count` is a binding; `render` receives the
original row index. `rowHeight` accepts either a fixed height or a binding that
returns an array with one height per row. Batch measurements in that binding so
the list does not repeat shared work for every record. Keep the content within
its height, including margins.

```tsx
<VirtualList
  id="entries"
  count={() => entries.value.length}
  rowHeight={54}
  rowKey={(index) => entries.value[index].id}
  render={(index) => <Entry value={() => entries.value[index]} />}
/>
```

For fixed-height lists that track scrolling themselves, `mountedRows` returns
all indices to mount, including the visible rows, overscan and focused rows.
It replaces automatic measurement and `retain`. Gaps still contribute their
full height. An empty set reserves the entire extent without building rows.

Use a unique ID and a nonnegative integer count, with positive row heights.
Supply `rowKey` when records can move so their elements keep their identity.
The optional `retain` binding returns row indices to keep rendered outside the
viewport, at their original document positions. Use it to preserve a focused
control, expanded content or an active pointer capture. Before focusing a row
outside the visible window, retain its index and then request host focus.

The component measures its position through `bounds(id)` and updates
when the document scrolls or the viewport resizes. It shares the host document's
scrolling rather than creating an independent scroll area. `rowWindow` is the
pure range calculation for other fixed-height views.

Large empty spaces are split into ordinary small blocks so the native scene's
16-bit style dimensions do not limit the document's total height. Normal host
scene limits still apply to the visible rows and spacer blocks.

Ordinary containers can use `overflow:auto` or `overflow:scroll`, including
independent `overflow-x` and `overflow-y`. Constrained column flex layouts
distribute height between their children; use `min-height:0` on the shrinking
body and `flex-shrink:0` on headers and actions. The native host clips both
paint and pointer input, reveals focused controls through nested scroll areas,
and chains wheel input to an ancestor when an inner area reaches its limit.
Page Up/Down follows keyboard focus; Shift+wheel scrolls horizontally. Android
touch scrolling carries both axes. `hidden` allows focus reveal without wheel
scrolling; `clip` only clips. Give repeated scroll areas stable TSX keys so their
offsets follow the same elements during reordering. Removing an area releases
its offset. This state belongs to the UI host.

Captured gestures accept a `scrollBy(pixels)` callback in their options.
Use it with `scrollBy(pixels, elementId)` from `scroll` so `dragGesture` and
`pressGesture` pan the intended scroll container, including drag edge scrolling.

`gridRows(items, columns)` groups numbered choices into rows, preserving order.
Pass a positive integer column count. It has no host dependency and is shared
by the Habits color, habit-icon and reward-icon pickers.

`Dialog` is a controlled modal in the UI host. Give it a stable unique
ID, bindings for `open`, `label` and `width`, and an `onCancel` action that updates
application state. Its children remain ordinary TSX controls:

```tsx
<Dialog id="confirm" open={()=>confirm.value} label={()=>"Confirm"}
  width={()=>360} onCancel={()=>{confirm.value=false;}}>
  <h2>Confirm</h2>
  <button autoFocus={true} onClick={()=>{confirm.value=false;}}>Cancel</button>
</Dialog>
```

The host centers dialogs independently of document scrolling, blocks background
input and scrolling, limits keyboard focus to the active dialog, and restores
focus and document position when it closes. Escape and Android Back request
cancellation. So does a press outside the active dialog; it never activates the
background, and a press that starts inside the dialog doesn't count. With
`closedby={() => "closerequest"}` only Escape and Back ask, with `"none"` only the
application closes the dialog. Tall content scrolls
within the viewport. Nested dialogs return to their parent. Native accessibility
exposes only the active modal subtree. The browser uses the HTML dialog top layer.
The underlying intrinsic is `<dialog open={...} onCancel={...}>`; there `closedby`
has HTML's default, so a press outside needs `closedby="any"`. Handlers take
no arguments, and the application owns the open state. Surfaces inherit the
current MUI surface, text and divider colors when used under a MUI theme,
including theme changes while open and nested dialogs.

Every dialog has a title bar with a close button that calls `onCancel`, like
Escape and Back. When the first child is an `h1`, `h2` or `h3`, it becomes the
title beside the button. Pass a translated `closeLabel` for the button's
accessible name; it defaults to "Close".

For a dialog with fixed headings and actions, opt into `scrollable` and place
the long content in `DialogBody`. `DialogActions` lays out equal-width buttons:

```tsx
<Dialog id="edit" scrollable open={()=>editing.value} label={()=>"Edit"}
  width={()=>360} onCancel={cancel}>
  <h2>Edit</h2>
  <DialogBody><Fields/></DialogBody>
  <DialogActions><button onClick={cancel}>Cancel</button><button onClick={save}>Save</button></DialogActions>
</Dialog>
```

These components come from `ui/dialog`. The dialog uses the viewport's height
with a 16-pixel outer margin; its body scrolls while its other direct children
stay visible. They use ordinary CSS and the same markup in both hosts.

Guided onboarding lives in the independent [Lumi app](../../apps/waozi/lumi/README.md).
Its shared controller and view supply progression, replay, scope invalidation,
a rounded spotlight hole, fitted text, keyboard controls and responsive placement.
Host apps supply translated steps, anchors, eligibility and completion writes.
Generic text-fitting and scroll helpers remain in the SDK UI modules.

`fitText(id,text,width,maximum,largest,smallest,fontSize?)` in `ui/text-fit` returns a
`measurements` element, a `style()` binding and a `layout()` binding with `size`,
`height` and `naturalHeight`. Construct it once in the caller, render its measurement element
in the same typography context as the displayed text, and use its selected size
and bounded height. Sizes must be positive integers with `largest>=smallest`.
Candidate paragraphs inherit the caller's font and line spacing. The optional
`fontSize(size)` formats each nominal size as a CSS value, for example
`size => \`var(--mui-font-${size})\`` for system-scaled Material typography.
Render `style={fitted.style()}` on the displayed paragraph so measurement and
display use the same font size. Without a formatter, sizes use pixels.
The zero-height container clips their pixels, excludes them from accessibility and pointer input,
and adds no document scroll extent. Existing bounds settling measures the candidates;
there are no frame callbacks, polling, new instructions or host services.
The pure size selection policy lives in `text/fit`.

`measureTextWidth(id,text)` in `ui/text-width` measures a single-line label with
the current host font. Construct it once, render its `measurements` element in
the displayed label's typography context, and read `width()` after layout settles.
The unshrinking label is clipped inside a zero-height container, excluded from
accessibility and pointer input, and contributes no page scroll extent. It adds
no frame callback or host service. Width follows changes to text, fonts and
inherited typography; before the first measurement it is zero. Use it to size
columns or controls without estimating glyph widths or reducing the user's font.

`measureTextWidthAtLeast(id, text, minimum)` uses a positive integer minimum
width in layout pixels. Use this for columns with a minimum touch target.
The renderer can start at that width and checks it against the actual label
before painting. A wider translation or larger font still expands the column.

Author CSS can set a dialog's `::backdrop` background to a solid color or
`transparent` in the native host. The browser uses its CSS top layer. Native
backdrop selectors participate in specificity, variables and media rules, with
separate computed-style cache entries. They inherit custom properties and the
supported inherited styles from their originating dialog; its inline declarations
do not directly style the backdrop. Other pseudo-elements and the full range
of backdrop paint properties remain unsupported. See the
[current inheritance behavior](https://developer.chrome.com/blog/css-backdrop-inheritance).

Native `onKeyDown` handlers bubble from the focused element through its ancestors,
stopping when a handler returns true, like the browser host. Without a focused
element, the native root handler can receive the key. Escape dismisses an open
select, popover or dialog before reaching ancestor application navigation.
Android Back follows the same dismissal order, then sends Escape to the app.
Applications can handle it on their root element; returning false leaves Back
to the Android activity. This does not add lifecycle or navigation to the core.


`Popover` is an independently imported, controlled anchored surface. It does
not block background input, lock document scrolling or trap focus:

```tsx
import { Popover } from "../../modules/ui/popover";

<button id="help-trigger" onClick={()=>{help.value=!help.value;}}>Help</button>
<Popover id="help" anchor="help-trigger" open={()=>help.value}
  onClose={()=>{help.value=false;}} placement="bottom-end" width={280}>
  <p>Help for this screen</p>
</Popover>;
```

The anchor must exist and have a unique ID. The four placements are
`bottom-start`, `bottom-end`, `top-start` and `top-end`. The host flips to the
roomier vertical side when needed, fits the surface within the viewport, and
updates its position after scrolling and resizing. Escape, Android Back and
outside pointer presses request `onClose`; the app updates its open binding.
An outside press continues to its target. Closing restores the previous focus
when it was inside the surface. `autoFocus` on a child requests initial focus;
otherwise a component can use `focus(id)` for its own keyboard model. Long
surfaces scroll within the viewport. A popover inside a modal remains within
that modal's focus boundary.

Use `persistent` for floating players that must remain above dialogs. These
surfaces accept pointer input without dismissing the dialog, ignore outside
presses and Escape, and stay out of the dialog's keyboard focus cycle. The host
controls their open state; `onClose` is optional for this mode. Native and web
use the same layer ordering and dismissal policy.

The controlled intrinsic contract is `popover="manual"`, `popoverOpen`,
`popoverAnchor`, `popoverPlacement`, `popoverPersistent` and the zero-argument `onDismiss` close
request. The browser uses `showPopover`/`hidePopover`; native uses its top layer.
These host attributes are explicit framework controls. HTML automatic/hint
popovers, `popovertarget` and the imperative HTML popover API are not implemented
by the native engine. This component does not claim full HTML popover coverage.

`Tooltip` in `ui/tooltip` is a controlled, noninteractive point label using the
same manual popover host. Give it unique `id`, `anchor` and `within` element IDs;
`point()` returns coordinates relative to the anchor. `open()` and `text()` own
its content, and `onClose` clears the caller's state on dismissal. It measures
its text and positions above or below the point inside the containing element
and viewport, without taking focus or intercepting pointer input.


`dragGesture` in `ui/drag` tracks one captured primary pointer. Connect its
`start(id, event)`, `move`, `release`, `cancel` and `click(id, event)` handlers to
an ordinary control, and render an `onFrame={drag.frame}` element only while
`drag.active.value` is nonempty. Read `moving` and `point` for a floating face.
Callbacks separate `tap(id)`, `move(id, point)` and `drop(id, point)`; applications
own target hit testing, persistence and cancellation on screen changes.

Unchanged hold and stationary-drag frames skip rendering. Mouse and pen
gestures lift after six pixels. Touch gestures pan until a
stationary 600-millisecond hold lifts them. An optional `edge()` viewport range
adds document autoscroll after 150 milliseconds within 48 pixels of an edge.
This component imports the `scroll` provider; it adds no core opcode.
`PointerEvent.pointerType` is `mouse`, `touch`, `pen` or an empty unknown type.
`onPointerMove` also runs without pointer capture and bubbles through ancestors.
`onPointerEnter` and `onPointerLeave` run once for each entered or left ancestor,
without bubbling. Returning `false` from these three handlers skips refreshing
an unchanged view; return void or true when the handler changes displayed state.
CSS hover/focus changes still refresh the native view independently.
Captured movement keeps the capture target and its ancestors; release or
cancellation reconciles boundary events with the pointer's current location.
Keyboard and accessibility clicks have detail zero; ordinary pointer clicks do
not repeat the release action.

A `Popover` can take `position={()=>({x,y})}` instead of an anchor. Coordinates
are viewport pixels; both must be finite signed 32-bit values, truncated toward
zero. Positioned surfaces follow the point and are clipped by the viewport.
`width` also accepts a binding. Use `pointer-events:none` on a drag preview to
let input reach the controls underneath. Native CSS inherits this property;
children can restore `auto`, while keyboard activation remains available.


`TimePicker` in `ui/time-picker` is an independently imported clock control.
Values are minutes since midnight (0–1439); -1 means no selection. Its pure
clamping, column selection, wrapping and centering functions live in
`time/picker` and do not import the UI host.

Create one `timePickerState()` from `ui/time-picker-state` per control in the
caller, outside reactive child expressions. Pass it through `state={()=>picker}`.
For a dynamic list, retain states by a stable field ID and reset them when a new
form opens. The state module has no UI import or stylesheet. The other required
props are `id`, `label`, `value`, `onChange`, `now`, `hourLabel` and `minuteLabel`;
all labels and the current value/time are bindings. Optional `nowLabel`,
`clearLabel` and `doneLabel` bindings enable those actions. `placeholder` and
`disabled` are optional bindings too.

The anchored surface shows up to five hour/minute rows, adapting to the
available height. Vertical wheel input, captured row dragging and scrollbar
thumb dragging scroll without choosing a time. Tapping a row chooses it.
Up/Down opens the field without choosing a value, then steps the active column;
Left/Right switches columns. Hours and minutes wrap independently. Escape and
Enter close while retaining the value; Tab closes and continues focus travel.
Clear removes the value and closes; Now chooses and centers the current time;
Done closes. Rows move by individual pixels within a clipped viewport. Wheel
input glides to its accumulated target; a captured drag can release into bounded
momentum. Pixel, line and page wheel units retain their magnitude. Hovering a
row never scrolls it. Choosing a value, closing or starting another gesture
stops the previous motion. Idle and closed pickers request no animation frames.

`ui/scroll-motion` contains the integer-pixel motion policy without a
UI host, timer or stylesheet. Keep a `scrollMotion()` state per scroll axis.
Use `scrollTo` for immediate positioning/cancellation, `scrollGlide` for wheel
targets, and `scrollBegin`/`scrollDrag`/`scrollRelease` for a captured gesture.
While `phase` is active, call `scrollFrame` with a monotonic timestamp in
milliseconds and the current maximum offset. Its result says whether pixels or
scheduling changed. Offsets, deltas and bounds are finite pixel values; bounds
are nonnegative. The caller owns frame scheduling and stops when phase is idle.


`RichEditor` in `ui/rich-editor` edits a Markdown value as styled text, using
native editable fields and the host's shared text layout. It is implemented
in C with a thin typed entry, like the other UI components.

```tsx
const editor = richEditorState();
<RichEditor id="description" label="Description" state={()=>editor} value={()=>text.value}
  toolbar={false} revealMarkdown={true} onInput={(markdown)=>{text.value=markdown;}} />
```

Create `richEditorState()` once outside reactive child expressions and pass it
through `state` when the editor is built inside a changing condition or list.
That keeps its selection and undo history when its enclosing view rerenders.

For a Markdown document, `revealMarkdown={true}` shows the full source of the
line containing the caret, including heading, list and inline markers. Moving
to another line restores the previous line's formatting. Typing `**bold**` or
inserting a timestamp preserves the Markdown in storage.

With `fill={true}`, paragraphs use the measured line breaks of the native field.
The last field extends into the remaining writing area.

Set `toolbar={false}` to edit directly without formatting buttons. The optional
toolbar applies bold, italic, inline code and strikeout to the selected range.
Ctrl+B and Ctrl+I apply inline marks. Ctrl+Z and Ctrl+Y restore
the entry and caret. Enter continues list numbering and starts a fresh,
unchecked task in a checklist. Enter on an empty list item returns to a
paragraph. Backspace at the start removes a block marker first. At a plain
paragraph boundary, Backspace or Delete joins the adjacent text. Checklist
checkboxes update the controlled Markdown value. Literal punctuation is
escaped when a block is edited, and untouched blocks retain their original
source, including line syntax. This is a block editor for the supported
Markdown subset, rather than a complete CommonMark document editor.

`singleLine` keeps titles on one logical line, offers only inline formatting,
normalizes pasted line breaks to spaces, and calls optional `onSubmit` on
Enter. Each editor needs a unique `id`; `value` and `onInput` own persistence.
Formatted child spans must flatten to the field value. Linux uses the same
styled runs for painting, selection and caret measurement; Android applies
native text spans; the browser uses contenteditable spans. Selection offsets
remain UTF-16 code units on every host.

Set `toolbar={false}` to provide external controls and `readOnly={true}` to
allow selection without edits. Set `fill={true}` to stretch the editor and
its final editable row inside a column with available space.
`richEditorHistory(state)` reads `canUndo` and
`canRedo`. Use `richEditorCommand` with `"undo"` or `"redo"` to move through
history. The `"insert"` command replaces the current selection with one line
of inline Markdown. The `"insertBlock"` command puts one Markdown line at
the caret as its own block. Commands report whether they changed the document
and deliver the Markdown through `onInput`.

`renderBlock(markdown, index)` can supply a preview for a block. Selecting a
preview in an editable document exposes the block's source, unless
`onBlockPress(markdown, index)` returns `true` because the app handles the press.
The `"leave"` command takes the cursor out of the document: previews show again
and the next block goes to the end until the reader goes back.

## Read a Markdown document

`MarkdownView` in `ui/markdown` renders a complete source document with the
existing CommonMark/GFM grammar in `text/markdown_format`. GFM is enabled by
default; pass `options={{gfm:false}}` for CommonMark. `MarkdownDocumentView`
accepts a previously parsed `MarkdownDocument` and uses its recorded options
without changing the nodes. `MarkdownLineView` retains its editor-line API.

Source views share a least-recently-used cache of inert parsed fragments,
keyed by the exact source and normalized Markdown options. It retains at most
eight documents and 262,144 text units across source, fragment strings and
a per-node allowance. Larger documents render without retention. URL and image
resolvers and click handlers run freshly for every view, including cache hits.

```tsx
import { MarkdownView } from "ziran/ui/markdown";

<MarkdownView source={readme} className="project-description"
  resolveUrl={(href, kind) => resolveReadmeUrl(href, kind)}
  onLink={(href) => openProjectLink(href)}
  resolveImage={(src) => projectImage(src)} />;
```

The view creates ordinary ZX elements for headings, paragraphs, nested and
ordered lists, read-only task boxes, tables, quotes, fenced code, inline marks,
links and images. Reference destinations and HTML entities come from the shared
format core. Tables and code can scroll horizontally inside a narrow screen.
Document typography and spacing live in `markdown.css` and inherit the host's
text color. Override `--ziran-markdown-link`, `--ziran-markdown-muted`,
`--ziran-markdown-code` and `--ziran-markdown-divider` to follow the app theme.

Raw HTML follows the same shared HTML fragment parser used by native documents.
The view projects document content, including `details`, `summary`, `kbd`,
images and tables. It does not project scripts, stylesheets, embedded browsing
contexts, app/window tags or HTML event attributes. An HTML width, height or
alignment is translated to CSS before the author's inline declarations.

`resolveUrl(href, kind)` resolves link and image destinations against the actual
source document's location. The optional `onLink` receives the resolved href
and consumes its click; otherwise the host handles the ordinary anchor.
Relative and fragment references, HTTP(S), mailto and telephone links are
activatable; other schemes retain their label without an active destination.
`resolveImage` receives the resolved image URL and returns an existing packed
`Resource` or live `ImageHandle`. The caller owns loading and lifetime.
Return `null` or `undefined` while loading, then rerender when the actual image
is available. Pending images emit no host image element; surrounding content
remains visible. Resolver results are evaluated again on every render, even
when the parsed document is cached.
Without it, `src` remains the resolved string: native ZX requires that string
to identify an image packed with the program, while a browser uses its normal
URL image loader. Native ZX does not fetch an HTTP URL or arbitrary file path
through an `img` string. Supply the actual image handle for dynamic READMEs.

Reuse decision: retain the existing BSD UI element builder and editor-line
renderer; call the public text grammar (the attributed MIT Marked C port and
CommonMark/GFM policy) and its neutral HTML fragment parser. No Markdown or
HTML grammar is copied into this component, and no browser or WebView is used
to render its native UI.
