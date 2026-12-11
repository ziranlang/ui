import { ui_grid_rows } from "./motion.c";
// Group numbered choices into rows. columns must be a positive integer.
export const gridRows = ui_grid_rows as (
  items: number[],
  columns: number
) => number[][];
