import { print } from "ziran";
import {
  composeKeyed,
  composeGroup,
  composeView,
  createComposition,
  disposeComposition,
  mutableState,
  readState,
  remember,
  rememberSaveableState,
  restoreComposition,
  saveComposition,
  writeState
} from "../composition.c";

function check(actual: string, expected: string) {
  if (actual !== expected) throw new Error(actual + " != " + expected);
}
export function main() {
  const generation = mutableState(0);
  let keys: any[][] = [
    [1, 2],
    [1, 3],
    [1, 2],
    ["1", 2],
    [1, 2, null]
  ];
  let made = 0,
    removed = 0;
  const root = () =>
    createComposition(
      (s) => {
        readState(s, generation);
        return keys
          .map((key) =>
            composeKeyed(s, "night", key, (child) => {
              remember(
                child,
                "life",
                [],
                () => 0,
                () => {
                  removed++;
                }
              );
              const cell = rememberSaveableState(child, "draft", [], () =>
                mutableState(++made)
              );
              return readState(child, cell);
            })
          )
          .join();
      },
      () => {}
    );
  const first = root(),
    view = composeView(first);
  check(view(), "1,2,3,4,5");
  keys[0][1] = 9;
  keys = [
    [1, 3],
    [1, 2],
    [1, 2, null],
    ["1", 2],
    [1, 2]
  ];
  writeState(generation, 1);
  check(view(), "2,1,5,4,3");
  const snapshot: any = saveComposition(first);
  const saved = JSON.parse(JSON.stringify(snapshot));
  snapshot[0][1][0] = 777;
  writeState(generation, 9);
  check(view(), "2,1,5,4,3");
  disposeComposition(first);
  check(String(removed), "5");
  keys = [
    [1, 2],
    [1, 3],
    [1, 4]
  ];
  const second = root();
  restoreComposition(second, saved);
  const restored = composeView(second);
  check(restored(), "1,2,6");
  keys = [[1, 4]];
  writeState(generation, 2);
  check(restored(), "6");
  check(String(removed), "7");
  disposeComposition(second);
  const identity = createComposition(
    (s) => {
      readState(s, generation);
      return composeGroup(s, "rows", [1, 2], [], (child) =>
        remember(child, "n", [], () => ++made)
      );
    },
    () => {}
  );
  const current = composeView(identity);
  check(String(current()), "7");
  writeState(generation, 3);
  check(String(current()), "8");
  disposeComposition(identity);
  print("Key tuples passed");
}
