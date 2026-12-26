import { print } from "ziran";
import { ui_text_width, ui_text_width_at_least } from "../measure.c";

const label = () => "Wednesday";
const exact: any = ui_text_width("exact", label);
const sized: any = ui_text_width_at_least("sized", label, 48);
const invalid: any = ui_text_width_at_least("invalid", label, -1);
const span = sized.measurements.children[0];
if (
  span.props["data-ziran-measure"] !== "width" ||
  span.props["data-ziran-estimate"] !== 48 ||
  span.props.style !== "min-width:48px" ||
  span.children[0]() !== label()
) {
  throw "minimum width";
}
for (const probe of [exact, invalid]) {
  if (probe.measurements.children[0].props["data-ziran-measure"] !== "retain") {
    throw "exact width";
  }
}
print("PASS minimum and exact text sizing");
