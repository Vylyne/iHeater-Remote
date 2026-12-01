#include <string.h>

#include <unity.h>

#include "AppImage.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

static void header(uint8_t *h, uint8_t magic, uint16_t chip) {
  memset(h, 0, kAppHeaderLen);
  h[0] = magic;
  h[12] = (uint8_t)(chip & 0xFF);
  h[13] = (uint8_t)(chip >> 8);
}

void test_app_image_ok() {
  uint8_t h[kAppHeaderLen];
  header(h, 0xE9, 9);
  uint16_t found = 0;
  TEST_ASSERT_EQUAL((int)AppImageCheck::Ok,
                    (int)checkAppImage(h, sizeof h, 9, found));
  TEST_ASSERT_EQUAL_UINT16(9, found);
}

void test_app_image_wrong_chip() {
  uint8_t h[kAppHeaderLen];
  header(h, 0xE9, 5);
  uint16_t found = 0;
  TEST_ASSERT_EQUAL((int)AppImageCheck::WrongChip,
                    (int)checkAppImage(h, sizeof h, 9, found));
  char msg[80];
  appImageMessage(AppImageCheck::WrongChip, found, msg, sizeof msg);
  TEST_ASSERT_EQUAL_STRING("This firmware is for a different board (ESP32-C3).", msg);
}

void test_app_image_too_short() {
  uint8_t h[kAppHeaderLen];
  header(h, 0xE9, 9);
  uint16_t found = 0;
  TEST_ASSERT_EQUAL((int)AppImageCheck::TooShort,
                    (int)checkAppImage(h, kAppHeaderLen - 1, 9, found));
  char msg[80];
  appImageMessage(AppImageCheck::TooShort, 0, msg, sizeof msg);
  TEST_ASSERT_EQUAL_STRING("This file is not Remote firmware.", msg);
}

void test_app_image_not_esp() {
  uint8_t h[kAppHeaderLen];
  header(h, 0x7F, 9);
  uint16_t found = 0;
  TEST_ASSERT_EQUAL((int)AppImageCheck::NotEspImage,
                    (int)checkAppImage(h, sizeof h, 9, found));
  char msg[80];
  appImageMessage(AppImageCheck::NotEspImage, 0, msg, sizeof msg);
  TEST_ASSERT_EQUAL_STRING("This file is not Remote firmware.", msg);
}

void test_ok_message_empty() {
  char msg[8] = "xxx";
  appImageMessage(AppImageCheck::Ok, 9, msg, sizeof msg);
  TEST_ASSERT_EQUAL_STRING("", msg);
}

void test_chip_names() {
  TEST_ASSERT_EQUAL_STRING("ESP32-C3", espChipName(5));
  TEST_ASSERT_EQUAL_STRING("ESP32-S3", espChipName(9));
  TEST_ASSERT_EQUAL_STRING("another chip", espChipName(200));
}

void test_message_truncates_safely() {
  char buf[12];
  memset(buf, 'X', sizeof buf);
  appImageMessage(AppImageCheck::WrongChip, 5, buf, 8);
  TEST_ASSERT_EQUAL_CHAR('\0', buf[7]);
  TEST_ASSERT_EQUAL(7, (int)strlen(buf));
  TEST_ASSERT_EQUAL_CHAR('X', buf[8]);
  TEST_ASSERT_EQUAL(0, (int)appImageMessage(AppImageCheck::WrongChip, 5, buf, 0));
}

void test_event_text_wrong_chip() {
  char buf[64];
  size_t n = appImageEventText(AppImageCheck::WrongChip, 5, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("Update refused: firmware for ESP32-C3", buf);
  TEST_ASSERT_EQUAL((int)strlen(buf), (int)n);
}

void test_event_text_not_firmware() {
  char buf[64];
  appImageEventText(AppImageCheck::TooShort, 0, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("Update refused: not Remote firmware", buf);
  appImageEventText(AppImageCheck::NotEspImage, 0, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("Update refused: not Remote firmware", buf);
}

void test_event_text_ok_empty_and_truncates() {
  char buf[12] = "xxx";
  TEST_ASSERT_EQUAL(0, (int)appImageEventText(AppImageCheck::Ok, 9, buf, sizeof buf));
  TEST_ASSERT_EQUAL_STRING("", buf);
  appImageEventText(AppImageCheck::WrongChip, 5, buf, sizeof buf);
  TEST_ASSERT_EQUAL(11, (int)strlen(buf));
  TEST_ASSERT_EQUAL(0, (int)appImageEventText(AppImageCheck::WrongChip, 5, buf, 0));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_app_image_ok);
  RUN_TEST(test_app_image_wrong_chip);
  RUN_TEST(test_app_image_too_short);
  RUN_TEST(test_app_image_not_esp);
  RUN_TEST(test_ok_message_empty);
  RUN_TEST(test_chip_names);
  RUN_TEST(test_message_truncates_safely);
  RUN_TEST(test_event_text_wrong_chip);
  RUN_TEST(test_event_text_not_firmware);
  RUN_TEST(test_event_text_ok_empty_and_truncates);
  return UNITY_END();
}
