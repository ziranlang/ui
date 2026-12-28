import { print } from "ziran";
import {
  composeView,
  createComposition,
  disposeComposition,
  emitBox,
  emitLinear,
  mutableState,
  readState,
  remember,
  writeState
} from "../composition.c";

function check(ok: boolean, message: string) {
  if (!ok) {
    throw new Error(message);
  }
}

function reject(options: any) {
  const root = createComposition(
    (s) => emitBox(s, "bad", options),
    () => {}
  );
  let rejected = false;
  try {
    composeView(root)();
  } catch {
    rejected = true;
  }
  disposeComposition(root);
  check(rejected, "invalid Box options");
}

export function main() {
  const text = mutableState("A");
  let renders = 0,
    created = 0,
    removed = 0;
  const stable = () => {
    renders++;
    return "B";
  };
  const root = createComposition(
    (scope) =>
      emitBox(scope, "outer", {
        content: (outer, receiver) => {
          check(outer !== scope && !!receiver, "Box scope");
          emitBox(outer, "decoration", {
            modifier: "width:24px;height:12px;background:red",
            nativeView: "CameraService/1/42"
          });
          emitBox(outer, "first", {
            content: (inner) => {
              check(outer !== inner, "nested scope");
              const id = remember(
                inner,
                "token",
                [],
                () => ++created,
                () => {
                  removed++;
                }
              );
              emitLinear(inner, "label", "row", {
                content: (row) => readState(row, text) + id
              });
            }
          });
          emitBox(outer, "second", { content: stable });
        }
      }),
    () => {}
  );
  const view = composeView(root);
  const box = view();
  const layers = box.children;
  check(layers.length === 3 && layers[0].children.length === 0, "empty decoration");
  check(
    layers[0].props.style.includes(
      "width:24px;height:12px;background:red;position:relative;grid-column:1;grid-row:1"
    ),
    "decoration size and placement"
  );
  check(
    layers[0].props.nativeView === "CameraService/1/42" &&
      !("nativeView" in layers[1].props),
    "native view name"
  );
  check(
    box.props.style.includes("align-items:start;justify-items:start"),
    "default alignment"
  );
  check(
    layers[1].children[0].children[0] === "A1" &&
      layers[2].children[0].children[0] === "B",
    "nested order"
  );
  writeState(text, "C");
  const updated = view();
  check(
    updated.children[1].children[0].children[0] === "C1" &&
      renders === 1 &&
      created === 1,
    "independent recomposition"
  );
  disposeComposition(root);
  check(removed === 1, "nested disposal");
  reject({ modifier: 12 });
  reject({ contentAlignment: "left" });
  reject({ nativeView: 42 });
  reject({ content: 42 });
  print("ZX Box composition passed");
}
