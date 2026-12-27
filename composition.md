# Retained UI composition

`composition.c` builds a ZX UI child binding with `composeView(root)`. Pass a
render function and a frame request callback to `createComposition`. Schedule
an evaluation on the next frame in that callback. Mount the binding once and
call `disposeComposition(root)` when the host removes it.

`composeGroup(scope, site, key, inputs, render)` gives its renderer a child
scope. Use stable call-site IDs, sibling keys for movable children, and a fresh
array of captured inputs. Unchanged groups reuse their previous elements.
`remember(scope, site, keys, init, dispose)` retains the initializer's value
until its keys change or the slot leaves composition. Repeated sites match in
encounter order. Put repeated movable slots inside keyed groups. Keys, inputs
and observable values use ZX value equality, with identity for objects.

`readState(scope, state)` subscribes the rendering group until its next render
or removal. Event handlers can use `readState(null, state)` without subscribing.
`writeState(state, value)` invalidates readers and their ancestors and requests
one frame per affected root. Render callbacks run synchronously.

Run `../../ziran run tests/composition.tsx` here. The test evaluates the actual
ZX bindings on TSX elements and checks cleanup and independent root lifetimes.

The implementation reuses the BSD-3-Clause UI value helpers in `components.h`
and the binding mechanism used by `ziran/react` at `684fb27`. React's hook
ordering and active frame are specific to React. Explicit parent scopes and
keyed slots allow independent composition trees without a global renderer.
