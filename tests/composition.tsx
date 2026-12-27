import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition,
  composeGroup,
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
  const order = mutableState(["a", "b"]);
  const generation = mutableState(0);
  const a = mutableState(10);
  const b = mutableState(20);
  const removed: number[] = [];
  let scheduled = 0;
  let allocated = 0;
  let draws = 0;
  const root = createComposition(
    (scope: any) => {
      const keys = readState(scope, order);
      const version = readState(scope, generation);
      return keys.map((key: string) =>
        composeGroup(scope, "row", key, [version], (row: any) => {
          draws++;
          const id = remember(
            row,
            "id",
            [version],
            () => ++allocated,
            (n: number) => removed.push(n)
          );
          const value = readState(row, key === "a" ? a : b);
          return <span id={String(id)}>{value}</span>;
        })
      );
    },
    () => {
      scheduled++;
    }
  );
  const view = composeView(root);
  const first = view();
  check(
    first[0].tag === "span" &&
      first[0].children[0]() === 10 &&
      first[1].props.id() === "2",
    "initial elements"
  );
  check(view() === first && draws === 2, "clean root");
  writeState(a, 10);
  check(scheduled === 0, "unchanged state");
  writeState(a, 11);
  writeState(a, 12);
  check(scheduled === 1, "coalescing");
  const changed = view();
  check(
    changed[0].children[0]() === 12 && changed[1] === first[1] && draws === 3,
    "selective redraw"
  );
  writeState(order, ["b", "a"]);
  const moved = view();
  check(
    moved[0] === first[1] && moved[1] === changed[0] && allocated === 2,
    "keyed move"
  );
  writeState(order, ["b"]);
  view();
  check(removed.join() === "1", "removed child");
  writeState(a, 13);
  check(scheduled === 3, "removed reader");
  writeState(generation, 1);
  check(view()[0].props.id() === "3" && removed.join() === "1,2", "remember keys");
  disposeComposition(root);
  disposeComposition(root);
  writeState(b, 21);
  check(
    view() === null && scheduled === 4 && removed.join() === "1,2,3",
    "root cleanup"
  );
  const selectA = mutableState(true);
  let requests = 0;
  const left = createComposition(
    (s: any) => {
      const selected = readState(s, selectA) ? a : b;
      return readState(s, selected) + readState(s, selected);
    },
    () => {
      requests++;
    }
  );
  const right = createComposition(
    (s: any) => readState(s, a),
    () => {
      requests++;
    }
  );
  const leftView = composeView(left);
  const rightView = composeView(right);
  check(leftView() === 26 && rightView() === 13, "shared state");
  writeState(a, 14);
  check(
    requests === 2 && leftView() === 28 && rightView() === 14,
    "one request per root"
  );
  writeState(selectA, false);
  check(leftView() === 42, "new subscription");
  disposeComposition(right);
  writeState(a, 15);
  check(requests === 3 && readState(null, a) === 15, "old subscription detached");
  writeState(b, 22);
  check(requests === 4 && leftView() === 44, "new subscription retained");
  disposeComposition(left);
  // Claim a later slot before the first, then consume a repeated site. A
  // lookup must never skip earlier unmatched slots or reuse a claimed one.
  let serial = 0;
  const keys = mutableState([1, 2, 1, 3]);
  const list = createComposition(
    (s: any) =>
      readState(s, keys).map((key: number) =>
        composeGroup(s, "item", key, [], (child: any) =>
          remember(child, "serial", [], () => ++serial)
        )
      ),
    () => {}
  );
  const items = composeView(list);
  check(items().join() === "1,2,3,4", "initial repeated sites");
  writeState(keys, [2, 1, 3, 1]);
  check(items().join() === "2,1,4,3", "noncontiguous claims");
  writeState(keys, [2, 1, 3, 1, 1]);
  check(items().join() === "2,1,4,3,5", "new repeated slot");
  disposeComposition(list);
  print("ZX composition passed");
}
