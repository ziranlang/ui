import {
  ui_motion,
  ui_scroll_to,
  ui_scroll_glide,
  ui_scroll_begin,
  ui_scroll_drag,
  ui_scroll_release,
  ui_scroll_frame
} from "./motion.c";

export interface ScrollMotion {
  offset: number;
  target: number;
  velocity: number;
  phase: "idle" | "glide" | "drag" | "release" | "fling";
  sampledAt: number;
  sampledOffset: number;
}

export const scrollMotion = ui_motion as () => ScrollMotion;
export const scrollTo = ui_scroll_to as (
  state: ScrollMotion,
  offset: number,
  maximum: number
) => void;
export const scrollGlide = ui_scroll_glide as (
  state: ScrollMotion,
  delta: number,
  maximum: number
) => void;
export const scrollBegin = ui_scroll_begin as (
  state: ScrollMotion,
  maximum: number
) => void;
export const scrollDrag = ui_scroll_drag as (
  state: ScrollMotion,
  offset: number,
  maximum: number
) => void;
export const scrollRelease = ui_scroll_release as (state: ScrollMotion) => void;
export const scrollFrame = ui_scroll_frame as (
  state: ScrollMotion,
  time: number,
  maximum: number
) => boolean;
