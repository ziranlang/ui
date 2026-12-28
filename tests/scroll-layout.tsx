import { print, signal } from "ziran";
import {
  composeView,
  createComposition,
  emitBox,
  emitLinear,
  mutableState
} from "../composition.c";

/* Two scrolling columns arrange their content in the center. The first fits
 * its viewport. The second is taller and starts at the top. */
const states = [mutableState(0), mutableState(0)];
const root = createComposition(
  (scope) => {
    states.forEach((state, index) =>
      emitLinear(scope, "column" + index, "column", {
        verticalArrangement: "center",
        horizontalAlignment: "center",
        modifier: "",
        scroll: {
          outer:
            "position:absolute;top:0;left:" +
            index * 100 +
            "px;width:100px;height:120px;background:#112233",
          state,
          horizontal: false,
          move: () => true,
          inner: "padding:0 0 " + index * 300 + "px 0"
        },
        content: (column) => {
          emitBox(column, "mark" + index, {
            modifier: "width:20px;height:20px;background:#ff0000",
            content: () => {}
          });
        }
      })
    );
  },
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
  <window title="Compose scroll layout" w={320} h={240}>
    <div onFrame={frame} />
    <div style="position:absolute;left:0;top:0;width:320px;height:240px">
      {composeView(root)}
    </div>
  </window>
);
