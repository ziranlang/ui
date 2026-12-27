import { print } from "ziran";
import {
  composeGroup,
  createComposition,
  composeView,
  disposeComposition,
  emitLazyColumn,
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
  let layouts = 0;
  const active = mutableState(true);
  const revision = mutableState(0);
  const render = (s: any) => {
    emitLazyColumn(s, "alarms", { padding: 16 }, [
      { items: [4, 9], render: (_row: any, n: number) => n }
    ]);
    emitLazyColumn(s, "log", { padding: 8 }, [{ items: 1, render: () => "log" }]);
  };
  const root = createComposition(
    (s: any) => {
      readState(s, revision);
      if (readState(s, active)) {
        composeGroup(s, "nested", null, [], render);
      }
    },
    () => {},
    (site: string, options: any, sections: any[]) => {
      layouts++;
      check(
        sections.length === 1 && options.padding === (site === "alarms" ? 16 : 8),
        "layout arguments"
      );
      return {
        id: site,
        rowHeight: () => (site === "alarms" ? [40, 82] : [52]),
        mountedRows: () => [0, 1]
      };
    }
  );
  const view = composeView(root);
  const first = view();
  check(
    layouts === 2 &&
      first.length === 2 &&
      first[0].props.id === "alarms" &&
      first[1].props.id === "log",
    "ordered nodes"
  );
  const window = first[0].children[0];
  check(window()[1].children[0][1].children[0] === 9, "row content");
  writeState(revision, 1);
  const next = view();
  check(
    next[0] === first[0] && next[1] === first[1] && layouts === 2,
    "skipped group replay"
  );
  writeState(active, false);
  check(view() === undefined && window().length === 0, "remove emitted list");
  disposeComposition(root);
  const missing = createComposition(render, () => {});
  let error = false;
  try {
    composeView(missing)();
  } catch (e) {
    error = String(e).includes("layout provider");
  }
  check(error, "missing layout provider");
  disposeComposition(missing);
  print("ZX lazy layout passed");
}
