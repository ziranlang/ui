import { native } from "ziran";
import type { Element } from "ziran";
import "./dialog.css";

interface DialogProps {
  id: string;
  open: () => boolean;
  label: () => string;
  width: () => number;
  onCancel: () => void;
  closeLabel?: () => string;
  children?: unknown;
  scrollable?: boolean;
}

export const Dialog: (props: DialogProps) => Element = native("ui.Dialog");
export const DialogBody: (props: { children?: unknown }) => Element =
  native("ui.DialogBody");
export const DialogActions: (props: { children?: unknown }) => Element =
  native("ui.DialogActions");
