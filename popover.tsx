import { ui_popover } from "./surfaces.c";
import type { Element } from "ziran";
import "./popover.css";

export type PopoverPlacement = "bottom-start" | "bottom-end" | "top-start" | "top-end";

export interface PopoverProps {
  id: string;
  anchor?: string;
  position?: () => { x: number; y: number };
  open: () => boolean;
  onClose?: () => void;
  placement?: PopoverPlacement;
  width?: number | (() => number);
  className?: string;
  /** Floating content stays above dialogs and ignores outside/Escape dismissal. */
  persistent?: boolean;
  children?: unknown;
}

export const Popover = ui_popover as (props: PopoverProps) => Element;
