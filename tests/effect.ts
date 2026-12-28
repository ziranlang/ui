import { print } from "ziran";
import {
  composeEffect,
  composeGroup,
  composeView,
  createComposition,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "../composition.c";

function check(ok: boolean, message: string) {
  if (!ok) {
    throw new Error(message);
  }
}

export function main() {
  const visible = mutableState(true);
  const parent = mutableState(0);
  const revision = mutableState(0);
  const key = mutableState("a");
  const events: string[] = [];
  let draws = 0;
  const root = createComposition(
    (scope) => {
      readState(scope, parent);
      if (!readState(scope, visible)) {
        return null;
      }
      const before = events.length;
      const result = composeGroup(scope, "row", 1, [], (row) => {
        draws++;
        const name = readState(row, key);
        const id = name + readState(row, revision);
        composeEffect(row, "watch", [1, name], () => {
          events.push("+" + id);
          return () => {
            events.push("-" + id);
          };
        });
        return name;
      });
      check(events.length === before, "effects ran during composition");
      if (result === "bad") {
        throw new Error("failed parent");
      }
      return result;
    },
    () => {}
  );
  const view = composeView(root);
  check(view() === "a" && events.join() === "+a0", "initial start");
  writeState(parent, 1);
  check(view() === "a" && draws === 1, "retained group");
  check(events.join() === "+a0", "retained effect");
  writeState(revision, 1);
  check(view() === "a" && draws === 2, "recomposed group");
  check(events.join() === "+a0", "equal keys restarted effect");
  writeState(key, "bad");
  let failed = false;
  try {
    view();
  } catch {
    failed = true;
  }
  check(failed && draws === 3, "parent failed after composing child");
  check(events.join() === "+a0", "failed composition changed effects");
  writeState(key, "b");
  check(view() === "b" && events.join() === "+a0,-a0,+b1", "restart order");
  writeState(visible, false);
  check(view() === null && events.join() === "+a0,-a0,+b1,-b1", "removal");
  writeState(visible, true);
  check(view() === "b" && events.join() === "+a0,-a0,+b1,-b1,+b1", "reentry");
  disposeComposition(root);
  disposeComposition(root);
  check(events.join() === "+a0,-a0,+b1,-b1,+b1,-b1", "dispose once");
  const requests: boolean[] = [];
  const target = mutableState(0);
  const shown = mutableState(0);
  const late = createComposition(
    (scope) => {
      const next = readState(scope, target);
      composeEffect(scope, "follow", [next], () => {
        writeState(shown, next);
        return () => {};
      });
      return readState(scope, shown);
    },
    (drawing) => {
      requests.push(drawing);
    }
  );
  const follow = composeView(late);
  check(follow() === 0 && requests.length === 0, "nothing changed yet");
  writeState(target, 3);
  check(requests.join() === "false", "a change between frames");
  check(follow() === 0 && requests.join() === "false,true", "an effect's change");
  check(follow() === 3 && requests.length === 2, "the frame after the effect");
  writeState(shown, 4);
  check(requests.join() === "false,true,false", "drawing has ended");
  disposeComposition(late);
  const phase = mutableState(0);
  const keys = [1];
  let starts = 0;
  let running = 0;
  const retry = createComposition(
    (scope) => {
      const step = readState(scope, phase);
      if (step !== 2) {
        composeEffect(scope, 0, keys, () => {
          starts++;
          running++;
          return () => {
            running--;
          };
        });
      }
      if (step === 0 || step === 2) {
        throw new Error("abandoned render");
      }
      return step;
    },
    () => {}
  );
  const render = composeView(retry);
  for (let step = 0; step < 4; step++) {
    writeState(phase, step);
    let threw = false;
    try {
      render();
    } catch {
      threw = true;
    }
    check(threw === (step === 0 || step === 2), "failure propagation");
    check(running === (step === 0 ? 0 : 1), "abandoned start or removal");
  }
  check(starts === 1, "failed removal restarted the effect");
  keys[0] = 2;
  writeState(phase, 4);
  render();
  check(starts === 2 && running === 1, "captured key tuple");
  disposeComposition(retry);
  check(running === 0, "cleanup after retry");
  print("ZX composition effects passed");
}
