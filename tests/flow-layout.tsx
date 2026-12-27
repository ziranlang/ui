import { print, signal } from "ziran";
import { composeView, createComposition, emitBox, emitFlowRow } from "../composition.c";

const root = createComposition(
  (scope) => {
    emitFlowRow(scope, "chips", {
      modifier: "width:100%;background:#112233",
      horizontalArrangement: 6,
      verticalArrangement: 9,
      itemVerticalAlignment: "center",
      content: (row) => {
        emitBox(row, "one", { modifier: "width:50px;height:14px;background:red" });
        emitBox(row, "two", { modifier: "width:64px;height:30px;background:lime" });
        emitBox(row, "three", { modifier: "width:70px;height:22px;background:blue" });
        emitBox(row, "four", { modifier: "width:42px;height:10px;background:yellow" });
      }
    });
    emitFlowRow(scope, "controls", {
      modifier: "width:100%;height:80px;background:#112233",
      horizontalArrangement: "space-between",
      verticalArrangement: "space-between",
      itemVerticalAlignment: "end",
      content: (row) => {
        emitBox(row, "earlier", { modifier: "width:40px;height:18px;background:red" });
        emitBox(row, "later", { modifier: "width:54px;height:28px;background:lime" });
        emitBox(row, "hide", { modifier: "width:80px;height:24px;background:blue" });
      }
    });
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
  <window title="Compose FlowRow layout" w={320} h={240}>
    <div onFrame={frame} />
    <div style="position:absolute;left:0;top:0;width:120px;background:#ffffff">
      {composeView(root)}
    </div>
  </window>
);
