#include <string.h>

#include <string>

#include <unity.h>

#include "WifiForm.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

namespace {
void expectError(WifiFormError want, const char *ssid, const char *password,
                 const char *configured) {
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(want),
                          static_cast<uint8_t>(checkWifiForm(ssid, password, configured)));
}
}  // namespace

void test_blank_ssid_leaves_wifi_alone() {
  // Whatever the password says, a form without a network name changes nothing.
  expectError(WifiFormError::None, "", "", "");
  expectError(WifiFormError::None, "", "short", "home");
  expectError(WifiFormError::None, "", std::string(80, 'x').c_str(), "home");
}

void test_new_network_with_good_password() {
  expectError(WifiFormError::None, "workshop", "hunter22!", "home");
  expectError(WifiFormError::None, "workshop", "12345678", "");
}

void test_short_password_is_invalid() {
  // The reviewer's case: a seven-character password on a combined save.
  expectError(WifiFormError::Invalid, "workshop", "1234567", "home");
  expectError(WifiFormError::Invalid, "home", "a", "home");
}

void test_password_length_limits() {
  expectError(WifiFormError::None, "workshop", std::string(64, 'p').c_str(), "home");
  expectError(WifiFormError::Invalid, "workshop", std::string(65, 'p').c_str(), "home");
}

void test_ssid_length_limits() {
  expectError(WifiFormError::None, std::string(32, 's').c_str(), "12345678", "home");
  expectError(WifiFormError::Invalid, std::string(33, 's').c_str(), "12345678", "home");
}

void test_new_ssid_needs_a_password() {
  expectError(WifiFormError::NeedsPassword, "workshop", "", "home");
  expectError(WifiFormError::NeedsPassword, "workshop", "", "");
}

void test_same_ssid_keeps_the_stored_password() {
  expectError(WifiFormError::None, "home", "", "home");
}

void test_invalid_wins_over_needs_password() {
  expectError(WifiFormError::Invalid, std::string(33, 's').c_str(), "", "home");
}

void test_messages() {
  TEST_ASSERT_EQUAL_STRING("", wifiFormErrorMessage(WifiFormError::None));
  TEST_ASSERT_EQUAL_STRING("Invalid Wi-Fi credentials.", wifiFormErrorMessage(WifiFormError::Invalid));
  TEST_ASSERT_EQUAL_STRING("Enter the password for a new Wi-Fi network.",
                           wifiFormErrorMessage(WifiFormError::NeedsPassword));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_blank_ssid_leaves_wifi_alone);
  RUN_TEST(test_new_network_with_good_password);
  RUN_TEST(test_short_password_is_invalid);
  RUN_TEST(test_password_length_limits);
  RUN_TEST(test_ssid_length_limits);
  RUN_TEST(test_new_ssid_needs_a_password);
  RUN_TEST(test_same_ssid_keeps_the_stored_password);
  RUN_TEST(test_invalid_wins_over_needs_password);
  RUN_TEST(test_messages);
  return UNITY_END();
}
