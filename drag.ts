import { native } from "ziran";
import type { Signal } from "ziran";
import type { PointerEvent, ClickEvent } from "ziran";
import { scrollBy } from "../scroll";

export interface DragPoint {
  x: number;
  y: number;
}

interface DragOptions {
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

const create: (
  options: DragOptions,
  scroll: (pixels: number) => boolean
) => DragGesture = native("ui.dragGesture");

export function dragGesture(options: DragOptions): DragGesture {
  return create(options, scrollBy);
}
