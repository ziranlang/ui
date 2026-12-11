import { ui_dialog, ui_dialog_body, ui_dialog_actions } from "./surfaces.c";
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

export const Dialog = ui_dialog as (props: DialogProps) => Element;
export const DialogBody = ui_dialog_body as (props: { children?: unknown }) => Element;
export const DialogActions = ui_dialog_actions as (props: {
  children?: unknown;
}) => Element;
