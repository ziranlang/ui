# Changelog

## [Unreleased]

- Compose dialogs, switches, navigation labels and text slots use Material sizes, type styles and colors. Tall dialogs use the full height of the window and scroll while their buttons stay visible. A host can encode and decode saved values that are not plain data. Dialogs dim the window behind them. Sliders have a thick track, an upright handle and dots for steps. Filter chips, outlined buttons and fields follow the theme's outline color, and chips its small shape. `setFontScale` scales Compose text and fields to the reader's font size. Short content can center in a scrolling column. Compose layers keep their paint order, and rows with weighted children fill the available width. Material alert dialogs fit their content between 280 and 560 pixels. Outlined fields raise their label into the outline and highlight it while edited, and a press anywhere in the box edits the text. Buttons take at least 48 pixels of height in a layout. Alert dialogs open without a keyboard.
- Compose cards support corner-to-corner gradients, and canvases fill circles with radial gradients.
- Compose images display bundled bitmaps with sizing, alignment and alternative text. Snackbars show queued messages in theme colors.
- Scrolling lists follow scaffold bar heights and keep their own background and size. They measure their own rows, jump to an item and restore each list’s position.
- Material checkboxes can handle changes directly or leave activation to a toggleable row.
- Determinate progress bars display themed tracks and expose their current value and control state to assistive technology.
- Compose charts accept taps and horizontal drags while allowing vertical scrolling.
- Compose rows that scroll sideways stay inside their column and keep each child whole. Compose rows and columns retain independent scroll positions and keep content padding inside the scrolling area.
- Clickable Compose rows, columns and boxes expose accessible labels and selection state.
- Each Compose screen keeps its own host context across redraws.
- Compose draws measured charts, styled text, navigation, filter chips, switches and sliders. Box overlays stay within their parent.
- Compose supports vector icons, icon buttons, horizontal dividers, colored chart bars and accessible labels.
- Compose effects start after successful rendering and clean up on key changes or removal. Resume effects also stop when the activity pauses. Hosts learn when a change came from an effect, so its frame isn’t lost.
- Material surfaces, cards and list items inherit scoped colors and shapes.
- FlowRow wraps items to fit the available width and spaces each line independently.
- Outlined fields keep drafts across password reveal and support multiline input.
- Material buttons disable actions and preserve their content when enabled again.
- Alert dialogs retain their content and actions while open and handle Back, Escape and outside presses.

- Rows and columns space nested content independently. Boxes overlay children in order with two-axis alignment.

- Compositions keep saved fields with the correct row after reordering or screen recreation, including rows identified by multiple keys.

- Scaffolds keep bar state, pass measured padding to content and place snackbars above the bottom bar.

- Compositions retain nested list layouts. Virtual lists mix single rows, collections and indexed ranges, keep state when rows move and release it when rows leave the mounted window.

- Labels can share a minimum column width and skip an extra layout when they fit.

- Large lists spend less time checking component properties and evaluating bindings.
- Fixed and variable height lists can supply their mounted rows directly and keep scroll prediction within the prepared rows.

- `closedby` says what closes a `Dialog`: `"closerequest"` leaves out a press beside it, `"none"` also Escape and Back.

- An app can answer a press on a rendered block itself (`onBlockPress`), and take the cursor out of a document (`"leave"`).

- A document that starts with a picture shows no source text when it opens.

- A block inserted before anybody placed the cursor goes to the end.

- Long dialogs stay inside the screen, and dialog titles are easy to read.

- Editor links and time-picker labels use the readable accent color.

- Full-page RichEditor no longer builds the page twice when it appears or resizes.

- Preserve RichEditor block and UTF-16 selection during controlled source
  updates, including revealed Markdown and shorter replacement text.

- Add a headless Breeze input-hint reproduction with full-source, selection,
  undo/redo and multiline checks; record the distinction from native tracing.

- Pin `scroll f74fd184`.

- Pin `scroll c498650c`, `time 7639f7bc`.
