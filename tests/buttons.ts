import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition,
  emitButton,
  mutableState,
  readState,
  writeState,
  remember
} from "../composition.c";

function check(ok: boolean, label: string) {
  if (!ok) {
    throw new Error(label);
  }
}

export function main() {
  const active = mutableState(false);
  let called = 0,
    created = 0;
  const root = createComposition(
    (s) => {
      const enabled = readState(s, active);
      for (const variant of ["text", "filled", "tonal", "outlined"]) {
        emitButton(s, variant, variant, {
          onClick: () => {
            called++;
          },
          enabled,
          shape: 16,
          contentPadding: 4,
          modifier: variant === "filled" ? "flex-grow:1;flex-basis:0px" : "width:100%",
          colors: {
            containerColor: 0xffc5baff,
            contentColor: 0xff0a1023,
            disabledContainerColor: 0x008de5d3
          },
          content: (scope, receiver) => {
            check(receiver.axis === "row", "Button content must receive a RowScope");
            return variant + remember(scope, "content", [], () => ++created);
          }
        });
      }
    },
    () => {}
  );
  const view = composeView(root);
  const disabled = view();
  check(
    disabled.length === 4 && created === 4 && called === 0,
    "Initial button composition"
  );
  for (const node of disabled) {
    check(
      node.tag === "button" &&
        node.props.disabled === true &&
        node.props.onClick === undefined,
      "Disabled button action"
    );
    check(
      node.props.style.includes("background:rgba(141,229,211,0)"),
      "Disabled alpha"
    );
  }
  writeState(active, true);
  const enabled = view();
  check(created === 4 && called === 0, "Content state and deferred click");
  for (let i = 0; i < 4; i++) {
    const node = enabled[i];
    check(node.children[0] === disabled[i].children[0], "Retained content");
    check(
      !node.props.disabled &&
        node.props.style.includes("color:rgba(10,16,35,1)") &&
        node.props.style.includes("background:rgba(197,186,255,1)"),
      "Enabled colors"
    );
    check(
      node.props.style.includes("border-radius:16px;padding:4px") &&
        (i === 1
          ? node.props.style.includes("min-width:0;") &&
            node.props.style.endsWith("flex-grow:1;flex-basis:0px")
          : node.props.style.includes("min-width:58px;") &&
            node.props.style.endsWith("width:100%")),
      "Button dimensions"
    );
    node.props.onClick();
  }
  check(called === 4, "One click per button");
  disposeComposition(root);
  print("Material buttons passed");
}
