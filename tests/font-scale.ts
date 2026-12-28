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

export function main() {
  const root = createComposition(
    (scope) =>
      composeGroup(scope, "label", 1, [], (row) =>
        emitMaterial(row, "text", "text", {
          text: "Hi",
          fontSize: 20,
          lineHeight: 30,
          letterSpacing: 2
        })
      ),
    () => {}
  );
  const shown = () => JSON.stringify((composeView(root) as any)());
  check(
    shown().includes("font-size:20px;letter-spacing:2px;line-height:30px"),
    shown()
  );
  disposeComposition(root);

  const large = createComposition(
    (scope) =>
      composeGroup(scope, "label", 1, [], (row) =>
        emitMaterial(row, "text", "text", {
          text: "Hi",
          fontSize: 20,
          lineHeight: 30,
          letterSpacing: 2
        })
      ),
    () => {}
  );
  setFontScale(large, 1.5);
  const style = JSON.stringify((composeView(large) as any)());
  check(style.includes("font-size:30px;letter-spacing:3px;line-height:45px"), style);
  let refused = false;
  try {
    setFontScale(large, 0);
  } catch {
    refused = true;
  }
  check(refused, "zero font scale");
  disposeComposition(large);
  print("Font scale passed");
}
