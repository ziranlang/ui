import { native } from "ziran";
import type { Element } from "ziran";
import "./popover.css";

export type PopoverPlacement = "bottom-start" | "bottom-end" | "top-start" | "top-end";

interface PopoverProps {
  id: string;
  anchor?: string;
  position?: () => { x: number; y: number };
  open: () => boolean;
  onClose: () => void;
  placement?: PopoverPlacement;
  width?: number | (() => number);
  className?: string;
  children?: unknown;
}

export const Popover: (props: PopoverProps) => Element = native("ui.Popover");
