import { print } from "ziran";
import { ui_rich_editor, ui_rich_editor_state } from "../rich-editor.c";
import { editableMarkdownLines, markdownLines } from "../../text/markdown";

function editor(initial: string, reveal = false) {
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
      deferNativeLayout: true,
      revealMarkdown: reveal
    },
    reveal ? editableMarkdownLines : markdownLines
  );
  function field(index: number) {
    return render().children[0][0].children[0][index].children[0][0].props;
  }
  function select(index: number, anchor: number, caret = anchor) {
    field(index).onSelectionChange({ anchor, caret });
  }
  function expect(index: number, anchor: number, caret = anchor) {
    render();
    if (state.active !== index || state.anchor !== anchor || state.caret !== caret) {
      throw new Error("controlled editor lost selection");
    }
  }
  function external(value: string) {
    source = value;
  }
  return { field, select, expect, external };
}

export function main() {
  for (const reveal of [false, true]) {
    const e = editor("alpha txpo omega", reveal);
    e.select(0, 7, 8);
    e.expect(0, 7, 8);
    e.field(0).onInput("alpha typo omega");
    e.select(0, 8);
    // The synchronous controlled-value echo and repeated unrelated renders
    // must leave another correction in the middle, not at the end.
    for (let i = 0; i < 3; i++) {
      e.expect(0, 8);
    }
    e.external("alpha typo omega!");
    e.expect(0, 8);
    e.select(0, 9, 6);
    e.external("alpha typo omega!!");
    e.expect(0, 9, 6);

    const lines = editor("first\nsecond typo\nlast", reveal);
    lines.select(1, 3);
    lines.external("first!\nsecond typo!\nlast");
    lines.expect(1, 3);
    lines.external("first!\nx\nlast");
    lines.expect(1, 1);
    lines.external("only");
    lines.expect(0, 1);

    const unicode = editor("abcdef", reveal);
    unicode.select(0, 2, 5);
    unicode.external("a😀b");
    unicode.expect(0, 1, 4);
    unicode.external("");
    unicode.expect(0, 0);
  }
  print("RichEditor controlled middle correction and selection passed");
}
