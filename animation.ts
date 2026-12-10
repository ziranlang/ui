import { native } from "ziran";

export const animationClock: () => {
  elapsed: () => number;
  frame: (time: number) => void;
} = native("ui.animationClock");
