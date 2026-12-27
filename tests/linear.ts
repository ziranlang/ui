import { print } from "ziran";
import {
  composeView,
  createComposition,
  disposeComposition,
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

export function main() {
  const label = mutableState("Morning");
  let created = 0,
    removed = 0;
  const root = createComposition(
    (scope) =>
      emitLinear(scope, "card", "column", {
        modifier: "width:100%",
        verticalArrangement: 16,
        horizontalAlignment: "center",
        content: (outer, receiver) => {
          check(receiver.axis === "column", "column receiver");
          emitLinear(outer, "first", "row", {
            horizontalArrangement: "space-between",
            verticalAlignment: "end",
            content: (inner, row) => {
              const id = remember(
                inner,
                "id",
                [],
                () => ++created,
                () => {
                  removed++;
                }
              );
              return row.axis + id + readState(inner, label);
            }
          });
          emitLinear(outer, "last", "column", { content: () => "Sleep log" });
        }
      }),
    () => {}
  );
  const view = composeView(root);
  const card = view();
  check(
    card.props.style ===
      "display:flex;flex-direction:column;align-items:center;gap:16px;width:100%",
    "column styles"
  );
  const rows = card.children[0];
  check(
    rows.length === 2 &&
      rows[0].props.style ===
        "display:flex;flex-direction:row;align-items:flex-end;justify-content:space-between",
    "row styles"
  );
  check(
    rows[0].children[0] === "row1Morning" && rows[1].children[0] === "Sleep log",
    "child order"
  );
  writeState(label, "Evening");
  check(
    view().children[0][0].children[0] === "row1Evening" && created === 1,
    "retained row"
  );
  disposeComposition(root);
  check(removed === 1, "cleanup");
  const bad = createComposition(
    (scope) =>
      emitLinear(scope, "bad", "column", {
        horizontalAlignment: "space-around",
        content: () => null
      }),
    () => {}
  );
  let rejected = false;
  try {
    composeView(bad)();
  } catch {
    rejected = true;
  }
  check(rejected, "cross axis rejection");
  disposeComposition(bad);
  print("ZX linear layout passed");
}
