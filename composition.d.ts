// Generated from the ZX01 image descriptor table.
export type State<T> = { readonly __state: T };

export interface Scope {
  readonly __scope: symbol;
}

export interface Composition {
  readonly __composition: symbol;
}

export interface ListWindow {
  id: string;
  count: () => number;
  rowHeight: number | (() => number[]);
  rowKey?: (arg0: number) => string;
  retain?: () => number[];
  mountedRows?: () => number[];
  version?: unknown;
  render: (arg0: Scope, arg1: number) => any;
}

export interface LazyWindow {
  id: string;
  rowHeight: number | (() => number[]);
  retain?: () => number[];
  mountedRows?: () => number[];
  version?: unknown;
}

export interface LazySection {
  items: number | any[];
  key?: (arg0: any) => string | number;
  contentType?: (arg0: any) => any;
  render: (arg0: Scope, arg1: any) => any;
}

export interface ScaffoldSlots {
  topBar?: (arg0: Scope) => any;
  bottomBar?: (arg0: Scope) => any;
  snackbarHost?: (arg0: Scope) => any;
  contentWindowInsets?: ScaffoldPadding;
}

export interface ScaffoldPadding {
  top: number | (() => number);
  bottom: number | (() => number);
  left: number | (() => number);
  right: number | (() => number);
}

export interface AlertDialogOptions {
  onDismissRequest: () => void;
  confirmButton: (arg0: Scope) => any;
  dismissButton?: (arg0: Scope) => any;
  icon?: (arg0: Scope) => any;
  title?: (arg0: Scope) => any;
  text?: (arg0: Scope) => any;
}

export interface ButtonOptions {
  onClick: () => void;
  description?: string;
  stateDescription?: string;
  liveRegion?: string;
  modifier?: string;
  enabled?: boolean;
  shape?: number;
  colors?: ButtonColors;
  contentPadding?: number;
  content: (arg0: Scope, arg1: { axis: string }) => any;
}

export interface ButtonColors {
  containerColor?: number;
  contentColor?: number;
  disabledContainerColor?: number;
  disabledContentColor?: number;
}

export interface MaterialOptions {
  painter?: { readonly __ziranResource: number };
  alignment?: string;
  contentScale?: string;
  imageVector?: string[];
  contentDescription?: string | null;
  tint?: number;
  modifier?: string;
  thickness?: number;
  onDraw?: (arg0: any) => void;
  colorScheme?: any;
  pointerKeys?: any[];
  tap?: (arg0: any, arg1: any) => void;
  horizontalDrag?: (arg0: any, arg1: any) => void;
  shapes?: any;
  typography?: any;
  shape?: number;
  text?: string;
  style?: any;
  fontSize?: number;
  lineHeight?: number;
  fontWeight?: number;
  letterSpacing?: number;
  overflow?: string;
  textAlign?: string;
  softWrap?: boolean;
  minLines?: number;
  maxLines?: number;
  containerColor?: number;
  tonalElevation?: number;
  enabled?: boolean;
  selected?: boolean;
  onClick?: () => void;
  alwaysShowLabel?: boolean;
  label?: (arg0: Scope) => any;
  icon?: (arg0: Scope) => any;
  leadingIcon?: (arg0: Scope) => any;
  trailingIcon?: (arg0: Scope) => any;
  description?: string;
  stateDescription?: string;
  liveRegion?: string;
  progress?: () => number;
  trackColor?: number;
  value?: number;
  valueRange?: number[];
  steps?: number;
  onValueChange?: (arg0: string) => void;
  onValueChangeFinished?: () => void;
  checked?: boolean;
  onCheckedChange?: ((arg0: boolean) => void) | null;
  color?: number;
  contentColor?: number;
  colors?: ButtonColors | NavigationColors;
  content?: (arg0: Scope, arg1: any) => any;
  headlineContent?: (arg0: Scope) => any;
  supportingContent?: (arg0: Scope) => any;
  trailingContent?: (arg0: Scope) => any;
  leadingContent?: (arg0: Scope) => any;
  overlineContent?: (arg0: Scope) => any;
}

export interface NavigationColors {
  selectedIconColor?: number;
  selectedTextColor?: number;
  indicatorColor?: number;
  unselectedIconColor?: number;
  unselectedTextColor?: number;
  disabledIconColor?: number;
  disabledTextColor?: number;
}

export interface OutlinedFieldOptions {
  value: string;
  onValueChange: (arg0: string) => void;
  description?: string;
  stateDescription?: string;
  liveRegion?: string;
  modifier?: string;
  enabled?: boolean;
  readOnly?: boolean;
  isError?: boolean;
  singleLine?: boolean;
  minLines?: number;
  maxLines?: number;
  label?: ((arg0: Scope) => any) | null;
  placeholder?: ((arg0: Scope) => any) | null;
  leadingIcon?: ((arg0: Scope) => any) | null;
  trailingIcon?: ((arg0: Scope) => any) | null;
  supportingText?: ((arg0: Scope) => any) | null;
  keyboardOptions?:
    | "text"
    | "ascii"
    | "number"
    | "password"
    | "number-password"
    | "uri"
    | "email"
    | "phone"
    | "decimal";
  visualTransformation?: "none" | "password";
}

export interface FlowRowOptions {
  description?: string;
  stateDescription?: string;
  liveRegion?: string;
  modifier?: string;
  horizontalArrangement?: number | string;
  verticalArrangement?: number | string;
  itemVerticalAlignment?: string;
  content: (arg0: Scope, arg1: FlowRowScope) => any;
}

export interface FlowRowScope {
  readonly __flowRowScope: symbol;
}

export interface LinearOptions {
  activate?: () => void;
  semanticChecked?: boolean;
  semanticSelected?: boolean;
  afterSemantics?: string;
  cornerGradient?: string;
  scroll?: {
    state: State<number>;
    horizontal: boolean;
    outer: string;
    inner: string;
    move: (arg0: string, arg1: number | null, arg2: number | null) => boolean;
  };
  description?: string;
  stateDescription?: string;
  liveRegion?: string;
  modifier?: string;
  verticalArrangement?: number | string;
  horizontalArrangement?: number | string;
  horizontalAlignment?: string;
  verticalAlignment?: string;
  content: (arg0: Scope, arg1: { axis: string }) => any;
}

export interface BoxOptions {
  activate?: () => void;
  semanticChecked?: boolean;
  semanticSelected?: boolean;
  afterSemantics?: string;
  cornerGradient?: string;
  description?: string;
  stateDescription?: string;
  liveRegion?: string;
  modifier?: string;
  contentAlignment?: string;
  nativeView?: string;
  content?: (arg0: Scope, arg1: BoxScope) => any;
}

export interface BoxScope {
  readonly __boxScope: symbol;
}

export declare const writeState: <T>(arg0: State<T>, arg1: T) => boolean;
export declare const readState: <T>(arg0: Scope | null, arg1: State<T>) => T;
export declare const mutableState: <T>(arg0: T) => State<T>;
export declare const rememberSaveableState: <T>(
  arg0: Scope,
  arg1: string | number,
  arg2: unknown[],
  arg3: () => State<T>
) => State<T>;

export declare function restoreComposition(
  arg0: Composition,
  arg1: unknown[],
  arg2?: (arg0: any) => unknown
): void;

export declare function saveComposition(
  arg0: Composition,
  arg1?: (arg0: any) => unknown
): unknown[];

export declare const remember: <T>(
  arg0: Scope,
  arg1: string | number,
  arg2: unknown[],
  arg3: () => T,
  arg4?: (arg0: T) => void
) => T;

export declare function composeEffect(
  arg0: Scope,
  arg1: string | number,
  arg2: unknown[],
  arg3: () => () => void
): void;

export declare function observeResume(
  arg0: () => string,
  arg1: (arg0: (arg0: string) => void) => () => void,
  arg2: () => () => void
): () => void;

export declare const composeGroup: <T>(
  arg0: Scope,
  arg1: string | number,
  arg2: unknown,
  arg3: unknown[],
  arg4: (arg0: Scope) => T
) => T;
export declare const composeKeyed: <T>(
  arg0: Scope,
  arg1: string | number,
  arg2: unknown[],
  arg3: (arg0: Scope) => T
) => T;

export declare function disposeComposition(arg0: Composition): void;

export declare function composeView(arg0: Composition): () => any;

export declare function composeList(
  arg0: Scope,
  arg1: string | number,
  arg2: ListWindow
): import("ziran").Element;

export declare function composeLazyList(
  arg0: Scope,
  arg1: string | number,
  arg2: LazyWindow,
  arg3: LazySection[]
): import("ziran").Element;

export declare function emitLazyColumn(
  arg0: Scope,
  arg1: string,
  arg2: any,
  arg3: LazySection[]
): void;

export declare function scrollList(arg0: State<any>, arg1: number): void;

export declare function emitScaffold(
  arg0: Scope,
  arg1: string,
  arg2: ScaffoldSlots,
  arg3: (arg0: Scope, arg1: ScaffoldPadding) => any
): void;

export declare function emitAlertDialog(
  arg0: Scope,
  arg1: string,
  arg2: AlertDialogOptions
): void;

export declare function emitButton(
  arg0: Scope,
  arg1: string,
  arg2: string,
  arg3: ButtonOptions
): void;

export declare function materialValue(arg0: Scope, arg1: string): any;

export declare function materialColor(arg0: number): string;

export declare function emitMaterial(
  arg0: Scope,
  arg1: string,
  arg2: string,
  arg3: MaterialOptions
): void;

export declare function emitOutlinedField(
  arg0: Scope,
  arg1: string,
  arg2: OutlinedFieldOptions
): void;

export declare function emitFlowRow(
  arg0: Scope,
  arg1: string,
  arg2: FlowRowOptions
): void;

export declare function emitLinear(
  arg0: Scope,
  arg1: string,
  arg2: string,
  arg3: LinearOptions
): void;

export declare function emitBox(arg0: Scope, arg1: string, arg2: BoxOptions): void;

export declare function setFontScale(arg0: Composition, arg1: number): void;

export declare function compositionContext(arg0: Scope): unknown;

export declare function bindCompositionContext(arg0: Scope, arg1: object): void;

export declare function createComposition(
  arg0: (arg0: Scope) => any,
  arg1: (arg0: boolean) => void,
  arg2?: (arg0: string, arg1: any, arg2: LazySection[]) => LazyWindow
): Composition;
