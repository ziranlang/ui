import { ui_time_picker } from "./time-picker.c";
import "./motion.c";
import "./surfaces.c";
import type { Element } from "ziran";
import { clockText } from "../time/time";
import {
  pickerClamp,
  pickerPart,
  pickerPick,
  pickerStep,
  pickerOffset
} from "../time/picker";
import type { TimePickerState } from "./time-picker-state";
import "./time-picker.css";
import "./popover.css";

interface TimePickerProps {
  id: string;
  label: () => string;
  value: () => number;
  onChange: (value: number) => void;
  state: () => TimePickerState;
  now: () => number;
  nowLabel?: () => string;
  doneLabel?: () => string;
  clearLabel?: () => string;
  hourLabel: () => string;
  minuteLabel: () => string;
  placeholder?: () => string;
  disabled?: () => boolean;
}

const policy = {
  clockText,
  pickerClamp,
  pickerPart,
  pickerPick,
  pickerStep,
  pickerOffset
};
const create = ui_time_picker as (
  props: TimePickerProps,
  policy: {
    clockText: (minute: number) => string;
    pickerClamp: (value: number) => number;
    pickerPart: (value: number, column: number) => number;
    pickerPick: (value: number, column: number, row: number) => number;
    pickerStep: (
      value: number,
      anchor: number,
      column: number,
      delta: number
    ) => number;
    pickerOffset: (row: number, visible: number, count: number) => number;
  }
) => Element;

export function TimePicker(props: TimePickerProps): Element {
  return create(props, policy);
}
