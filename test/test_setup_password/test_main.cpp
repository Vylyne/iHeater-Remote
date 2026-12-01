#include <string.h>

#include <unity.h>

#include "SetupPassword.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

namespace {
void expectSecurity(ApSecurity want, const char *build, bool display) {
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(want),
                          static_cast<uint8_t>(chooseApSecurity(build, display)));
}
}  // namespace

void test_choose_build_time_wins() {
  expectSecurity(ApSecurity::BuildTime, "hunter22", true);
  expectSecurity(ApSecurity::BuildTime, "hunter22", false);
}

void test_choose_short_build_password_ignored() {
  expectSecurity(ApSecurity::Generated, "short", true);
  expectSecurity(ApSecurity::Open, "short", false);
}

void test_choose_null_build_password() {
  expectSecurity(ApSecurity::Generated, nullptr, true);
  expectSecurity(ApSecurity::Open, nullptr, false);
}

void test_alphabet_has_no_lookalikes() {
  TEST_ASSERT_EQUAL_UINT(56, strlen(kSetupPasswordAlphabet));
  for (const char *p = "0Oo1lI"; *p; ++p)
    TEST_ASSERT_NULL(strchr(kSetupPasswordAlphabet, *p));
  for (size_t i = 0; i < 56; ++i)
    for (size_t j = i + 1; j < 56; ++j)
      TEST_ASSERT_NOT_EQUAL(kSetupPasswordAlphabet[i], kSetupPasswordAlphabet[j]);
}

void test_from_bytes_maps_in_order() {
  char out[kSetupPasswordLen + 1];
  const uint8_t seq[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  TEST_ASSERT_TRUE(setupPasswordFromBytes(seq, sizeof seq, out));
  TEST_ASSERT_EQUAL_STRING("abcdefghijkm", out);
  uint8_t same[12];
  memset(same, 55, sizeof same);
  TEST_ASSERT_TRUE(setupPasswordFromBytes(same, sizeof same, out));
  TEST_ASSERT_EQUAL_STRING("999999999999", out);
  memset(same, 56, sizeof same);
  TEST_ASSERT_TRUE(setupPasswordFromBytes(same, sizeof same, out));
  TEST_ASSERT_EQUAL_STRING("aaaaaaaaaaaa", out);
}

void test_from_bytes_skips_224_and_up() {
  char out[kSetupPasswordLen + 1];
  const uint8_t seq[] = {224, 255, 0, 230, 1, 2, 3, 223, 4, 5, 6, 7, 8, 9, 250, 10};
  TEST_ASSERT_TRUE(setupPasswordFromBytes(seq, sizeof seq, out));
  // 223 % 56 = 55 -> '9'; the rejected bytes leave no trace.
  TEST_ASSERT_EQUAL_STRING("abcd9efghijk", out);
}

void test_from_bytes_runs_out() {
  char out[kSetupPasswordLen + 1];
  const uint8_t eleven[11] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  TEST_ASSERT_FALSE(setupPasswordFromBytes(eleven, sizeof eleven, out));
  const uint8_t oneBad[12] = {0, 1, 2, 3, 4, 5, 224, 7, 8, 9, 10, 11};
  TEST_ASSERT_FALSE(setupPasswordFromBytes(oneBad, sizeof oneBad, out));
  TEST_ASSERT_FALSE(setupPasswordFromBytes(nullptr, 0, out));
}

void test_from_bytes_result_is_valid() {
  char out[kSetupPasswordLen + 1];
  uint8_t bytes[64];
  for (size_t i = 0; i < sizeof bytes; ++i) bytes[i] = static_cast<uint8_t>(i * 7 + 3);
  TEST_ASSERT_TRUE(setupPasswordFromBytes(bytes, sizeof bytes, out));
  TEST_ASSERT_TRUE(validSetupPassword(out));
}

void test_valid_rejects_wrong_length() {
  TEST_ASSERT_FALSE(validSetupPassword(""));
  TEST_ASSERT_FALSE(validSetupPassword("abcdefghijk"));
  TEST_ASSERT_FALSE(validSetupPassword("abcdefghijkmn"));
  TEST_ASSERT_FALSE(validSetupPassword(nullptr));
}

void test_valid_rejects_lookalike() {
  TEST_ASSERT_FALSE(validSetupPassword("abcdefghijk0"));
  TEST_ASSERT_FALSE(validSetupPassword("abcdefghijkl"));
  TEST_ASSERT_TRUE(validSetupPassword("abcdefghijkm"));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_choose_build_time_wins);
  RUN_TEST(test_choose_short_build_password_ignored);
  RUN_TEST(test_choose_null_build_password);
  RUN_TEST(test_alphabet_has_no_lookalikes);
  RUN_TEST(test_from_bytes_maps_in_order);
  RUN_TEST(test_from_bytes_skips_224_and_up);
  RUN_TEST(test_from_bytes_runs_out);
  RUN_TEST(test_from_bytes_result_is_valid);
  RUN_TEST(test_valid_rejects_wrong_length);
  RUN_TEST(test_valid_rejects_lookalike);
  return UNITY_END();
}
