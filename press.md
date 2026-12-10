# Tap and hold

`pressGesture` in `ui/press` tracks one captured primary pointer. Connect
`start(id, event, allowHold?)`, `move`, `release` and `cancel` to the target's
pointer handlers, and `click(id, event)` to its click handler. Render an
`onFrame={gesture.frame}` element while `gesture.active.value` is nonempty.

An unmoved release calls `tap`. A stationary press calls `hold` once after
600 milliseconds and consumes the release. Moving six pixels cancels both
actions; touch movement scrolls the document. Pointer cancellation calls
neither action. `allowHold=false` keeps an ordinary release tap even after a
long wait. Keyboard and accessibility clicks have detail zero and call `tap`;
pointer clicks do not repeat an action already handled on release.

Use stable target IDs. Cancel the gesture when its application context changes,
such as switching accounts, removing a target or navigating away. The C99
policy is shared by native and browser hosts; it uses host pointer capture and
the `scroll` module's existing document scrolling.

Set `scrollBy` in the options to direct touch movement into a constrained
scroll container, for example `pixels => scrollBy(pixels, "habit-list")`.
