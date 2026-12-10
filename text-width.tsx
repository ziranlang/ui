import { native } from "ziran";
import type { Element } from "ziran";
import "./text-width.css";

export const measureTextWidth: (
  id: string,
  text: () => string
) => {
  measurements: Element;
  width: () => number;
} = native("ui.measureTextWidth");
