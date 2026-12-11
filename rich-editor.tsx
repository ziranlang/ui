import { native } from "ziran";
import type { Element } from "ziran";
import { markdownLines } from "../text/markdown";
import type { MarkdownLine } from "../text/markdown";
import "./rich-editor.css";

export interface RichEditorState {
  readonly editor: true;
}

/** Retain this state outside reactive child expressions. */
export const richEditorState: () => RichEditorState = native("ui.richEditorState");

export type RichEditorCommand = "undo" | "redo" | "insert" | "insertBlock";

export const richEditorCommand: (
  state: RichEditorState,
  command: RichEditorCommand,
  markdown?: string
) => boolean = native("ui.richEditorCommand");

export const richEditorHistory: (state: RichEditorState) => {
  canUndo: boolean;
  canRedo: boolean;
} = native("ui.richEditorHistory");

export interface RichEditorProps {
  state?: () => RichEditorState;
  id: string;
  value: () => string;
  onInput: (markdown: string) => void;
  label: string;
  singleLine?: boolean;
  toolbar?: boolean;
  fill?: boolean;
  readOnly?: boolean;
  renderBlock?: (markdown: string, index: number) => Element | undefined;
  placeholder?: string;
  onSubmit?: () => void;
}

/** A controlled Markdown document edited as styled text and checkable blocks.
 * Unedited blocks retain their source bytes. Selection uses UTF-16 offsets. */
const create: (
  props: RichEditorProps,
  parse: (source: string) => MarkdownLine[]
) => Element = native("ui.RichEditor");

export function RichEditor(props: RichEditorProps): Element {
  return create(props, markdownLines);
}
