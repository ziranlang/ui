import { print, signal } from "ziran";
import { composeView, createComposition, emitAlertDialog } from "../composition.c";

const root = createComposition(
  (scope) =>
    emitAlertDialog(scope, "dialog", {
      onDismissRequest: () => {},
      confirmButton: () => <div style="width:20px;height:20px" />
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
  <window title="Compose dialog dim" w={200} h={200}>
    <div onFrame={frame} />
    <div style="width:100%;height:100%;background:#ffffff">{composeView(root)}</div>
  </window>
);
