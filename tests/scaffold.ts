import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition,
  emitScaffold,
  emitLazyColumn,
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
  const visible = mutableState(true),
    label = mutableState("Sleep log");
  let created = 0,
    disposed = 0,
    frames = 0;
  const bottomBar = (s: any) => {
    const id = remember(
      s,
      "bar",
      [],
      () => ++created,
      () => {
        disposed++;
      }
    );
    return String(id) + readState(s, label);
  };
  const body = (scope: any, padding: any) => {
    emitLazyColumn(scope, "alarms", { scaffoldPadding: padding, modifier: "width:100%" }, [
      { items: 1, render: () => "Add alarm" }
    ]);
  };
  let edges: any;
  let top = 28;
  const root = createComposition(
    (s: any) =>
      emitScaffold(
        s,
        "home",
        {
          bottomBar: readState(s, visible) ? bottomBar : undefined,
          snackbarHost: () => "Saved",
          contentWindowInsets: { top: () => top, left: 4, right: 6, bottom: 19 }
        },
        body
      ),
    () => {
      frames++;
    },
    (site: string, options: any) => {
      edges = options.scaffoldPadding;
      return { id: site, rowHeight: 52, mountedRows: () => [0] };
    }
  );
  const view = composeView(root);
  const layers = () => view().children[0];
  const first = layers();
  check(
    first.length === 3 &&
      first[0].props.id === "alarms" &&
      first[1].children[0] === "1Sleep log" &&
      first[2].children[0] === "Saved",
    "layer order"
  );
  check(
    edges.top() === 28 &&
      edges.left === 4 &&
      edges.right === 6 &&
      typeof edges.bottom === "function",
    "bar measurement binding"
  );
  check(
    first[0].children[0]()[0].children[0][1].children[0] === "Add alarm",
    "nested list"
  );
  writeState(label, "Tonight");
  check(
    frames === 1 && layers()[1].children[0] === "1Tonight" && created === 1,
    "bar update"
  );
  writeState(visible, false);
  const hidden = layers();
  check(
    hidden.length === 2 &&
      disposed === 1 &&
      edges.bottom === 19 &&
      hidden[0].props.style() === "width:100%;padding:28px 6px 19px 4px" &&
      hidden[1].props.style().includes("bottom:19px"),
    "bar removal and insets"
  );
  top = 33;
  check(
    hidden[0].props.style() === "width:100%;padding:33px 6px 19px 4px",
    "live inset changed without recomposition"
  );
  writeState(label, "Alarms");
  check(frames === 2, "removed bar still observing");
  writeState(visible, true);
  check(layers()[1].children[0] === "2Alarms", "new bar");
  disposeComposition(root);
  check(disposed === 2, "cleanup");
  print("ZX scaffold slots passed");
}
