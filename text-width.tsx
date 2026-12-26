import { ui_text_width, ui_text_width_at_least } from "./measure.c";
import type { Element } from "ziran";
import "./text-width.css";

export const measureTextWidth = ui_text_width as (
  id: string,
  text: () => string
) => {
  measurements: Element;
  width: () => number;
};

export const measureTextWidthAtLeast = ui_text_width_at_least as (
  id: string,
  text: () => string,
  minimum: number
) => ReturnType<typeof measureTextWidth>;
