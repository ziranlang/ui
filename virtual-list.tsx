import { ui_row_window, ui_virtual_list } from "./content.c";
import type { Element } from "ziran";

export interface RowWindow {
  first: number;
  end: number;
  before: number;
  after: number;
}

/** Cache pure rows. Change the returned identity whenever a render input or
 * handler changes. Return undefined for rows that read live state or use effects. */
export interface RowMemo {
  /** Stable object identity reuses the row factory in desktop and browser ZX. */
  item: (index: number) => unknown;
  /** Include every render input and return the previous object only while the
   * row is current. This reuses the factory and permits native subtree reuse.
   * Return undefined for rows with live state or effects. */
  snapshot?: (index: number, previous: unknown) => unknown;
}

interface ListProps {
  id: string;
  count: () => number;
  rowHeight: number | (() => number[]);
  rowKey?: (index: number) => string;
  retain?: () => number[];
  /** Fixed heights only. Supply the complete mounted set, including any
   * focused rows, instead of viewport measurement and retain. */
  mountedRows?: () => number[];
  rowMemo?: RowMemo;
  render: (index: number) => Element;
}

export function rowWindow(
  count: number,
  rowHeight: number,
  top: number,
  height: number,
  overscan?: number
): RowWindow {
  return ui_row_window(count, rowHeight, top, height, overscan) as RowWindow;
}

export const VirtualList = ui_virtual_list as (props: ListProps) => Element;
