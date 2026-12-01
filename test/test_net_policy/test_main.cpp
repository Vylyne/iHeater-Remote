#include <initializer_list>

#include <unity.h>

#include "NetPolicy.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

// Calls update() every stepMs from `from` to `to` inclusive; returns the last step.
static NetStep run(NetPolicy &p, NetInputs in, uint32_t from, uint32_t to, uint32_t stepMs) {
  NetStep s{p.mode(), false};
  uint32_t elapsed = 0;
  const uint32_t span = static_cast<uint32_t>(to - from);
  for (;;) {
    s = p.update(in, static_cast<uint32_t>(from + elapsed));
    if (elapsed >= span) break;
    elapsed += stepMs;
    if (elapsed > span) elapsed = span;
  }
  return s;
}

static NetInputs up() {
  NetInputs in;
  in.ethLink = true;
  in.ethUp = true;
  return in;
}
static NetInputs down(bool creds = false) {
  NetInputs in;
  in.hasCredentials = creds;
  return in;
}
static NetInputs withCreds(NetInputs in) {
  in.hasCredentials = true;
  return in;
}
static NetInputs joined() {
  NetInputs in;
  in.hasCredentials = true;
  in.staJoined = true;
  return in;
}

// Boots with Ethernet and no cable; falls back at 5 s.
static void bootToFallback(NetPolicy &p, bool creds) {
  p.start(true, creds, 0);
  run(p, down(creds), 0, 5000, 500);
}

// Boots with Ethernet and reaches Ethernet mode, last update at 100000.
static void bootToEthernet(NetPolicy &p, bool creds) {
  p.start(true, creds, 0);
  NetInputs in = up();
  in.hasCredentials = creds;
  run(p, in, 0, 100000, 100);
}

void test_boot_ethernet_up_immediately() {
  NetPolicy p;
  TEST_ASSERT_TRUE(p.start(true, false, 0).mode == NetMode::WaitEthernet);
  TEST_ASSERT_TRUE(p.update(up(), 800).mode == NetMode::Ethernet);
  TEST_ASSERT_TRUE(p.ethernetEverUp());
}

void test_boot_no_link_falls_back_to_setup() {
  NetPolicy p;
  NetStep s = p.start(true, false, 0);
  TEST_ASSERT_FALSE(s.join);
  s = run(p, down(), 0, 4999, 100);
  TEST_ASSERT_TRUE(s.mode == NetMode::WaitEthernet);
  s = p.update(down(), 5000);
  TEST_ASSERT_TRUE(s.mode == NetMode::SetupAp);
  TEST_ASSERT_FALSE(s.join);
}

void test_boot_no_link_with_credentials_joins() {
  NetPolicy p;
  p.start(true, true, 0);
  run(p, down(true), 0, 4999, 100);
  NetStep s = p.update(down(true), 5000);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_TRUE(s.join);
}

void test_boot_link_no_address_waits_20s() {
  NetPolicy p;
  p.start(true, false, 0);
  NetInputs in;
  in.ethLink = true;
  TEST_ASSERT_TRUE(run(p, down(), 0, 999, 100).mode == NetMode::WaitEthernet);
  TEST_ASSERT_TRUE(run(p, in, 1000, 19999, 100).mode == NetMode::WaitEthernet);
  TEST_ASSERT_TRUE(p.update(in, 20000).mode == NetMode::SetupAp);
}

void test_boot_station_times_out_to_setup() {
  NetPolicy p;
  p.start(true, true, 0);
  run(p, down(true), 0, 4999, 100);
  NetStep s = p.update(down(true), 5000);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_TRUE(s.join);
  TEST_ASSERT_TRUE(run(p, down(true), 5100, 19999, 100).mode == NetMode::Station);
  TEST_ASSERT_TRUE(p.update(down(true), 20000).mode == NetMode::SetupAp);
}

void test_late_lease_returns_to_ethernet() {
  NetPolicy p;
  bootToFallback(p, true);
  run(p, down(true), 5100, 39900, 100);
  NetInputs in = withCreds(up());
  TEST_ASSERT_TRUE(run(p, in, 40000, 44999, 100).mode != NetMode::Ethernet);
  TEST_ASSERT_TRUE(p.update(in, 45000).mode == NetMode::Ethernet);
}

void test_late_lease_after_station_stays_station_until_5s() {
  NetPolicy p;
  bootToFallback(p, true);
  p.update(joined(), 6000);
  NetInputs in = up();
  in.hasCredentials = true;
  in.staJoined = true;
  TEST_ASSERT_TRUE(run(p, in, 40000, 44999, 100).mode == NetMode::Station);
  TEST_ASSERT_TRUE(p.update(in, 45000).mode == NetMode::Ethernet);
}

void test_return_needs_5s_steady() {
  NetPolicy p;
  bootToFallback(p, false);
  TEST_ASSERT_TRUE(run(p, up(), 10000, 14000, 100).mode == NetMode::SetupAp);
  TEST_ASSERT_TRUE(p.update(down(), 14100).mode == NetMode::SetupAp);
  TEST_ASSERT_TRUE(run(p, up(), 20000, 24999, 100).mode == NetMode::SetupAp);
  TEST_ASSERT_TRUE(p.update(up(), 25000).mode == NetMode::Ethernet);
}

void test_loss_29s_no_change() {
  NetPolicy p;
  bootToEthernet(p, true);
  TEST_ASSERT_TRUE(run(p, down(true), 100100, 129999, 100).mode == NetMode::Ethernet);
  TEST_ASSERT_TRUE(p.ethernetHolding());
}

void test_loss_30s_falls_back() {
  NetPolicy p;
  bootToEthernet(p, true);
  run(p, down(true), 100100, 130099, 100);
  TEST_ASSERT_TRUE(p.mode() == NetMode::Ethernet);
  NetStep s = p.update(down(true), 130100);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_TRUE(s.join);
  TEST_ASSERT_FALSE(p.ethernetHolding());

  NetPolicy q;
  bootToEthernet(q, false);
  run(q, down(), 100100, 130099, 100);
  TEST_ASSERT_TRUE(q.mode() == NetMode::Ethernet);
  NetStep t = q.update(down(), 130100);
  TEST_ASSERT_TRUE(t.mode == NetMode::WaitEthernet);
  TEST_ASSERT_FALSE(t.join);
}

void test_flapping_cable_stays_on_ethernet() {
  NetPolicy p;
  bootToEthernet(p, true);
  uint32_t t = 100100;
  for (int i = 0; i < 75; i++) {
    TEST_ASSERT_TRUE(run(p, down(true), t, t + 2900, 100).mode == NetMode::Ethernet);
    t += 3000;
    TEST_ASSERT_TRUE(run(p, withCreds(up()), t, t + 900, 100).mode == NetMode::Ethernet);
    t += 1000;
  }
}

void test_loss_without_credentials_never_opens_setup() {
  NetPolicy p;
  bootToEthernet(p, false);
  run(p, down(), 100100, 130100, 100);
  for (uint32_t t = 130200; t <= 130100 + 600000; t += 1000) {
    TEST_ASSERT_TRUE(p.update(down(), t).mode == NetMode::WaitEthernet);
  }
}

void test_loss_station_never_opens_setup() {
  NetPolicy p;
  bootToEthernet(p, true);
  run(p, down(true), 100100, 130099, 100);
  NetStep s = p.update(down(true), 130100);
  TEST_ASSERT_TRUE(s.join);
  const uint32_t lossAt = 130100;
  for (uint32_t t = lossAt + 100; t <= lossAt + 600000; t += 100) {
    s = p.update(down(true), t);
    TEST_ASSERT_TRUE(s.mode == NetMode::Station);
    TEST_ASSERT_EQUAL((t - lossAt) % 30000 == 0, s.join);
  }
}

void test_setup_ap_stops_when_ethernet_returns() {
  NetPolicy p;
  bootToFallback(p, false);
  TEST_ASSERT_TRUE(p.mode() == NetMode::SetupAp);
  TEST_ASSERT_TRUE(run(p, up(), 6000, 10999, 100).mode == NetMode::SetupAp);
  TEST_ASSERT_TRUE(p.update(up(), 11000).mode == NetMode::Ethernet);
}

void test_loss_timer_wraps() {
  NetPolicy p;
  const uint32_t t0 = 0xFFFFFFF0u - 10000;
  p.start(true, true, t0);
  p.update(withCreds(up()), t0 + 100);
  TEST_ASSERT_TRUE(p.mode() == NetMode::Ethernet);
  const uint32_t lossAt = t0 + 1000;
  p.update(down(true), lossAt);
  TEST_ASSERT_TRUE(p.update(down(true), static_cast<uint32_t>(lossAt + 29999)).mode ==
                   NetMode::Ethernet);
  TEST_ASSERT_TRUE(p.update(down(true), static_cast<uint32_t>(lossAt + 30000)).mode ==
                   NetMode::Station);
}

// The 5 s return to Ethernet counts across a millis() wrap: from the setup
// network and from the Wi-Fi station alike.
void test_return_to_ethernet_wraps() {
  for (const bool creds : {false, true}) {
    NetPolicy p;
    const uint32_t t0 = 0xFFFFFFFFu - 8000;
    p.start(true, creds, t0);
    run(p, down(creds), t0, t0 + 5000, 500);  // no cable: falls back at 5 s
    TEST_ASSERT_TRUE(p.mode() == (creds ? NetMode::Station : NetMode::SetupAp));
    NetInputs in = up();
    in.hasCredentials = creds;
    in.staJoined = creds;
    const uint32_t upAt = static_cast<uint32_t>(0xFFFFFFFFu - 1000);  // 1 s before the wrap
    p.update(in, upAt);
    // 4999 ms later the counter has wrapped to 3998; one more millisecond is 5 s.
    TEST_ASSERT_TRUE(run(p, in, upAt + 100, static_cast<uint32_t>(upAt + 4999), 100).mode !=
                     NetMode::Ethernet);
    TEST_ASSERT_TRUE(p.update(in, static_cast<uint32_t>(upAt + 5000)).mode == NetMode::Ethernet);
    TEST_ASSERT_TRUE(p.ethernetEverUp());
  }
}

// --- Ported from the test_wifi_* cases (no Ethernet) ---

void test_c3_joined_none() {
  NetPolicy p;
  p.start(false, true, 0);
  NetStep s = p.update(joined(), 100000);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_FALSE(s.join);
}

void test_c3_reconnect_due_30s() {
  NetPolicy p;
  p.start(false, true, 0);
  p.update(joined(), 0);
  NetStep s = p.update(down(true), 30000);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_TRUE(s.join);
}

void test_c3_reconnect_not_due_29999() {
  NetPolicy p;
  p.start(false, true, 0);
  p.update(joined(), 0);
  NetStep s = p.update(down(true), 29999);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_FALSE(s.join);
}

void test_c3_ap_retry_due_120s() {
  NetPolicy p;
  TEST_ASSERT_TRUE(p.start(false, false, 0).mode == NetMode::SetupAp);
  NetStep s = p.update(down(true), 120000);
  TEST_ASSERT_TRUE(s.mode == NetMode::SetupAp);
  TEST_ASSERT_TRUE(s.join);
}

void test_c3_ap_retry_not_due() {
  NetPolicy p;
  p.start(false, false, 0);
  NetStep s = p.update(down(true), 119999);
  TEST_ASSERT_TRUE(s.mode == NetMode::SetupAp);
  TEST_ASSERT_FALSE(s.join);
}

void test_c3_ap_no_credentials_no_retry() {
  NetPolicy p;
  p.start(false, false, 0);
  NetStep s = p.update(down(), 500000);
  TEST_ASSERT_TRUE(s.mode == NetMode::SetupAp);
  TEST_ASSERT_FALSE(s.join);
}

void test_c3_wraparound() {
  NetPolicy p;
  p.start(false, true, 0xFFFFFFF0u);
  p.update(joined(), 0xFFFFFFF0u);
  NetStep s = p.update(down(true), 5);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_FALSE(s.join);
  s = p.update(down(true), 30000);
  TEST_ASSERT_TRUE(s.join);
}

void test_c3_joined_from_ap_goes_station() {
  NetPolicy p;
  p.start(false, false, 0);
  NetStep s = p.update(joined(), 1000);
  TEST_ASSERT_TRUE(s.mode == NetMode::Station);
  TEST_ASSERT_FALSE(s.join);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_boot_ethernet_up_immediately);
  RUN_TEST(test_boot_no_link_falls_back_to_setup);
  RUN_TEST(test_boot_no_link_with_credentials_joins);
  RUN_TEST(test_boot_link_no_address_waits_20s);
  RUN_TEST(test_boot_station_times_out_to_setup);
  RUN_TEST(test_late_lease_returns_to_ethernet);
  RUN_TEST(test_late_lease_after_station_stays_station_until_5s);
  RUN_TEST(test_return_needs_5s_steady);
  RUN_TEST(test_loss_29s_no_change);
  RUN_TEST(test_loss_30s_falls_back);
  RUN_TEST(test_flapping_cable_stays_on_ethernet);
  RUN_TEST(test_loss_without_credentials_never_opens_setup);
  RUN_TEST(test_loss_station_never_opens_setup);
  RUN_TEST(test_setup_ap_stops_when_ethernet_returns);
  RUN_TEST(test_loss_timer_wraps);
  RUN_TEST(test_return_to_ethernet_wraps);
  RUN_TEST(test_c3_joined_none);
  RUN_TEST(test_c3_reconnect_due_30s);
  RUN_TEST(test_c3_reconnect_not_due_29999);
  RUN_TEST(test_c3_ap_retry_due_120s);
  RUN_TEST(test_c3_ap_retry_not_due);
  RUN_TEST(test_c3_ap_no_credentials_no_retry);
  RUN_TEST(test_c3_wraparound);
  RUN_TEST(test_c3_joined_from_ap_goes_station);
  return UNITY_END();
}
