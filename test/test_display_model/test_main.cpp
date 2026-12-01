#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "DisplayModel.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

// --- Wi-Fi QR payload ---

void test_payload_open_network() {
  char out[80];
  const size_t n = wifiQrPayload("iHeater Remote 1A2B", "", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:iHeater Remote 1A2B;;", out);
  TEST_ASSERT_EQUAL_UINT32(strlen(out), n);
}

void test_payload_short_password_is_open() {
  // Matches startAccessPoint: a password under 8 characters means open.
  char out[80];
  wifiQrPayload("Net", "1234567", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:Net;;", out);
}

void test_payload_null_password_is_open() {
  char out[80];
  wifiQrPayload("Net", nullptr, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:Net;;", out);
}

void test_payload_with_password() {
  char out[80];
  wifiQrPayload("iHeater Remote 1A2B", "abcd2345", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:iHeater Remote 1A2B;P:abcd2345;;", out);
}

void test_payload_escapes_specials() {
  char out[80];
  wifiQrPayload("a;b:c", "p\\w,\"x\"yz", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\;b\\:c;P:p\\\\w\\,\\\"x\\\"yz;;", out);
}

void test_payload_too_small_buffer() {
  char out[10];
  TEST_ASSERT_EQUAL_UINT32(0, wifiQrPayload("iHeater Remote 1A2B", "", out, sizeof out));
}

void test_payload_exact_buffer() {
  // "WIFI:T:nopass;S:Net;;" is 21 characters: 22 bytes with the NUL fit.
  char out[22];
  TEST_ASSERT_EQUAL_UINT32(21, wifiQrPayload("Net", "", out, sizeof out));
  char small[21];
  TEST_ASSERT_EQUAL_UINT32(0, wifiQrPayload("Net", "", small, sizeof small));
}

void test_qr_fit_limit() {
  TEST_ASSERT_TRUE(wifiQrFits(53));
  TEST_ASSERT_FALSE(wifiQrFits(54));
  TEST_ASSERT_FALSE(wifiQrFits(0));
}

// --- signal bars ---

void test_rssi_bars() {
  TEST_ASSERT_EQUAL_UINT8(0, rssiBars(-40, false));
  TEST_ASSERT_EQUAL_UINT8(4, rssiBars(-55, true));
  TEST_ASSERT_EQUAL_UINT8(3, rssiBars(-56, true));
  TEST_ASSERT_EQUAL_UINT8(2, rssiBars(-75, true));
  TEST_ASSERT_EQUAL_UINT8(1, rssiBars(-90, true));
}

// --- wrapping ---

void test_wrap_words() {
  char lines[3][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(2, wrapText("heater over-temperature", 21, lines, 3));
  TEST_ASSERT_EQUAL_STRING("heater", lines[0]);
  TEST_ASSERT_EQUAL_STRING("over-temperature", lines[1]);
}

void test_wrap_truncates_to_max_lines() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(
      2, wrapText("No remote clears left: power-cycle the iHeater now please", 21, lines, 2));
  TEST_ASSERT_EQUAL_STRING("No remote clears", lines[0]);
  TEST_ASSERT_EQUAL_STRING("left: power-cycle the", lines[1]);
}

void test_wrap_cuts_long_word() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(2, wrapText("abcdefghij", 4, lines, 2));
  TEST_ASSERT_EQUAL_STRING("abcd", lines[0]);
  TEST_ASSERT_EQUAL_STRING("efgh", lines[1]);
}

void test_wrap_empty() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(0, wrapText("", 21, lines, 2));
  TEST_ASSERT_EQUAL_UINT32(0, wrapText(nullptr, 21, lines, 2));
}

// Bytes: row r is out[2r], out[2r+1]; x 0..7 are bits 0..7 of the first.
static bool lit(const uint8_t *g, int x, int y) { return (g[y * 2 + x / 8] >> (x % 8)) & 1; }

void test_wifi_icon_layers_compose() {
  uint8_t g[kWifiIconBytes];
  for (uint8_t bars = 0; bars <= 4; ++bars) {
    composeWifiIcon(bars, g);
    TEST_ASSERT_TRUE(lit(g, 7, 10));  // the dot, always
    TEST_ASSERT_TRUE(lit(g, 8, 11));
    TEST_ASSERT_EQUAL(bars >= 1, lit(g, 6, 7));  // arc 1 solid pixel
    TEST_ASSERT_EQUAL(bars >= 2, lit(g, 5, 4));  // arc 2
    TEST_ASSERT_EQUAL(bars >= 3, lit(g, 5, 0));  // arc 3
    TEST_ASSERT_EQUAL(bars >= 3, lit(g, 3, 0));
  }
  composeWifiIcon(3, g);
  TEST_ASSERT_EQUAL_HEX8(0xF8, g[0]);  // arc 3 top row, x3..12
  TEST_ASSERT_EQUAL_HEX8(0x1F, g[1]);
  composeWifiIcon(0, g);
  TEST_ASSERT_EQUAL_HEX8(0x50, g[0]);  // dotted arc 3
  TEST_ASSERT_EQUAL_HEX8(0x15, g[1]);
  TEST_ASSERT_EQUAL_HEX8(0x80, g[20]);  // dot kept
  TEST_ASSERT_EQUAL_HEX8(0x01, g[21]);
}

// --- screen model ---

DisplayInput base() {
  DisplayInput in;
  in.wifiUp = true;
  in.rssiDbm = -60;
  in.ip = "192.168.81.77";
  return in;
}

void assertRows(const DisplayView &v, const char *a, const char *b, const char *c, const char *d) {
  TEST_ASSERT_EQUAL_STRING(a, v.lines[0]);
  TEST_ASSERT_EQUAL_STRING(b, v.lines[1]);
  TEST_ASSERT_EQUAL_STRING(c, v.lines[2]);
  TEST_ASSERT_EQUAL_STRING(d, v.lines[3]);
}

void test_status_manual_off() {
  const DisplayView v = buildDisplayView(base());
  TEST_ASSERT_EQUAL(Screen::Status, v.screen);
  assertRows(v, "MANUAL", "Off", "", "192.168.81.77");
  TEST_ASSERT_EQUAL_UINT8(3, v.bars);
  TEST_ASSERT_EQUAL(LastLine::Ip, v.lastLine);
}

void test_status_heating_with_air() {
  DisplayInput in = base();
  in.heating = true;
  in.targetC = 55;
  in.airT10 = 475;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL_STRING("Heating to 55\xC2\xB0" "C", v.lines[1]);
  TEST_ASSERT_EQUAL_STRING("Air 48\xC2\xB0" "C", v.lines[2]);
}

void test_status_air_rounds_negative() {
  DisplayInput in = base();
  in.airT10 = -15;
  TEST_ASSERT_EQUAL_STRING("Air -2\xC2\xB0" "C", buildDisplayView(in).lines[2]);
}

void test_status_override_label() {
  DisplayInput in = base();
  in.klipperSource = true;
  in.klipper = KlipperLink::Ready;
  in.overrideActive = true;
  TEST_ASSERT_EQUAL_STRING("OVERRIDE", buildDisplayView(in).lines[0]);
}

void test_status_klipper_label() {
  DisplayInput in = base();
  in.klipperSource = true;
  in.klipper = KlipperLink::Ready;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL_STRING("KLIPPER", v.lines[0]);
  TEST_ASSERT_EQUAL_STRING("192.168.81.77", v.lines[3]);
}

void test_status_wifi_down_shows_slashed_icon() {
  DisplayInput in = base();
  in.wifiUp = false;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(LinkIcon::WifiDown, v.link);
  TEST_ASSERT_EQUAL_UINT8(0, v.bars);
  TEST_ASSERT_EQUAL_STRING("192.168.81.77", v.lines[3]);
  TEST_ASSERT_EQUAL(LastLine::Ip, v.lastLine);
}

void test_status_wifi_icon_with_bars() {
  DisplayInput in = base();
  in.rssiDbm = -60;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(LinkIcon::Wifi, v.link);
  TEST_ASSERT_TRUE(v.bars > 0);
}

void test_status_ethernet_icon() {
  DisplayInput in = base();
  in.wifiUp = false;
  in.ethernet = true;
  in.ip = "10.0.0.5";
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(LinkIcon::Ethernet, v.link);
  TEST_ASSERT_EQUAL_UINT8(0, v.bars);
  TEST_ASSERT_EQUAL_STRING("10.0.0.5", v.lines[3]);
  TEST_ASSERT_EQUAL(LastLine::Ip, v.lastLine);
}

void test_status_ethernet_no_link_icon() {
  DisplayInput in = base();
  in.wifiUp = false;
  in.ethNoLink = true;
  in.ip = "";
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(LinkIcon::EthernetDown, v.link);
  TEST_ASSERT_EQUAL_UINT8(0, v.bars);
  for (int i = 0; i < 4; ++i) {
    TEST_ASSERT_NULL(strstr(v.lines[i], "Wi-Fi"));
    TEST_ASSERT_NULL(strstr(v.lines[i], "Ethernet"));
  }
}

void test_ethernet_wins_over_wifi_flags() {
  DisplayInput in = base();
  in.wifiUp = false;
  in.ethernet = true;
  TEST_ASSERT_EQUAL(LinkIcon::Ethernet, buildDisplayView(in).link);
  in.ethNoLink = true;
  TEST_ASSERT_EQUAL(LinkIcon::Ethernet, buildDisplayView(in).link);
}

void test_status_iheater_lost_hides_stale_reading() {
  DisplayInput in = base();
  in.airT10 = 480;
  in.iheaterLost = true;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(Screen::Status, v.screen);
  TEST_ASSERT_EQUAL_STRING("", v.lines[2]);
  TEST_ASSERT_EQUAL_STRING("iHeater: no reply", v.lines[3]);
  TEST_ASSERT_EQUAL(LastLine::Iheater, v.lastLine);
}

void test_iheater_lost_hides_stale_fault() {
  DisplayInput in = base();
  in.hasFault = true;
  in.faultName = "air thermistor open";
  in.iheaterLost = true;
  TEST_ASSERT_EQUAL(Screen::Status, buildDisplayView(in).screen);
}

void test_wifi_down_keeps_iheater_line() {
  DisplayInput in = base();
  in.wifiUp = false;
  in.iheaterLost = true;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL_STRING("iHeater: no reply", v.lines[3]);
  TEST_ASSERT_EQUAL(LinkIcon::WifiDown, v.link);
}

void test_iheater_lost_beats_klipper() {
  DisplayInput in = base();
  in.klipperSource = true;
  in.klipper = KlipperLink::Connecting;
  in.iheaterLost = true;
  TEST_ASSERT_EQUAL_STRING("iHeater: no reply", buildDisplayView(in).lines[3]);
}

void test_status_klipper_not_ready() {
  DisplayInput in = base();
  in.klipperSource = true;
  in.klipper = KlipperLink::NotReady;
  DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL_STRING("Klipper: not ready", v.lines[3]);
  TEST_ASSERT_EQUAL(LastLine::Klipper, v.lastLine);
  in.klipper = KlipperLink::Connecting;
  TEST_ASSERT_EQUAL_STRING("Klipper: connecting", buildDisplayView(in).lines[3]);
}

void test_status_timer_formats() {
  DisplayInput in = base();
  in.timerActive = true;
  in.timerRemainingS = 5000;
  DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL_STRING("1h 23m left", v.lines[3]);
  TEST_ASSERT_EQUAL(LastLine::Timer, v.lastLine);
  in.timerRemainingS = 1380;
  TEST_ASSERT_EQUAL_STRING("23m left", buildDisplayView(in).lines[3]);
  in.timerRemainingS = 45;
  TEST_ASSERT_EQUAL_STRING("45s left", buildDisplayView(in).lines[3]);
}

void test_status_update_beats_everything() {
  DisplayInput in = base();
  in.wifiUp = false;
  in.update = UpdateKind::Remote;
  DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL_STRING("Updating Remote", v.lines[3]);
  TEST_ASSERT_EQUAL(LastLine::Update, v.lastLine);
  in.update = UpdateKind::Iheater;
  in.updatePct = 42;
  TEST_ASSERT_EQUAL_STRING("Updating iHeater 42%", buildDisplayView(in).lines[3]);
}

DisplayInput faulted() {
  DisplayInput in = base();
  in.hasFault = true;
  in.faultName = "heater over-temperature";
  return in;
}

void test_fault_screen_rows() {
  const DisplayView v = buildDisplayView(faulted());
  TEST_ASSERT_EQUAL(Screen::Fault, v.screen);
  assertRows(v, "FAULT", "heater", "over-temperature", "Clearing when safe");
}

void test_fault_hint_order() {
  DisplayInput in = faulted();
  in.clear = ClearPhase::AwaitRestart;
  in.clearAllowed = false;
  TEST_ASSERT_EQUAL_STRING("Waiting for the iHeater to restart", buildDisplayView(in).lines[3]);
  in.clear = ClearPhase::Blocked;
  TEST_ASSERT_EQUAL_STRING("Could not erase it: power-cycle the iHeater",
                           buildDisplayView(in).lines[3]);
  in.clear = ClearPhase::Idle;
  in.clearsLeft = 0;
  TEST_ASSERT_EQUAL_STRING("Needs MODE at power-on", buildDisplayView(in).lines[3]);
  in.clearAllowed = true;
  TEST_ASSERT_EQUAL_STRING("No remote clears left: power-cycle the iHeater",
                           buildDisplayView(in).lines[3]);
  in.clearsLeft = 2;
  TEST_ASSERT_EQUAL_STRING("Clearing when safe", buildDisplayView(in).lines[3]);
}

DisplayInput setupMode() {
  DisplayInput in = base();
  in.wifiUp = false;
  in.apMode = true;
  in.apSsid = "iHeater Remote 1A2B";
  in.apIp = "192.168.4.1";
  return in;
}

void test_fault_beats_setup() {
  DisplayInput in = setupMode();
  in.hasFault = true;
  in.faultName = "air thermistor open";
  TEST_ASSERT_EQUAL(Screen::Fault, buildDisplayView(in).screen);
}

void test_fault_and_secured_setup_alternate() {
  DisplayInput in = setupMode();
  in.apPassword = "abcdefghijkm";
  in.hasFault = true;
  in.faultName = "air thermistor open";
  in.nowMs = 0;
  TEST_ASSERT_EQUAL(Screen::Fault, buildDisplayView(in).screen);
  in.nowMs = 4999;
  TEST_ASSERT_EQUAL(Screen::Fault, buildDisplayView(in).screen);
  in.nowMs = 5000;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(Screen::Setup, v.screen);
  TEST_ASSERT_TRUE(v.showQr);
  in.nowMs = 10000;
  TEST_ASSERT_EQUAL(Screen::Fault, buildDisplayView(in).screen);
}

void test_lost_link_fault_secured_setup_shows_setup() {
  DisplayInput in = setupMode();
  in.apPassword = "abcdefghijkm";
  in.iheaterLost = true;
  in.hasFault = true;
  in.faultName = "air thermistor open";
  in.nowMs = 0;
  TEST_ASSERT_EQUAL(Screen::Setup, buildDisplayView(in).screen);
}

void test_setup_qr_long_password_hidden() {
  DisplayInput in = setupMode();
  in.apPassword = "abcdefghijklm";  // 13 characters: too wide beside the QR
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_TRUE(v.showQr);
  assertRows(v, "Scan to join", "iHeater Remote 1A2B", "", "192.168.4.1");
}

void test_setup_qr() {
  const DisplayView v = buildDisplayView(setupMode());
  TEST_ASSERT_EQUAL(Screen::Setup, v.screen);
  TEST_ASSERT_TRUE(v.showQr);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:iHeater Remote 1A2B;;", v.qrPayload);
  assertRows(v, "Scan to join", "iHeater Remote 1A2B", "", "192.168.4.1");
}

void test_setup_qr_shows_password() {
  DisplayInput in = setupMode();
  in.apPassword = "abcdefghijkm";
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_TRUE(v.showQr);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:iHeater Remote 1A2B;P:abcdefghijkm;;", v.qrPayload);
  assertRows(v, "Scan to join", "iHeater Remote 1A2B", "abcdefghijkm", "192.168.4.1");
}

void test_setup_no_fit_shows_text() {
  DisplayInput in = setupMode();
  in.apPassword = "0123456789012345678901234567890123456789";
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(Screen::Setup, v.screen);
  TEST_ASSERT_FALSE(v.showQr);
  assertRows(v, "Join the Wi-Fi", "iHeater Remote 1A2B", "Password:",
             "0123456789012345678901234567890123456789");
}

void test_setup_qr_failed_shows_text() {
  DisplayInput in = setupMode();
  in.apPassword = "hunter22";
  in.qrFailed = true;
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_FALSE(v.showQr);
  TEST_ASSERT_EQUAL_STRING("", v.qrPayload);
  assertRows(v, "Join the Wi-Fi", "iHeater Remote 1A2B", "Password:", "hunter22");
}

void test_setup_beats_pairing() {
  DisplayInput in = setupMode();
  in.klipperSource = true;
  in.unpaired = true;
  in.pairToken = "ABCD-2345";
  TEST_ASSERT_EQUAL(Screen::Setup, buildDisplayView(in).screen);
}

void test_non_status_screens_have_no_link_icon() {
  const DisplayView s = buildDisplayView(setupMode());
  TEST_ASSERT_EQUAL(LinkIcon::None, s.link);
  TEST_ASSERT_EQUAL_UINT8(0, s.bars);
  const DisplayView f = buildDisplayView(faulted());
  TEST_ASSERT_EQUAL(LinkIcon::None, f.link);
  TEST_ASSERT_EQUAL_UINT8(0, f.bars);
}

void test_pairing_screen() {
  DisplayInput in = base();
  in.klipperSource = true;
  in.unpaired = true;
  in.pairToken = "ABCD-2345";
  const DisplayView v = buildDisplayView(in);
  TEST_ASSERT_EQUAL(Screen::Pairing, v.screen);
  assertRows(v, "NOT PAIRED", "Klipper needs", "remote_token:", "ABCD-2345");
}

// --- burn-in ---

DisplayView statusWith(const char *air, uint8_t bars, const char *last, LastLine kind) {
  DisplayView v = buildDisplayView(base());
  snprintf(v.lines[2], kLineChars, "%s", air);
  v.bars = bars;
  snprintf(v.lines[3], kLineChars, "%s", last);
  v.lastLine = kind;
  return v;
}

void test_meaningful_ignores_air_bars_timer() {
  const DisplayView a = statusWith("Air 47\xC2\xB0" "C", 3, "23m left", LastLine::Timer);
  const DisplayView b = statusWith("Air 48\xC2\xB0" "C", 2, "22m left", LastLine::Timer);
  TEST_ASSERT_FALSE(meaningfulChange(a, b));
}

void test_meaningful_link() {
  DisplayView a = buildDisplayView(base());
  DisplayView b = a;
  b.link = LinkIcon::WifiDown;
  TEST_ASSERT_TRUE(meaningfulChange(a, b));
  b = a;
  a.bars = 3;
  b.bars = 1;
  TEST_ASSERT_FALSE(meaningfulChange(a, b));
}

void test_meaningful_heating_change() {
  DisplayInput in = base();
  const DisplayView a = buildDisplayView(in);
  in.heating = true;
  in.targetC = 55;
  TEST_ASSERT_TRUE(meaningfulChange(a, buildDisplayView(in)));
}

void test_meaningful_lastline_kind() {
  const DisplayView a = statusWith("", 3, "192.168.81.77", LastLine::Ip);
  const DisplayView b = statusWith("", 3, "Klipper: connecting", LastLine::Klipper);
  TEST_ASSERT_TRUE(meaningfulChange(a, b));
}

void test_meaningful_source_change() {
  DisplayInput in = base();
  in.klipperSource = true;
  in.klipper = KlipperLink::Ready;
  const DisplayView a = buildDisplayView(in);
  in.overrideActive = true;
  TEST_ASSERT_TRUE(meaningfulChange(a, buildDisplayView(in)));
}

void test_meaningful_screen_change() {
  TEST_ASSERT_TRUE(meaningfulChange(buildDisplayView(base()), buildDisplayView(faulted())));
}

void test_meaningful_fault_rows() {
  DisplayInput in = faulted();
  const DisplayView a = buildDisplayView(in);
  in.clearsLeft = 0;
  TEST_ASSERT_TRUE(meaningfulChange(a, buildDisplayView(in)));
  TEST_ASSERT_FALSE(meaningfulChange(a, buildDisplayView(faulted())));
}

void assertOffset(const BurnInGuard &g, uint32_t now, uint8_t dx, uint8_t dy) {
  const ShiftOffset o = g.offset(now);
  TEST_ASSERT_EQUAL_UINT8(dx, o.dx);
  TEST_ASSERT_EQUAL_UINT8(dy, o.dy);
}

void test_burnin_shift_cycle() {
  BurnInGuard g;
  g.start(0);
  assertOffset(g, 59999, 0, 0);
  assertOffset(g, 60000, 1, 0);
  assertOffset(g, 4 * 60000, 3, 1);
  assertOffset(g, 7 * 60000, 0, 1);
  assertOffset(g, 8 * 60000, 0, 0);
}

void test_burnin_dims_after_5_min() {
  BurnInGuard g;
  g.start(0);
  TEST_ASSERT_FALSE(g.dimmed(299999));
  TEST_ASSERT_TRUE(g.dimmed(300000));
  g.noteMeaningfulChange(300000);
  TEST_ASSERT_FALSE(g.dimmed(300001));
}

void test_burnin_wraps() {
  BurnInGuard g;
  const uint32_t start = 0xFFFFF000u;
  g.start(start);
  TEST_ASSERT_TRUE(g.dimmed(start + 300000u));  // wrapped past zero
  TEST_ASSERT_FALSE(g.dimmed(start + 299999u));
  assertOffset(g, start + 60000u, 1, 0);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_payload_open_network);
  RUN_TEST(test_payload_short_password_is_open);
  RUN_TEST(test_payload_null_password_is_open);
  RUN_TEST(test_payload_with_password);
  RUN_TEST(test_payload_escapes_specials);
  RUN_TEST(test_payload_too_small_buffer);
  RUN_TEST(test_payload_exact_buffer);
  RUN_TEST(test_qr_fit_limit);
  RUN_TEST(test_rssi_bars);
  RUN_TEST(test_wrap_words);
  RUN_TEST(test_wrap_truncates_to_max_lines);
  RUN_TEST(test_wrap_cuts_long_word);
  RUN_TEST(test_wrap_empty);
  RUN_TEST(test_wifi_icon_layers_compose);
  RUN_TEST(test_status_manual_off);
  RUN_TEST(test_status_heating_with_air);
  RUN_TEST(test_status_air_rounds_negative);
  RUN_TEST(test_status_override_label);
  RUN_TEST(test_status_klipper_label);
  RUN_TEST(test_status_wifi_down_shows_slashed_icon);
  RUN_TEST(test_status_wifi_icon_with_bars);
  RUN_TEST(test_status_ethernet_icon);
  RUN_TEST(test_status_ethernet_no_link_icon);
  RUN_TEST(test_ethernet_wins_over_wifi_flags);
  RUN_TEST(test_status_iheater_lost_hides_stale_reading);
  RUN_TEST(test_iheater_lost_hides_stale_fault);
  RUN_TEST(test_wifi_down_keeps_iheater_line);
  RUN_TEST(test_iheater_lost_beats_klipper);
  RUN_TEST(test_status_klipper_not_ready);
  RUN_TEST(test_status_timer_formats);
  RUN_TEST(test_status_update_beats_everything);
  RUN_TEST(test_fault_screen_rows);
  RUN_TEST(test_fault_hint_order);
  RUN_TEST(test_fault_beats_setup);
  RUN_TEST(test_fault_and_secured_setup_alternate);
  RUN_TEST(test_lost_link_fault_secured_setup_shows_setup);
  RUN_TEST(test_setup_qr_long_password_hidden);
  RUN_TEST(test_setup_qr);
  RUN_TEST(test_setup_qr_shows_password);
  RUN_TEST(test_setup_no_fit_shows_text);
  RUN_TEST(test_setup_qr_failed_shows_text);
  RUN_TEST(test_setup_beats_pairing);
  RUN_TEST(test_non_status_screens_have_no_link_icon);
  RUN_TEST(test_pairing_screen);
  RUN_TEST(test_meaningful_ignores_air_bars_timer);
  RUN_TEST(test_meaningful_link);
  RUN_TEST(test_meaningful_heating_change);
  RUN_TEST(test_meaningful_lastline_kind);
  RUN_TEST(test_meaningful_source_change);
  RUN_TEST(test_meaningful_screen_change);
  RUN_TEST(test_meaningful_fault_rows);
  RUN_TEST(test_burnin_shift_cycle);
  RUN_TEST(test_burnin_dims_after_5_min);
  RUN_TEST(test_burnin_wraps);
  return UNITY_END();
}
