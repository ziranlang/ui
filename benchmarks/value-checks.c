#include "../components.h"

/* Run the same probes used for optional props, nested children and bindings. */
zx_value ui_value_checks(zx_value inputs, zx_value repeats) {
  size_t count = u_length(inputs);
  int rounds = (int)zxv_as_number(repeats);
  double checksum = 0;
  for (int r = 0; r < rounds; r++) {
    for (size_t i = 0; i < count; i++) {
      zx_value item = u_eval(u_at(inputs, i));
      checksum += 100 * u_is_object(item) + 10 * u_length(item) + u_value_number(item);
    }
  }
  return zxv_number(checksum);
}
