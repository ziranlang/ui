import { print } from "ziran";
import {
  ui_rich_editor,
  ui_rich_editor_state,
  ui_rich_editor_command,
  ui_rich_editor_history
} from "../rich-editor.c";
import { markdownLines } from "../../text/markdown";

// Match Breeze's native fixture, including the two trailing line feeds.
const document = "A local Diary paragraph for the Practice benchmark.\n\n".repeat(48);

function exercise(width: number) {
  let source = "";
  let publications = 0;
  const state: any = ui_rich_editor_state();
  const render: any = ui_rich_editor(
    {
      id: "body",
      state: () => state,
      value: () => source,
      onInput: (value: string) => {
        source = value;
        publications++;
      },
      fill: true,
      toolbar: false,
      deferNativeLayout: true
    },
    markdownLines
  );
  function field(index: number) {
    const rows = render().children[0][0].children[0];
    // No native bounds exist in this headless exercise. Supply the controlled
    // cached width after rendering; this is not a measured device geometry.
    state.fieldWidth = width;
    return rows[index].children[0][0].props;
  }
  function expect(text: string, caret: number) {
    if (
      source !== document + text ||
      state.active !== 96 ||
      state.anchor !== caret ||
      state.caret !== caret
    ) {
      throw new Error("document or selection changed");
    }
    const history = ui_rich_editor_history(state);
    if (!history.canUndo) {
      throw new Error("missing undo history");
    }
  }

  let input = field(0);
  input.onSelectionChange({ anchor: 0, caret: 0 });
  input.onInput(document);
  expect("", 0);
  input = field(96);
  if (input.value !== "" || publications !== 1) {
    throw new Error("paste did not select the empty trailing paragraph");
  }
  print(
    "input setup",
    width,
    "active",
    state.active,
    "field units",
    input.value.length,
    "history",
    state.history.length,
    "redo",
    state.redo.length
  );
  let text = "";
  const withheld: number[] = [];
  for (let sample = 0; sample < 80; sample++) {
    text += "abcdefghijklmnopqrstuvwxyz"[sample % 26];
    const hint = input.onInput(text);
    input.onSelectionChange({ anchor: text.length, caret: text.length });
    expect(text, text.length);
    if (publications !== sample + 2) {
      throw new Error("input was not published synchronously");
    }
    if (!hint || !hint.nativeTextOnly) {
      withheld.push(sample);
      input = field(96);
    }
  }
  print("input hints", width, "withheld samples", JSON.stringify(withheld));

  const typed = text;
  for (let remaining = 79; remaining >= 0; remaining--) {
    ui_rich_editor_command(state, "undo", "");
    text = typed.slice(0, remaining);
    expect(text, text.length);
  }
  ui_rich_editor_command(state, "undo", "");
  if (source !== "" || ui_rich_editor_history(state).canUndo) {
    throw new Error("paste undo did not restore the original empty document");
  }
  ui_rich_editor_command(state, "redo", "");
  expect("", 0);
  for (let length = 1; length <= 80; length++) {
    ui_rich_editor_command(state, "redo", "");
    expect(typed.slice(0, length), length);
  }
  if (ui_rich_editor_history(state).canRedo) {
    throw new Error("redo history was not exhausted");
  }
  input = field(96);
  if (input.value !== typed || render().children[0][0].children[0].length !== 97) {
    throw new Error("rendered content differs from the restored document");
  }
  if (input.onBlur) {
    input.onBlur();
  }
  expect(typed, typed.length);

  // A multiline replacement must still reconcile the actual block structure.
  const hint = input.onInput(typed + "\nnext");
  if (hint && hint.nativeTextOnly) {
    throw new Error("multiline structure incorrectly claimed native-only input");
  }
  if (
    source !== document + typed + "\nnext" ||
    state.active !== 97 ||
    state.caret !== 4 ||
    render().children[0][0].children[0].length !== 98
  ) {
    throw new Error("multiline source, focus or rows");
  }
  print("input source, selection, history and multiline checks passed", width);
}

export function main() {
  exercise(340);
  exercise(600);
}
