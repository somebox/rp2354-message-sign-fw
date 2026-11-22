#include "sign/module.h"

namespace sign {

void module_bits(const ModuleType& t, BitSource out[kBitsPerModule]) {
  const int ncol = t.columns();
  for (int k = 0; k < 48; ++k) {
    int driver = 2 - k / 16;       // U203 first
    int output = 15 - k % 16;      // OUT15 first
    int n = ncol - 16 * driver;    // columns on this driver
    if (n > 16) n = 16;
    out[k] = {-1, -1};
    for (int j = 1; j <= n; ++j) {
      if (col_to_out(j, n) == output) out[k].column = static_cast<int8_t>(16 * driver + j - 1);
    }
  }
  for (int k = 48; k < kBitsPerModule; ++k) {
    out[k] = {-1, static_cast<int8_t>(7 - (k - 48))};  // QH first, QA last
  }
}

}  // namespace sign
