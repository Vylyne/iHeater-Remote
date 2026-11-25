#pragma once

#include <stdint.h>

#include <DisplayModel.h>

namespace iheaterlink {
namespace standalone {

// The optional 128x64 I2C OLED (SSD1306, or SH1106 with
// -DIHEATER_OLED_SH1106). Read-only: it draws what policy::buildDisplayView
// decides. With no display at 0x3C, begin() returns false and the rest does
// nothing. See docs/design/2026-11-25-oled-status-display-design.md.
class OledDisplay {
 public:
  bool begin();  // Wire on the OLED pins at 400 kHz, probe 0x3C, start the driver
  bool present() const { return present_; }
  bool due(uint32_t nowMs) const;  // present() and 500 ms since the last update
  void update(const policy::DisplayInput &in, uint32_t nowMs);

 private:
  bool present_ = false;
  bool drawn_ = false;  // a frame is on the screen
  uint32_t lastUpdateMs_ = 0;
  policy::BurnInGuard guard_;
  policy::DisplayView last_;
  policy::ShiftOffset lastOffset_{0, 0};
  bool lastDimmed_ = false;
};

}  // namespace standalone
}  // namespace iheaterlink
