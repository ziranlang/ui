# RichEditor Backspace

Run `../../ziran run benchmarks/backspace.ts` from `modules/ui`. The ZX program
pastes through the bound field, dispatches Backspace and supplies the native
replacement and selection. It calls the editor render callback when the input
handler requests layout. The timer includes the exact source checks. It excludes
initial paste, host painting, physical keyboard and IME latency. The headless
runner uses the editor’s 600 px width when bounds are unavailable.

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
