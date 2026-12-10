import { native } from "ziran";
// Group numbered choices into rows. columns must be a positive integer.
export const gridRows: (items: number[], columns: number) => number[][] =
  native("ui.gridRows");
