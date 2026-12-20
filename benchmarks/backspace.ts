import { print } from "ziran";
import {
  ui_rich_editor,
  ui_rich_editor_state,
  ui_rich_editor_command
} from "../rich-editor.c";
import { markdownLines } from "../../text/markdown";

function field(render: any, index: number) {
  return render().children[0][0].children[0][index].children[0][0].props;
}

function bench(
  count: number,
  styled: boolean,
  steps: number,
  bold: boolean,
  custom = false
) {
  let source = "";
  const state = ui_rich_editor_state();
  const render: any = ui_rich_editor(
    {
      id: "editor",
      state: () => state,
      value: () => source,
      onInput: (text: string) => {
        source = text;
      },
      renderBlock: custom
        ? (line: string) => (line.startsWith("![") ? { tag: "img" } : undefined)
        : undefined,
      toolbar: false,
      fill: true,
      deferNativeLayout: true
    },
    markdownLines
  );
  let input = field(render, 0);
  input.onSelectionChange({ anchor: 0, caret: 0 });
  const prefix = "**bold** [label](https://ziran-lang.org) ";
  const body =
    "ordinary paragraph text!".repeat(styled ? 200 : 4) +
    (styled ? "abcdefghijklmnopqrstuvwxy" : "abcdefghijklmnopqrstuvwxyzabcdefghij");
  const lines = "a paragraph of pasted text\n".repeat(count);
  const before = lines + (styled ? prefix : "");
  const original = before + (bold ? "**" + body + "**" : body);
  input.onInput(original);
  if (count === 0) {
    input.onBlur();
  }
  input = field(render, count);
  let text = input.value;
  if (styled && text !== "bold label " + body) {
    throw new Error("not styled");
  }
  input.onSelectionChange({ anchor: text.length, caret: text.length });
  let layouts = 0;
  const start = Date.now();
  for (let i = 0; i < steps; i++) {
    if (input.onKeyDown({ key: "Backspace" })) {
      throw new Error("native deletion intercepted");
    }
    text = text.slice(0, -1);
    const hint = input.onInput(text);
    input.onSelectionChange({ anchor: text.length, caret: text.length });
    if (!hint || !hint.nativeTextOnly) {
      input = field(render, count);
      layouts++;
    }
    const rest = body.slice(0, -1 - i);
    const expected = bold
      ? rest.endsWith(" ")
        ? "**" + rest.slice(0, -1) + "** "
        : "**" + rest + "**"
      : rest;
    if (source !== before + expected) {
      throw new Error("source mismatch");
    }
  }
  print(count, styled, bold, custom, steps, Date.now() - start, layouts);
  if (bold) {
    if (field(render, count).value !== text) {
      throw new Error("bold display");
    }
    return;
  }
  ui_rich_editor_command(state, "undo", "");
  if (source !== original.slice(0, 1 - steps)) {
    throw new Error("undo");
  }
  ui_rich_editor_command(state, "redo", "");
  if (source !== original.slice(0, -steps)) {
    throw new Error("redo");
  }
}

export function main() {
  bench(500, false, 24, false);
  bench(0, true, 24, false);
  bench(500, true, 24, false);
  bench(500, true, 240, false);
  bench(500, true, 240, true);
  bench(500, true, 240, true, true);
  styledEdits();
  joins();
  previews();
}

function joins() {
  let source = "";
  const state = ui_rich_editor_state();
  const render: any = ui_rich_editor(
    {
      id: "editor",
      state: () => state,
      value: () => source,
      onInput: (text: string) => {
        source = text;
      },
      toolbar: false,
      fill: true,
      deferNativeLayout: true
    },
    markdownLines
  );
  let input = field(render, 0);
  input.onSelectionChange({ anchor: 0, caret: 0 });
  const original = "a paragraph of pasted text\n".repeat(500) + "\n".repeat(24);
  input.onInput(original);
  input = field(render, 524);
  const start = Date.now();
  for (let i = 0; i < 24; i++) {
    input.onSelectionChange({ anchor: 0, caret: 0 });
    if (!input.onKeyDown({ key: "Backspace" })) {
      throw new Error("join");
    }
    input = field(render, 523 - i);
    if (source !== original.slice(0, -1 - i)) {
      throw new Error("lost block");
    }
  }
  print("joins", Date.now() - start);
  ui_rich_editor_command(state, "undo", "");
  if (source !== original.slice(0, -23)) {
    throw new Error("join undo");
  }
  ui_rich_editor_command(state, "redo", "");
  if (source !== original.slice(0, -24)) {
    throw new Error("join redo");
  }
  source = "one\ntwo\n**three**\nfour";
  input = field(render, 1);
  input.onSelectionChange({ anchor: 0, caret: 0 });
  input.onKeyDown({ key: "Backspace" });
  input = field(render, 1);
  if (input.id !== "editor-block-1" || input.value !== "three") {
    throw new Error("shifted row");
  }
  input.onSelectionChange({ anchor: 5, caret: 5 });
  input.onKeyDown({ key: "Backspace" });
  input.onInput("thre");
  if (String(source) !== "onetwo\n**thre**\nfour") {
    throw new Error("shifted callback");
  }
}

function styledEdits() {
  const head = "# Heading\n- [x] done\n";
  const tail = "\n[link](https://ziran-lang.org)\n_untouched_";
  let source = head + "**café😀abc**" + tail;
  const state = ui_rich_editor_state();
  const render: any = ui_rich_editor(
    {
      id: "editor",
      state: () => state,
      value: () => source,
      onInput: (text: string) => {
        source = text;
      },
      toolbar: false,
      fill: true,
      deferNativeLayout: true
    },
    markdownLines
  );
  let input = field(render, 2);
  input.onSelectionChange({ anchor: 6, caret: 6 });
  if (input.onKeyDown({ key: "Backspace" })) {
    throw new Error("intercepted Unicode");
  }
  input.onInput("caféabc");
  input.onSelectionChange({ anchor: 4, caret: 4 });
  if (source !== head + "**caféabc**" + tail) {
    throw new Error("Unicode deletion");
  }
  input = field(render, 2);
  if (input.value !== "caféabc" || !input.richText) {
    throw new Error("lost style");
  }
  input.onSelectionChange({ anchor: 4, caret: 7 });
  if (input.onKeyDown({ key: "Backspace" })) {
    throw new Error("intercepted selection");
  }
  input.onInput("café");
  if (source !== head + "**café**" + tail) {
    throw new Error("selection");
  }
  input.onSelectionChange({ anchor: 4, caret: 4 });
  input.onInput("caféに");
  input.onSelectionChange({ anchor: 5, caret: 5 });
  input.onInput("café日本");
  if (source !== head + "**café日本**" + tail) {
    throw new Error("composition replacement");
  }
  ui_rich_editor_command(state, "undo", "");
  if (source !== head + "**caféに**" + tail) {
    throw new Error("composition undo");
  }
  ui_rich_editor_command(state, "redo", "");
  if (source !== head + "**café日本**" + tail) {
    throw new Error("composition redo");
  }
  print("styled edits passed");
}

function previews() {
  const image = "![photo](photo.jpg)";
  let source = "start\n" + image + "\n**end**";
  const state = ui_rich_editor_state();
  const props: any = {
    id: "editor",
    state: () => state,
    value: () => source,
    onInput: (text: string) => {
      source = text;
    },
    toolbar: false,
    fill: true,
    deferNativeLayout: true
  };
  const render: any = ui_rich_editor(props, markdownLines);
  const input = field(render, 2);
  input.onSelectionChange({ anchor: 3, caret: 3 });
  input.onKeyDown({ key: "Backspace" });
  input.onInput("en");
  const cached = field(render, 1);
  if (cached.value !== image) {
    throw new Error("photo source");
  }
  props.renderBlock = (line: string) =>
    line === image ? { tag: "img", props: {}, children: [] } : undefined;
  const withPhoto: any = ui_rich_editor(props, markdownLines);
  const row = withPhoto().children[0][0].children[0][1];
  if (row.tag !== "button" || row.children[0].tag !== "img") {
    throw new Error("missing preview");
  }
  props.renderBlock = undefined;
  const withoutPhoto: any = ui_rich_editor(props, markdownLines);
  if (field(withoutPhoto, 1).value !== image || field(withoutPhoto, 2).value !== "en") {
    throw new Error("stale preview");
  }
  ui_rich_editor_command(state, "undo", "");
  if (source !== "start\n" + image + "\n**end**") {
    throw new Error("preview history");
  }
  print("preview transition passed");
}
