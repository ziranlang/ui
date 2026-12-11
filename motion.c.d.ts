export function ui_motion(): unknown;

export function ui_scroll_to(state: unknown, offset: number, maximum: number): void;

export function ui_scroll_glide(state: unknown, delta: number, maximum: number): void;

export function ui_scroll_begin(state: unknown, maximum: number): void;

export function ui_scroll_drag(state: unknown, offset: number, maximum: number): void;

export function ui_scroll_release(state: unknown): void;

export function ui_picker_state(): unknown;

export function ui_animation_clock(): unknown;

export function ui_grid_rows(items: unknown, column_count: unknown): unknown;

export function ui_scroll_frame(state: unknown, time: number, maximum: number): unknown;
