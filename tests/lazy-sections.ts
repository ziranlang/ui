import { print } from "ziran";
import {
  composeLazyList,
  createComposition,
  composeView,
  disposeComposition,
  remember,
  mutableState,
  readState,
  writeState
} from "../composition.c";

function check(ok: boolean, message: string) {
  if (!ok) {
    throw new Error(message);
  }
}

export function main() {
  let mounted = [0, 1, 2, 1000002];
  let created = 0,
    keys = 0,
    types = 0,
    draws = 0;
  const alarms = mutableState<any[]>([7, "7"]);
  const render = (scope: any, value: any) => {
    draws++;
    const id = remember(scope, "id", [], () => ++created);
    return String(value) + "/" + String(id);
  };
  const root = createComposition(
    (scope: any) =>
      composeLazyList(
        scope,
        "list",
        { id: "sleep", rowHeight: 50, mountedRows: () => mounted },
        [
          { items: 1, render: () => "header" },
          {
            items: [],
            render: () => {
              throw new Error("empty section");
            }
          },
          {
            items: readState(scope, alarms),
            key: (value: any) => {
              keys++;
              return value;
            },
            contentType: () => {
              types++;
              return "alarm";
            },
            render
          },
          { items: 1000000, render }
        ]
      ),
    () => {}
  );
  const view = composeView(root);
  const rows = () => view().children[0]();
  const value = (r: any, i: number) => r[i].children[0][1].children[0];
  const first = rows();
  check(
    first.length === 5 &&
      value(first, 0) === "header" &&
      value(first, 1) === "7/1" &&
      value(first, 2) === "7/2" &&
      value(first, 3) === "999999/3",
    "section boundaries"
  );
  check(keys === 2 && types === 2 && draws === 3, "only mounted rows");
  rows();
  check(draws === 3, "clean rows");
  writeState(alarms, ["7", 7]);
  const moved = rows();
  check(
    value(moved, 1) === "7/2" && value(moved, 2) === "7/1" && draws === 3,
    "typed keys survive moves"
  );
  mounted = [1];
  rows();
  mounted = [1, 2];
  const again = rows();
  check(value(again, 0) === "7/2" && value(again, 1) === "7/4", "unmount cleanup");
  writeState(alarms, [7, 7]);
  let caught = false;
  try {
    rows();
  } catch (e) {
    caught = String(e).includes("Duplicate lazy list key");
  }
  check(caught, "duplicate keys");
  writeState(alarms, []);
  check(value(rows(), 0) === "0/5", "resized section after error");
  disposeComposition(root);
  print("ZX lazy sections passed");
}
