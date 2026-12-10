import { native } from "ziran";
import type { Element } from "ziran";
import { chooseTextFit } from "../text/fit";
import type { TextFit } from "../text/fit";
import "./text-fit.css";

interface FittedText {
  measurements: Element;
  layout: () => TextFit;
  style: () => string;
}

const create: (
  id: string,
  text: () => string,
  width: () => number,
  maximum: () => number,
  largest: number,
  smallest: number,
  fontSize: ((size: number) => string) | undefined,
  choose: (sizes: number[], heights: number[], maximum: number) => TextFit
) => FittedText = native("ui.fitText");

export function fitText(
  id: string,
  text: () => string,
  width: () => number,
  maximum: () => number,
  largest: number,
  smallest: number,
  fontSize?: (size: number) => string
): FittedText {
  return create(id, text, width, maximum, largest, smallest, fontSize, chooseTextFit);
}
