import { print } from "ziran";
import {
  composeGroup,
  composeView,
  createComposition,
  disposeComposition,
  emitMaterial,
  setFontScale
} from "../composition.c";

function check(ok: boolean, message: string) {
  if (!ok) {
    throw new Error(message);
  }
}

function shown(scale: number, fontSize: number, lineHeight: number) {
  const root = createComposition(
    (scope) =>
      composeGroup(scope, "label", 1, [], (row) =>
        emitMaterial(row, "text", "text", {
          text: "Hi",
          fontSize,
          lineHeight,
          letterSpacing: -2
        })
      ),
    () => {}
  );
  if (scale !== 1) {
    setFontScale(root, scale);
  }
  const text = JSON.stringify((composeView(root) as any)());
  disposeComposition(root);
  return text;
}

function expect(scale: number, size: number, line: number, style: string) {
  const text = shown(scale, size, line);
  check(text.includes(style), scale + ": " + text);
}

export function main() {
  expect(1, 20, 30, "font-size:20px;letter-spacing:-2px;line-height:30px");
  expect(0.85, 20, 30, "font-size:17px;letter-spacing:-1.7px;line-height:25.5px");
  // Large text grows less than small text, and lines follow their letters.
  expect(1.5, 20, 30, "font-size:26px;letter-spacing:-3px;line-height:39px");
  expect(1.3, 14, 28, "font-size:18.8px;letter-spacing:-2.6px;line-height:37.6px");
  expect(1.4, 14, 28, "font-size:20.4px;letter-spacing:-2.8px;line-height:40.8px");
  expect(1.3, 65, 65, "font-size:65px");
  expect(1.3, 120, 120, "font-size:120px");
  expect(3, 20, 30, "font-size:60px;letter-spacing:-6px;line-height:90px");
  let refused = false;
  try {
    shown(0, 20, 30);
  } catch {
    refused = true;
  }
  check(refused, "zero font scale");
  print("Font scale passed");
}
