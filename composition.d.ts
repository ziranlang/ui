// Generated from the ZX01 image descriptor table.
export type State<T> = { readonly __state: T };

export interface Scope {
  readonly __scope: symbol;
}

export interface Composition {
  readonly __composition: symbol;
}

export declare const writeState: <T>(arg0: State<T>, arg1: T) => boolean;
export declare const readState: <T>(arg0: Scope | null, arg1: State<T>) => T;
export declare const mutableState: <T>(arg0: T) => State<T>;
export declare const remember: <T>(
  arg0: Scope,
  arg1: string | number,
  arg2: unknown[],
  arg3: () => T,
  arg4?: (arg0: T) => void
) => T;
export declare const composeGroup: <T>(
  arg0: Scope,
  arg1: string | number,
  arg2: unknown,
  arg3: unknown[],
  arg4: (arg0: Scope) => T
) => T;

export declare function disposeComposition(arg0: Composition): void;

export declare function composeView(arg0: Composition): () => any;

export declare function createComposition(
  arg0: (arg0: Scope) => any,
  arg1: () => void
): Composition;
