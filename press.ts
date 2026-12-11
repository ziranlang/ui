import { ui_press_gesture } from "./press.c";
import type { Signal, PointerEvent, ClickEvent } from "ziran";
import { scrollBy } from "../scroll";

interface PressOptions {
  scrollBy?: (pixels: number) => boolean;
  tap: (id: string) => void;
  hold: (id: string) => void;
}

interface PressGesture {
  active: Signal<string>;
  start: (id: string, event: PointerEvent, allowHold?: boolean) => void;
  move: (event: PointerEvent) => false | void;
  release: (event: PointerEvent) => void;
  cancel: () => void;
  click: (id: string, event: ClickEvent) => void;
  frame: (time: number) => boolean;
}

const create = ui_press_gesture as (
  options: PressOptions,
  scroll: (pixels: number) => boolean
) => PressGesture;

// Wire every pointer handler and onClick. The host captures the pointer;
// click handles keyboard activation, while release handles pointer taps.
export function pressGesture(options: PressOptions): PressGesture {
  return create(options, scrollBy);
}
