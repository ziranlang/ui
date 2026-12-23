import {
  ui_rich_editor_state,
  ui_rich_editor_command,
  ui_rich_editor_history,
  ui_rich_editor
} from "./rich-editor.c";
import type { Element } from "ziran";
import { editableMarkdownLines, markdownLines } from "../text/markdown";
import type { MarkdownLine } from "../text/markdown";
import "./rich-editor.css";

export interface RichEditorState {
  readonly editor: true;
}

/** Retain this state outside reactive child expressions. */
export const richEditorState = ui_rich_editor_state as () => RichEditorState;

export type RichEditorCommand =
  "undo" | "redo" | "insert" | "insertBlock" | "replaceAll" | "leave";

export function richEditorCommand(
  state: RichEditorState,
  command: RichEditorCommand,
  markdown?: string
): boolean {
  return ui_rich_editor_command(state, command, markdown) as boolean;
}

export const richEditorHistory = ui_rich_editor_history as (state: RichEditorState) => {
  canUndo: boolean;
  canRedo: boolean;
};

export interface RichEditorProps {
  state?: () => RichEditorState;
  id: string;
  value: () => string;
  onInput: (markdown: string) => void;
  label: string;
  singleLine?: boolean;
  toolbar?: boolean;
  revealMarkdown?: boolean;
  /** Allow a native editor to paint ordinary typing before the next layout. */
  deferNativeLayout?: boolean;
  fill?: boolean;
  readOnly?: boolean;
  renderBlock?: (markdown: string, index: number) => Element | undefined;
  /** A pressed preview; true keeps the block's source hidden. */
  onBlockPress?: (markdown: string, index: number) => boolean;
  placeholder?: string;
  onSubmit?: () => void;
}

/** A controlled Markdown document edited as styled text and checkable blocks.
 * Unedited blocks retain their source bytes. Selection uses UTF-16 offsets. */
const create = ui_rich_editor as (
  props: RichEditorProps,
  parse: (source: string) => MarkdownLine[]
) => Element;

export function RichEditor(props: RichEditorProps): Element {
  return create(props, props.revealMarkdown ? editableMarkdownLines : markdownLines);
}
