# RichEditor Backspace

Run `../../ziran run benchmarks/backspace.ts` from `modules/ui`. The ZX program
pastes through the bound field, dispatches Backspace and supplies the native
replacement and selection. It calls the editor render callback when the input
handler requests layout. The timer includes the exact source checks. It excludes
initial paste, host painting, physical keyboard and IME latency. The headless
runner uses the editor’s 600 px width when bounds are unavailable.

Run `../../ziran run benchmarks/input-hints.ts` for the Breeze input reproduction.
It pastes the same 48 paragraphs, including the empty trailing block, and sends
the same 80 character replacements. It reports the zero-based samples that
withhold `nativeTextOnly`, checks synchronous publication of the full source,
selection, all undo/redo steps, blur and multiline structure. Its controlled
cached widths of 340 and 600 px are headless inputs, not device measurements.
Hint counts are diagnostic; this exercise does not measure host tree refreshes,
actual glyph wrapping, IME latency or wall time.

### Input hint reproduction checkpoint

The focused headless checks passed with RichEditor source SHA-256
`5c11aa085f8c9b0c9917ac7e2254318b9cf2c40fea9b49715855fa49d7cb70cf` and
input exercise SHA-256
`2b9aafd292a5a1f961eda774e94ad0e0e0417adf80e6b5570a79124db2d5e235`.
Managed command `94f960ca727fd50421de5c63805ea126a813` ran the input exercise,
`tests/line-deletion.ts` and `benchmarks/backspace.ts` serially with one build
job. All exited successfully. The four executed source files had identical
pre/post hashes. Formatting and diff checks also passed.

| Controlled cached width | Active field after paste | Field UTF-16 units | Undo / redo entries | Withheld samples |
| --- | ---: | ---: | --- | --- |
| 340 px | 96 | 0 | 1 / 0 | 0, 33, 66 |
| 600 px | 96 | 0 | 1 / 0 | 0, 62 |

Both widths passed exact full-source preservation, synchronous publication,
selection, all 80 undo/redo steps, undoing the initial paste, blur and multiline
structure checks. The related suites passed LF/CRLF joins, long mixed joins,
styled selection/composition, undo/redo and preview transitions.

The empty-field guard explains the first withheld hint even though paste has
already created history. The controlled 340 px result does **not** exactly match
Breeze's native trace at samples 0, 33 and 67. Exact native cached width and
module guard instrumentation are still needed to attribute the later native
refreshes. These checks do not demonstrate that native lag has been fixed.

Each numeric row reports preceding lines, styled prefix, bold body, preview
callback enabled, deletions, elapsed milliseconds and render count. The styled
body has 4,825 UTF-16 units after the bold label and link. The preview callback
checks for an image prefix. Separate checks toggle an actual image preview,
exercise shifted callbacks, selection and composition replacements, and check
undo and redo.

## Unreleased

Local ZX samples on the same desktop. Baseline `d63f7cf` used the bounds
capability check to run headless. Numbers below are totals for each batch.

| Workload | Before | After | Editor renders before → after |
| --- | ---: | ---: | ---: |
| 24 plain deletes after 500 lines | 3 ms | 3 ms | 1 → 1 |
| 24 deletes in one styled paragraph | 593 ms | 1 ms | 24 → 0 |
| 240 deletes after 500 lines and a styled prefix | 6,615 ms | 19 ms | 240 → 4 |
| 240 deletes inside bold after 500 lines | 7,108 ms | 19 ms | 240 → 4 |
| 24 trailing empty block joins after 500 lines | 63 ms | 17 ms | 24 → 24 |

The bold case with the preview callback enabled took 17 ms and four renders.
Timings vary with machine load. Runs below one millisecond can print zero.

## Component value checks

From the SDK root, run `sh tools/native-env tools/private-app build/ziran-compile run modules/ui/benchmarks/value-checks.ts` on a private display.
Each sample evaluates 22,000 values, including 2,000 counted callbacks. The
individual results and the checksum of 341,000 must match. Reading ordinary
value tags directly reduced the local desktop median from 7 ms to 3 ms over
seven samples. The React Native `native-styles.ts` benchmark on React dd491c4
went from 39 ms to 27 ms over nine samples of 1,200 tiles. These timings
measure component work and exclude layout and display presentation.
