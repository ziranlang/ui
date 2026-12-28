import { print, signal } from "ziran";
import {
  composeView,
  createComposition,
  emitLinear,
  emitMaterial,
  mutableState
} from "../composition.c";

const place = mutableState(0);

/* A column without stretching holds a scrolling row of chips that needs more room. Each
 * chip keeps its label on one line, and the row stays inside the column. */
const root = createComposition(
  (scope) =>
    emitLinear(scope, "column", "column", {
      modifier: ";width:120px;background:#eeeeee",
      content: (column: any) => {
        emitLinear(column, "row", "row", {
          horizontalArrangement: 4,
          scroll: {
            state: place,
            horizontal: true,
            outer: "",
            inner: "",
            move: () => true
          },
          content: (row: any) => {
            for (let i = 0; i < 5; i++) {
              emitMaterial(row, "chip" + i, "filter", {
                selected: true,
                onClick: () => {},
                label: (slot: any) =>
                  emitMaterial(slot, "text", "text", { text: "60 min" })
              });
            }
          }
        });
      }
    }),
  () => {}
);

const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 8) {
    print("ready");
  }
  return frames.value < 10;
}

export default () => (
  <window title="Compose scroll row" w={200} h={200}>
    <div onFrame={frame} />
    <div style="width:100%;height:100%;background:#ffffff">{composeView(root)}</div>
  </window>
);
