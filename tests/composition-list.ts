import { print } from "ziran";
import {
  createComposition,
  composeView,
  composeList,
  disposeComposition,
  readState,
  writeState,
  mutableState,
  remember
} from "../composition.c";

function check(ok: boolean, issue: string) {
  if (!ok) {
    throw new Error(issue);
  }
}

export function main() {
  let mounted = [1, 0];
  let ids = ["a", "b", "c"];
  let draws = 0;
  let frames = 0;
  let keys = 0;
  let created = 0;
  const removed: number[] = [];
  const counts = [mutableState(1), mutableState(2), mutableState(3)];
  const render = (row: any, index: number) => {
    draws++;
    const id = remember(
      row,
      "id",
      [],
      () => ++created,
      (n: number) => removed.push(n)
    );
    return String(id) + "/" + String(readState(row, counts[index]));
  };
  const show = mutableState(true);
  const root = createComposition(
    (s: any) =>
      readState(s, show)
        ? composeList(s, "alarms", {
            id: "alarms",
            count: () => ids.length,
            rowHeight: 60,
            mountedRows: () => mounted,
            rowKey: (i: number) => {
              keys++;
              return ids[i];
            },
            render
          })
        : null,
    () => {
      frames++;
    }
  );
  const view = composeView(root);
  const window = () => view().children[0]();
  const value = (rows: any, i: number) => rows[i].children[0][1].children[0];
  const first = view().children[0];
  let rows = first();
  check(
    rows.length === 3 &&
      value(rows, 0) === "1/1" &&
      value(rows, 1) === "2/2" &&
      keys === 2,
    "initial rows"
  );
  window();
  check(draws === 2, "clean rows");
  writeState(counts[0], 7);
  writeState(counts[0], 8);
  rows = window();
  check(frames === 1 && draws === 3 && value(rows, 0) === "1/8", "selective redraw");
  check(first().length === 0, "obsolete window");
  ids = ["b", "a", "c"];
  rows = window();
  check(
    value(rows, 0) === "2/8" && value(rows, 1) === "1/2" && created === 2,
    "keyed movement"
  );
  mounted = [1, 2];
  rows = window();
  check(removed.join() === "2" && value(rows, 1) === "3/3", "scroll cleanup");
  writeState(counts[0], 9);
  check(frames === 1, "unmounted subscription");
  const old = view().children[0];
  writeState(show, false);
  check(
    view() === null && removed.join() === "2,3,1" && old().length === 0,
    "removed list"
  );
  writeState(counts[1], 4);
  check(frames === 2, "disposed subscription");
  disposeComposition(root);
  print("ZX mounted composition passed");
}
