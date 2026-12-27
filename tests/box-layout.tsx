import { print, signal } from "ziran";
import { composeView, createComposition, emitBox } from "../composition.c";

const root = createComposition(
  (scope) => {
    emitBox(scope, "surface", {
      modifier: "width:200px;height:120px;background:#112233",
      contentAlignment: "center",
      content: (outer) => {
        emitBox(outer, "back", {
          modifier: "width:100%;height:80px;background:#ff0000"
        });
        emitBox(outer, "wrap", {
          modifier: "background:#00ff00",
          contentAlignment: "center-start",
          content: (wrap) => {
            emitBox(wrap, "width", {
              modifier: "width:80px;height:4px;background:#ffff00"
            });
            emitBox(wrap, "front", {
              modifier: "width:20px;height:60px",
              contentAlignment: "bottom-start",
              content: (inner) => {
                emitBox(inner, "mark", {
                  modifier: "width:20px;height:16px;background:#0000ff"
                });
              }
            });
          }
        });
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
  <window title="Compose Box layout" w={320} h={240}>
    <div onFrame={frame} />
    <div style="position:absolute;left:0;top:0;width:320px;height:240px">
      {composeView(root)}
    </div>
  </window>
);
