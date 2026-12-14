import { ui_drag_gesture } from "./drag.c";
import type { Signal } from "ziran";
import type { PointerEvent, ClickEvent } from "ziran";
import { scrollBy } from "../scroll";

export interface DragPoint {
  x: number;
  y: number;
}

interface DragOptions {
  // Dedicated handles can drag immediately. Content drags wait for a long press.
  handle?: boolean;
  tap: (id: string) => void;
  move: (id: string, point: DragPoint) => void;
  drop: (id: string, point: DragPoint) => void;
  edge?: () => { top: number; bottom: number };
  scrollBy?: (pixels: number) => boolean;
}

interface DragGesture {
  active: Signal<string>;
  moving: Signal<boolean>;
  point: Signal<DragPoint>;
  start: (id: string, event: PointerEvent) => void;
  move: (event: PointerEvent) => false | void;
  release: (event: PointerEvent) => void;
  cancel: () => void;
  click: (id: string, event: ClickEvent) => void;
  frame: (time: number) => boolean;
}

const create = ui_drag_gesture as (
  options: DragOptions,
  scroll: (pixels: number) => boolean
) => DragGesture;

export function dragGesture(options: DragOptions): DragGesture {
  return create(options, scrollBy);
}
