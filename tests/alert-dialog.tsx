import { print } from "ziran";
import {
  composeView,
  createComposition,
  disposeComposition,
  emitAlertDialog,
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
    (s) => emitAlertDialog(s, "bad", options),
    () => {}
  );
  let rejected = false;
  try {
    composeView(root)();
  } catch {
    rejected = true;
  }
  disposeComposition(root);
  check(rejected, "invalid dialog accepted");
}

export function main() {
  const visible = mutableState(true);
  const details = mutableState(true);
  const label = mutableState("Save");
  let created = 0,
    removed = 0,
    confirmed = 0,
    dismissed = 0,
    requests = 0;
  const token = (scope: any) =>
    remember(
      scope,
      "token",
      [],
      () => ++created,
      () => {
        removed++;
      }
    );
  const root = createComposition(
    (s) => {
      if (readState(s, visible)) {
        emitAlertDialog(s, "alarm", {
          onDismissRequest: () => {
            requests++;
            writeState(visible, false);
          },
          icon: () => "Bell",
          title: () => "Alarm",
          text: readState(s, details)
            ? (scope) =>
                emitLinear(scope, "body", "column", {
                  content: (inner) => "Details" + token(inner)
                })
            : undefined,
          dismissButton: () => (
            <button
              onClick={() => {
                dismissed++;
              }}
            >
              Cancel
            </button>
          ),
          confirmButton: (scope) => {
            const caption = readState(scope, label) + token(scope);
            return (
              <button
                onClick={() => {
                  confirmed++;
                }}
              >
                {caption}
              </button>
            );
          }
        });
      }
    },
    () => {}
  );
  const view = composeView(root);
  const dialog = view();
  check(
    dialog.tag === "dialog" &&
      dialog.props.open === true &&
      dialog.props["aria-modal"] === true &&
      dialog.props.closedby === "any",
    "native modal"
  );
  const body = dialog.children[0];
  check(
    body.length === 4 &&
      body[0].children[0] === "Bell" &&
      body[1].children[0] === "Alarm" &&
      body[2].children[0].children[0] === "Details1",
    "ordered slots and nested emissions"
  );
  const buttons = body[3].children[0];
  buttons[0].props.onClick();
  buttons[1].props.onClick();
  check(
    dismissed === 1 && confirmed === 1 && requests === 0,
    "independent button events"
  );
  writeState(details, false);
  writeState(label, "Update");
  const next = view();
  check(
    next.children[0][2].children[0][1].children[0]() === "Update2" &&
      created === 2 &&
      removed === 1,
    "retain confirm and dispose missing text"
  );
  next.props.onCancel();
  check(requests === 1 && view() === undefined && removed === 2, "dismiss and dispose");
  writeState(visible, true);
  view();
  disposeComposition(root);
  check(created === 3 && removed === 3, "fresh scope and final cleanup");
  reject({ onDismissRequest: () => {} });
  reject({ confirmButton: () => null });
  reject({ onDismissRequest: () => {}, confirmButton: () => null, title: "bad" });
  print("ZX alert dialog passed");
}
