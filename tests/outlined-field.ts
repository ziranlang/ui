import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition,
  emitOutlinedField,
  mutableState,
  readState,
  writeState,
  remember
} from "../composition.c";

function check(ok: boolean, label: string) {
  if (!ok) {
    throw new Error(label);
  }
}

function editor(field: any) {
  const row = field.children[0];
  const center = row.children[1];
  return center.children[center.children.length - 1];
}

/* The pieces of the outline: its start, the label's part and the end. */
function outline(field: any) {
  const row = field.children[0];
  return row.children[row.children.length - 1].children;
}

export function main() {
  const draft = mutableState("");
  const reveal = mutableState(false);
  let created = 0,
    edits = 0;
  const root = createComposition(
    (s) => {
      const value = readState(s, draft);
      const visible = readState(s, reveal);
      emitOutlinedField(s, "webhook", {
        value,
        onValueChange: (next) => {
          edits++;
          writeState(draft, next);
        },
        singleLine: true,
        modifier: "width:100%",
        keyboardOptions: "password",
        visualTransformation: visible ? "none" : "password",
        label: (child) => remember(child, "slot", [], () => ++created),
        leadingIcon: (child) => remember(child, "slot", [], () => ++created),
        placeholder: () => "HTTPS URL",
        trailingIcon: (child) => remember(child, "slot", [], () => ++created),
        supportingText: (child) => remember(child, "slot", [], () => ++created),
        isError: !visible
      });
      const keyboards = [
        "text",
        "ascii",
        "number",
        "password",
        "number-password",
        "uri",
        "email",
        "phone",
        "decimal"
      ] as const;
      for (const keyboardOptions of keyboards) {
        emitOutlinedField(s, "diary", {
          value,
          onValueChange: () => {
            edits++;
          },
          keyboardOptions,
          minLines: 3,
          maxLines: 4,
          enabled: keyboardOptions !== "text",
          readOnly: keyboardOptions === "ascii",
          trailingIcon: null
        });
      }
    },
    () => {}
  );
  const view = composeView(root);
  const first = view();
  const input = editor(first[0]);
  check(
    input.tag === "input" &&
      input.props.type === "password" &&
      input.props["aria-invalid"] === true &&
      outline(first[0])[0].props.style.includes("#b3261e"),
    "Masked error field"
  );
  check(
    first[0].props.style.endsWith("width:100%") &&
      first[0].children[0].children[1].children.length === 1 &&
      !outline(first[0])[1].props.style.includes("border-top:none"),
    "Modifier and resting label"
  );
  check(outline(first[1]).length === 2, "An outline without a label is closed");
  input.props.onFocus();
  const focused = view()[0];
  check(
    focused.children[0].children[1].children[0].children[0] === "HTTPS URL" &&
      outline(focused)[1].props.style.includes("border-top:none") &&
      outline(focused)[0].props.style.includes("border:2px"),
    "Focus raises the label over the hint"
  );
  editor(focused).props.onBlur();
  check(
    !outline(view()[0])[1].props.style.includes("border-top:none"),
    "An empty field takes its label back"
  );
  check(created === 4 && edits === 0, "Deferred edits and slots");
  const modes = [
    "text",
    "text",
    "numeric",
    "text",
    "numeric",
    "url",
    "email",
    "tel",
    "decimal"
  ];
  for (let i = 0; i < modes.length; i++) {
    const field = first[i + 1].children[0].children[0].children[0];
    check(
      field.tag === "textarea" &&
        field.props.rows === 3 &&
        field.props.inputMode === modes[i] &&
        field.props.type === "text",
      "Keyboard and minimum lines"
    );
    check((field.props.onInput === undefined) === i < 2, "Guarded input");
    check(
      field.props.disabled === (i === 0) && field.props.readOnly === (i === 1),
      "Editor flags"
    );
    if (i > 0) {
      check(
        field.props.id !== first[i].children[0].children[0].children[0].props.id,
        "Distinct repeated site"
      );
    }
  }
  input.props.onInput("sëcret🔒");
  const second = view();
  check(
    edits === 1 &&
      editor(second[0]).props.value === "sëcret🔒" &&
      editor(second[0]).props.type === "password",
    "Raw input under mask"
  );
  check(
    second[0].children[0].children[1].children.length === 1 &&
      outline(second[0])[1].props.style.includes("border-top:none") &&
      editor(second[0]).props.id === input.props.id,
    "Stable editor without hint"
  );
  writeState(reveal, true);
  const third = view();
  check(
    editor(third[0]).props.type === "text" &&
      editor(third[0]).props.value === "sëcret🔒" &&
      created === 4,
    "Reveal and retain slots"
  );
  third[3].children[0].children[0].children[0].props.onInput("diary");
  check(edits === 2, "Multiline dispatch");
  writeState(draft, "1\n2\n3\n4\n5");
  const diary = view()[3].children[0].children[0].children[0];
  check(
    diary.props.style.includes(
      "field-sizing:content;min-height:104px;max-height:128px"
    ) && diary.props.value.endsWith("5"),
    "Cap visible rows without truncating"
  );
  disposeComposition(root);
  print("Outlined fields passed");
}
