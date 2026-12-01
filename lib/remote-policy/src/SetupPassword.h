#pragma once

#include <stddef.h>
#include <stdint.h>

// Pure rules for the setup network's password: which one applies, how random
// bytes become the generated one, and what a valid generated one looks like.
// No Arduino dependency.
namespace iheaterlink::policy {

constexpr size_t kSetupPasswordLen = 12;
// No 0/O/o, 1/l/I: 24 lower + 24 upper + 8 digits = 56 symbols.
constexpr char kSetupPasswordAlphabet[] =
    "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";

enum class ApSecurity : uint8_t { BuildTime, Generated, Open };

// BuildTime when buildPassword has 8 or more characters; else Generated
// when displayPresent; else Open. A null buildPassword counts as "".
ApSecurity chooseApSecurity(const char *buildPassword, bool displayPresent);

// Fills out with kSetupPasswordLen characters by rejection sampling: a byte
// b is used only when b < 224 (4 * 56), as kSetupPasswordAlphabet[b % 56].
// Returns false, out unspecified, when the bytes run out first.
bool setupPasswordFromBytes(const uint8_t *bytes, size_t n,
                            char out[kSetupPasswordLen + 1]);

// Exactly kSetupPasswordLen characters, all from the alphabet.
bool validSetupPassword(const char *s);

}  // namespace iheaterlink::policy
