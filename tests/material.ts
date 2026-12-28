import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition,
  emitMaterial,
  emitButton,
  materialValue,
  mutableState,
  readState,
  writeState,
  remember
} from "../composition.c";

function check(ok: boolean, message: string) {
  if (!ok) {
    throw new Error(message);
  }
}

export function main() {
  const scheme = mutableState({ surface: 0xff171f39, primary: 0xffc5baff });
  let created = 0,
    pressed = 0;
  const title = (s: any) =>
    materialValue(s, "colorScheme").primary +
    ":" +
    remember(s, "id", [], () => ++created);
  const list = (s: any, r: any) => {
    check(r.axis === "column", "column scope");
    emitMaterial(s, "list", "list-item", {
      leadingContent: () => "L",
      overlineContent: () => "O",
      headlineContent: title,
      supportingContent: () => "S",
      trailingContent: (e) =>
        emitButton(e, "tap", "filled", {
          onClick: () => {
            pressed++;
          },
          content: () => "T"
        })
    });
  };
  const card = (s: any) => emitMaterial(s, "card", "card", { content: list });
  const inner = (s: any) =>
    emitMaterial(s, "inner", "theme", { shapes: { medium: 18 }, content: card });
  const surface = (s: any) =>
    emitMaterial(s, "panel", "surface", { modifier: "width:100%", content: inner });
  const root = createComposition(
    (s) => {
      emitMaterial(s, "outer", "theme", {
        colorScheme: readState(s, scheme),
        content: surface
      });
      check(materialValue(s, "colorScheme") === undefined, "theme leaked");
    },
    () => {}
  );
  const view = composeView(root);
  const panel = view();
  check(
    panel.props.style.includes("rgba(23,31,57,1)") &&
      panel.props.style.includes("width:100%"),
    "surface style"
  );
  const item = panel.children[0];
  check(item.props.style.includes("border-radius:18px"), "shape");
  const cells = item.children[0].children;
  check(
    cells[0].children[0] === "L" &&
      cells[1].children[0].children[0] === "O" &&
      cells[1].children[2].children[0] === "S",
    "slot order"
  );
  const button = cells[2].children[0];
  check(button.props.style.includes("rgba(197,186,255,1)"), "button color");
  button.props.onClick();
  check(pressed === 1, "click");
  writeState(scheme, { surface: 0xff0a1023, primary: 0xff8de5d3 });
  const updated = view().children[0].children[0].children;
  check(
    updated[1].children[1].children[0] === 0xff8de5d3 + ":1" && created === 1,
    "theme changed without losing state"
  );
  check(
    updated[2].children[0].props.style.includes("rgba(141,229,211,1)"),
    "updated action"
  );
  disposeComposition(root);
  const snack = createComposition(
    (s) =>
      emitMaterial(s, "saved", "snackbar", {
        text: "Saved",
        trailingContent: (slot) =>
          emitButton(slot, "undo", "text", {
            onClick: () => {
              pressed++;
            },
            content: () => "Undo"
          })
      }),
    () => {}
  );
  const bar = composeView(snack)().children[0];
  const undo = bar.children[1].children[0];
  check(
    bar.children[0].children[0] === "Saved" && undo.children[0] === "Undo",
    "snackbar slots"
  );
  const before = pressed;
  undo.props.onClick();
  check(pressed === before + 1, "snackbar action");
  disposeComposition(snack);
  print("Material composition passed");
}
