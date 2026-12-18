import { ui_fit_text } from "./measure.c";
import type { Element } from "ziran";
import { chooseTextFit } from "../text/fit";
import "./text-fit.css";

/** One fit outcome, as the shared text module's chooseTextFit returns it. */
type TextFit = ReturnType<typeof chooseTextFit>;

interface FittedText {
  measurements: Element;
  layout: () => TextFit;
  style: () => string;
}

const create = ui_fit_text as (
  id: string,
  text: () => string,
  width: () => number,
  maximum: () => number,
  largest: number,
  smallest: number,
  fontSize: ((size: number) => string) | undefined,
  choose: (sizes: number[], heights: number[], maximum: number) => TextFit
) => FittedText;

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
