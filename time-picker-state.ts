import { ui_picker_state } from "./motion.c";
import type { ScrollMotion } from "./scroll-motion";

export interface TimePickerState {
  open: boolean;
  column: number;
  scroll: ScrollMotion[];
  anchor: number;
  pressY: number;
  pressOffset: number;
  pressColumn: number;
  pressRow: number;
  pressed: boolean;
  dragged: boolean;
  bar: boolean;
  grab: number;
}

export const timePickerState = ui_picker_state as () => TimePickerState;
