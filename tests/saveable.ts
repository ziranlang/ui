import { print } from "ziran";
import {
  composeGroup,
  composeList,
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

function check(ok: boolean, issue: string) {
  if (!ok) {
    throw new Error(issue);
  }
}

export function main() {
  const generation = mutableState(0);
  let order = ["morning", "evening"];
  let calls = 0;
  let ordinary = 0;
  let frames = 0;
  let query: any;
  let page: any;
  let editing: any;
  let rows: any = {};
  const create = () =>
    createComposition(
      (scope) => {
        const id = readState(scope, generation);
        remember(scope, "ordinary", [], () => ++ordinary);
        page = rememberSaveableState(scope, "page", [], () => mutableState(0));
        editing = rememberSaveableState(scope, "editing", [], () =>
          mutableState<any>(7)
        );
        composeGroup(scope, "settings", null, [id], (child) => {
          query = rememberSaveableState(child, "query", [id], () => {
            calls++;
            return mutableState("");
          });
          return readState(child, query);
        });
        return composeList(scope, "alarms", {
          id: "alarms",
          count: () => 2,
          rowHeight: 60,
          mountedRows: () => [0, 1],
          rowKey: (i) => order[i],
          render: (row, i) => {
            const enabled = rememberSaveableState(row, "enabled", [], () =>
              mutableState(false)
            );
            rows[order[i]] = enabled;
            return String(readState(row, enabled));
          }
        });
      },
      () => {
        frames++;
      }
    );
  const before = create();
  composeView(before)().children[0]();
  writeState(query, "heart rate");
  writeState(page, 3);
  writeState(editing, null);
  writeState(rows.morning, true);
  const old = query;
  const saved = JSON.parse(JSON.stringify(saveComposition(before)));
  disposeComposition(before);
  order = ["evening", "morning"];
  rows = {};
  const after = create();
  const interrupted = create();
  restoreComposition(interrupted, saved);
  composeView(interrupted)();
  const beforeMeasure = saveComposition(interrupted);
  disposeComposition(interrupted);
  restoreComposition(after, beforeMeasure);
  const view = composeView(after);
  view().children[0]();
  check(
    readState(null, page) === 3 && readState(null, editing) === null,
    "number and null"
  );
  check(
    query !== old &&
      readState(null, query) === "heart rate" &&
      calls === 1 &&
      ordinary === 3,
    "restore only saved values"
  );
  check(
    readState(null, rows.morning) === true && readState(null, rows.evening) === false,
    "keyed alarm rows"
  );
  frames = 0;
  writeState(old, "stale");
  check(frames === 0 && readState(null, query) === "heart rate", "old readers removed");
  writeState(query, "new");
  check(Number(frames) === 1, "restored reader subscribed");
  view();
  writeState(generation, 1);
  view();
  check(calls === 2 && readState(null, query) === "", "changed inputs reset");
  let rejected = false;
  try {
    restoreComposition(after, saved);
  } catch {
    rejected = true;
  }
  check(rejected, "late restore");
  disposeComposition(after);
  const again = create();
  restoreComposition(again, saved);
  composeView(again)();
  check(readState(null, query) === "heart rate", "independent snapshot");
  writeState(query, { nested: true });
  rejected = false;
  try {
    saveComposition(again);
  } catch {
    rejected = true;
  }
  check(rejected, "unsupported object");
  const encoded = saveComposition(again, (value: any) => ({
    text: String(value.nested)
  }));
  const decoded = create();
  restoreComposition(decoded, JSON.parse(JSON.stringify(encoded)), (value: any) => ({
    nested: value.text === "true"
  }));
  composeView(decoded)();
  const nested: any = readState(null, query);
  check(nested.nested === true, "host encoding");
  disposeComposition(decoded);
  disposeComposition(again);
  print("ZX saveable composition passed");
}
