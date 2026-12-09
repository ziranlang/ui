import { bounds } from "ziran/ui";
import { chooseTextFit } from "../text/fit";
import type { TextFit } from "../text/fit";
import "./text-fit.css";

// Construct once in the caller. Measurement copies inherit the same typography
// as the displayed paragraph; the host settles their bounds before painting.
export function fitText(
  id: string,
  text: () => string,
  width: () => number,
  maximum: () => number,
  largest: number,
  smallest: number,
  fontSize?: (size: number) => string
) {
  const sizes: number[] = [];
  for (let size = largest; size >= smallest; size--) {
    sizes.push(size);
  }
  function fontStyle(size: number): string {
    return `font-size:${fontSize ? fontSize(size) : size + "px"}`;
  }
  const measurements = (
    <div className="ziran-text-measurements" aria-hidden={true}>
      {sizes.map((size) => (
        <p
          id={`${id}-measure-${size}`}
          className="ziran-fitted-text"
          style={`width:${width()}px;${fontStyle(size)}`}
        >
          {text()}
        </p>
      ))}
    </div>
  );
  function layout(): TextFit {
    const heights: number[] = [];
    for (let i = 0; i < sizes.length; i++) {
      const box = bounds(`${id}-measure-${sizes[i]}`);
      heights.push(box ? box.height : 0);
    }
    return chooseTextFit(sizes, heights, maximum());
  }
  function style(): string {
    return fontStyle(layout().size);
  }
  return { measurements, layout, style };
}
