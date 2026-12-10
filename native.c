#include "native.h"
void ui_motion_register(ZxRuntime *r);
void ui_surfaces_register(ZxRuntime *r);
void ui_content_register(ZxRuntime *r);
void ui_measure_register(ZxRuntime *r);
void ui_drag_register(ZxRuntime *r);
void ui_press_register(ZxRuntime *r);
void ui_picker_register(ZxRuntime *r);
void ui_rich_editor_register(ZxRuntime *r);

void zx_ui_components_register(ZxRuntime *r, void *host) {
  (void)host;
  ui_motion_register(r);
  ui_surfaces_register(r);
  ui_content_register(r);
  ui_measure_register(r);
  ui_drag_register(r);
  ui_press_register(r);
  ui_picker_register(r);
  ui_rich_editor_register(r);
}
