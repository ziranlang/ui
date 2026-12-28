import { print, signal } from "ziran";
import { composeView, createComposition, emitMaterial } from "../composition.c";

const root = createComposition(
  (scope) => {
    emitMaterial(scope, "slider", "slider", {
      value: 0.5,
      onValueChange: () => {}
    });
    emitMaterial(scope, "steps", "slider", {
      value: 0,
      valueRange: [0, 4],
      steps: 3,
      onValueChange: () => {}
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
  <window title="Compose slider" w={200} h={200}>
    <div onFrame={frame} />
    <div style="width:100%;height:100%;background:#ffffff">{composeView(root)}</div>
  </window>
);
