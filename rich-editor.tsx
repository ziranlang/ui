import { native } from "ziran";
import type { Element } from "ziran";
import "./rich-editor.css";

export interface RichEditorState {
  readonly editor: true;
}

/** Retain this state outside reactive child expressions. */
export const richEditorState: () => RichEditorState = native("ui.richEditorState");

export interface RichEditorProps {
  state?: () => RichEditorState;
  id: string;
  value: () => string;
  onInput: (markdown: string) => void;
  label: string;
  singleLine?: boolean;
  placeholder?: string;
  onSubmit?: () => void;
}

/** A controlled Markdown document edited as styled text and checkable blocks.
 * Unedited blocks retain their source bytes. Selection uses UTF-16 offsets. */
export const RichEditor: (props: RichEditorProps) => Element = native("ui.RichEditor");
