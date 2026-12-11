import { ui_animation_clock } from "./motion.c";

export const animationClock = ui_animation_clock as () => {
  elapsed: () => number;
  frame: (time: number) => void;
};
