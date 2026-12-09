import { bounds } from "ziran/ui";
import "./text-width.css";

// Construct once and render the measurement in the label's typography context.
export function measureTextWidth(id: string, text: () => string) {
  const measurements = (
    <div className="ziran-text-width-measurements" aria-hidden={true}>
      <span id={id}>{text()}</span>
    </div>
  );
  function width(): number {
    const box = bounds(id);
    return box ? box.width : 0;
  }
  return { measurements, width };
}
