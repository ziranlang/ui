import { ui_text_width } from "./measure.c";
import type { Element } from "ziran";
import "./text-width.css";

export const measureTextWidth = ui_text_width as (
  id: string,
  text: () => string
) => {
  measurements: Element;
  width: () => number;
};
