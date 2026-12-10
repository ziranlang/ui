import { native } from "ziran";

export interface ScrollMotion {
  offset: number;
  target: number;
  velocity: number;
  phase: "idle" | "glide" | "drag" | "release" | "fling";
  sampledAt: number;
  sampledOffset: number;
}

export const scrollMotion: () => ScrollMotion = native("ui.scrollMotion");
export const scrollTo: (state: ScrollMotion, offset: number, maximum: number) => void =
  native("ui.scrollTo");
export const scrollGlide: (
  state: ScrollMotion,
  delta: number,
  maximum: number
) => void = native("ui.scrollGlide");
export const scrollBegin: (state: ScrollMotion, maximum: number) => void =
  native("ui.scrollBegin");
export const scrollDrag: (
  state: ScrollMotion,
  offset: number,
  maximum: number
) => void = native("ui.scrollDrag");
export const scrollRelease: (state: ScrollMotion) => void = native("ui.scrollRelease");
export const scrollFrame: (
  state: ScrollMotion,
  time: number,
  maximum: number
) => boolean = native("ui.scrollFrame");
