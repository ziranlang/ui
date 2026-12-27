import { print } from "ziran";
import {
  composeView,
  createComposition,
  disposeComposition,
  emitFlowRow,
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
    (scope) => emitFlowRow(scope, "bad", options),
    () => {}
  );
  let rejected = false;
  try {
    composeView(root)();
  } catch {
    rejected = true;
  }
  disposeComposition(root);
  check(rejected, "invalid FlowRow options");
}

export function main() {
  const label = mutableState("Walk");
  let row: any = null,
    flow: any = null,
    created = 0;
  const root = createComposition(
    (scope) => {
      emitLinear(scope, "row", "row", {
        content: (_, receiver) => {
          row = receiver;
          return "Alarm";
        }
      });
      emitFlowRow(scope, "chips", {
        modifier: "width:100%",
        horizontalArrangement: 6,
        content: (inner, receiver) => {
          check(receiver !== row && receiver != null, "distinct receiver");
          check(flow === null || flow === receiver, "stable receiver");
          flow = receiver;
          const id = remember(inner, "id", [], () => ++created);
          return readState(inner, label) + id;
        }
      });
    },
    () => {}
  );
  const view = composeView(root);
  const nodes = view();
  check(nodes.length === 2 && nodes[1].children[0] === "Walk1", "flow content");
  check(
    nodes[1].props.style ===
      "display:flex;flex-direction:row;flex-wrap:wrap;align-items:flex-start;column-gap:6px;align-content:flex-start;width:100%",
    "chip spacing and defaults"
  );
  writeState(label, "Scan");
  check(view()[1].children[0] === "Scan1" && created === 1, "retained content");
  disposeComposition(root);
  reject({});
  reject({ horizontalArrangement: -1, content: () => null });
  reject({ verticalArrangement: -1, content: () => null });
  reject({ itemVerticalAlignment: "space-between", content: () => null });
  print("ZX FlowRow passed");
}
