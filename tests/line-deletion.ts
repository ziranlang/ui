import { print } from "ziran";
import {
  ui_rich_editor,
  ui_rich_editor_state,
  ui_rich_editor_command
} from "../rich-editor.c";
import { markdownLines } from "../../text/markdown";

function editor(initial: string) {
  let source = initial;
  const state: any = ui_rich_editor_state();
  const render: any = ui_rich_editor(
    {
      id: "body",
      state: () => state,
      value: () => source,
      onInput: (value: string) => {
        source = value;
      },
      fill: true,
      toolbar: false,
      deferNativeLayout: true
    },
    markdownLines
  );
  function field(i: number) {
    return render().children[0][0].children[0][i].children[0][0].props;
  }
  function select(i: number, caret: number) {
    field(i).onSelectionChange({ anchor: caret, caret });
  }
  function press(key: string) {
    if (!field(state.active).onKeyDown({ key })) {
      throw new Error("not handled: " + key);
    }
  }
  function expect(expected: string, index: number, caret: number) {
    const rows = render().children[0][0].children[0];
    if (
      source !== expected ||
      state.active !== index ||
      state.anchor !== caret ||
      state.caret !== caret ||
      rows.length !== expected.split("\n").length
    ) {
      print(
        "expected",
        JSON.stringify(expected),
        index,
        caret,
        "got",
        JSON.stringify(source),
        state.active,
        state.anchor,
        state.caret,
        rows.length
      );
      throw new Error("content or selection");
    }
  }
  function command(key: string) {
    ui_rich_editor_command(state, key, "");
  }
  return { field, select, press, expect, command };
}

function join(source: string, index: number, after: string, caret: number) {
  const e = editor(source);
  e.select(index, 0);
  e.press("Backspace");
  e.expect(after, index - 1, caret);
  e.command("undo");
  e.expect(source, index, 0);
  e.command("redo");
  e.expect(after, index - 1, caret);
}

function longJoins() {
  const paragraph = "A longer pasted paragraph with text to delete. ".repeat(60);
  const e = editor("");
  e.select(0, 0);
  e.field(0).onInput(paragraph);
  e.expect(paragraph, 0, paragraph.length);
  for (let cycle = 0; cycle < 12; cycle++) {
    const count = 30 + (cycle % 3) * 40;
    const tail = cycle % 2 ? "remaining text" : "";
    let source = paragraph;
    for (let i = 0; i < count; i++) {
      if (!tail) {
        e.press("Enter");
      }
      source += tail && i % 3 === 0 ? "\r\n" : "\n";
    }
    if (tail) {
      e.field(0).onInput(source + tail);
      e.select(count, 0);
    }
    for (let i = count; i > 0; i--) {
      e.expect(source + tail, i, 0);
      const field = e.field(i);
      if (field.id !== "body-block-" + i || field.value !== tail) {
        throw new Error("stale rendered paragraph");
      }
      e.press("Backspace");
      source = source.slice(0, tail && (i - 1) % 3 === 0 ? -2 : -1);
    }
    e.expect(paragraph + tail, 0, paragraph.length);
    if (tail) {
      e.field(0).onInput(paragraph);
      e.select(0, paragraph.length);
    }
  }
  print("long mixed joins passed");
}

export function main() {
  join("left\nright", 1, "leftright", 4);
  join("left\n\nright", 1, "left\nright", 4);
  join("left\n\nright", 2, "left\nright", 0);
  join("left\n\n\nright", 2, "left\n\nright", 0);
  join("left\n\n", 2, "left\n", 0);
  join("**bold**\n_italic_", 1, "**bold**_italic_", 4);
  const e = editor("first");
  e.select(0, 5);
  e.press("Enter");
  e.expect("first\n", 1, 0);
  e.press("Backspace");
  e.expect("first", 0, 5);
  e.command("undo");
  e.expect("first\n", 1, 0);
  join("__bold__\n\nright", 1, "__bold__\nright", 4);
  join("left\n\n*italic*", 2, "left\n*italic*", 0);
  join("😀\nnext", 1, "😀next", 2);
  const repeated = editor("a\n\n\nb");
  repeated.select(3, 0);
  repeated.press("Backspace");
  repeated.expect("a\n\nb", 2, 0);
  repeated.press("Backspace");
  repeated.expect("a\nb", 1, 0);
  repeated.press("Backspace");
  repeated.expect("ab", 0, 1);
  repeated.command("undo");
  repeated.expect("a\nb", 1, 0);
  const native = editor("word");
  native.select(0, 2);
  native.field(0).onInput("wo\nrd");
  native.expect("wo\nrd", 1, 0);
  native.press("Backspace");
  native.expect("word", 0, 2);
  const heading = editor("one\n# two");
  heading.select(1, 0);
  heading.press("Backspace");
  heading.expect("one\ntwo", 1, 0);
  heading.press("Backspace");
  heading.expect("onetwo", 0, 3);
  const drained = editor("previous\nx\nnext");
  drained.select(1, 1);
  const input = drained.field(1);
  if (input.onKeyDown({ key: "Backspace" })) {
    throw new Error("intercepted native character deletion");
  }
  input.onInput("");
  input.onSelectionChange({ anchor: 0, caret: 0 });
  drained.expect("previous\n\nnext", 1, 0);
  drained.press("Backspace");
  drained.expect("previous\nnext", 0, 8);
  drained.command("undo");
  drained.expect("previous\n\nnext", 1, 0);
  print("LF joins passed");
  const paste = editor("");
  paste.select(0, 0);
  paste.field(0).onInput("first\r\n\r\nlast\r\n");
  paste.expect("first\r\n\r\nlast\r\n", 3, 0);
  paste.press("Backspace");
  paste.expect("first\r\n\r\nlast", 2, 4);
  join("left\r\n\r\nright", 1, "left\r\nright", 4);
  join("left\r\nright\r\nnext", 1, "leftright\r\nnext", 4);
  paste.command("undo");
  paste.expect("first\r\n\r\nlast\r\n", 3, 0);
  paste.command("redo");
  paste.expect("first\r\n\r\nlast", 2, 4);
  paste.select(2, 0);
  paste.press("Backspace");
  paste.expect("first\r\nlast", 1, 0);
  paste.press("Backspace");
  paste.expect("firstlast", 0, 5);
  const mixed = editor("one\r\ntwo\r\nthree");
  mixed.select(1, 3);
  mixed.field(1).onInput("two!");
  mixed.expect("one\r\ntwo!\r\nthree", 1, 4);
  mixed.press("Enter");
  mixed.expect("one\r\ntwo!\n\r\nthree", 2, 0);
  mixed.press("Backspace");
  mixed.expect("one\r\ntwo!\r\nthree", 1, 4);
  const cr = editor("abc");
  cr.select(0, 3);
  cr.field(0).onInput("abc\r\n");
  cr.expect("abc\r\n", 1, 0);
  cr.press("Backspace");
  cr.expect("abc", 0, 3);
  join("__bold__\r\n\r\nnext", 1, "__bold__\r\nnext", 4);
  join("one\r\n\r\n", 2, "one\r\n", 0);
  print("CRLF joins passed");
  longJoins();
}
