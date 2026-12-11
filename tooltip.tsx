import { ui_tooltip } from "./surfaces.c";
import type { Element } from "ziran";
import "./popover.css";
import "./tooltip.css";

interface TooltipProps {
  id: string;
  anchor: string;
  within: string;
  open: () => boolean;
  text: () => string;
  point: () => { x: number; y: number };
  onClose: () => void;
}

export const Tooltip = ui_tooltip as (props: TooltipProps) => Element;
