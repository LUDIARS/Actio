// Domain: identity-access
#pragma once
// Tokens made by the packages Node uses (jsonwebtoken 9.0.3, paseto 3.1.4) with throwaway test keys. Issued 2026-01-01T00:00:00Z.
#include <string>

namespace vectors {
// "0123456789abcdef" four times: a fixed HMAC test key, not a credential.
inline std::string hmacKey() {
    std::string key;
    for (int i = 0; i < 4; ++i) key += "0123456789abcdef";
    return key;
}
inline constexpr const char* pasetoKey =
    "6kpsY+KcUgq+9VB7Ey7F+ZVHdq6+vnuSQh7qaRRG0iw=";
// user-1, admin, audience https://actio.example.test, until 2099.
inline constexpr const char* paseto =
    "v4.public.eyJzdWIiOiJ1c2VyLTEiLCJyb2xlIjoiYWRtaW4iLCJkaXNwbGF5TmFtZSI6IlBlcnNvbiIsImtpbmQiOiJ1c2VyX2"
    "Zvcl9wcm9qZWN0IiwiYXVkIjoiaHR0cHM6Ly9hY3Rpby5leGFtcGxlLnRlc3QiLCJpYXQiOiIyMDI2LTAxLTAxVDAwOjAwOjAwLj"
    "AwMFoiLCJleHAiOiIyMDk5LTAxLTAxVDAwOjAwOjAwLjAwMFoifQ02RCKDoRBF2zH47a9OxPKZgrl6-8bl1L_J8di12oTOGdPBr4"
    "EzsEKQJyUl3Tx7vAPaz-0RQ3ZD0g18vZWYpgk";
inline constexpr const char* pasetoWithFooter =
    "v4.public.eyJzdWIiOiJ1c2VyLTEiLCJyb2xlIjoiYWRtaW4iLCJkaXNwbGF5TmFtZSI6IlBlcnNvbiIsImtpbmQiOiJ1c2VyX2"
    "Zvcl9wcm9qZWN0IiwiYXVkIjoiaHR0cHM6Ly9hY3Rpby5leGFtcGxlLnRlc3QiLCJpYXQiOiIyMDI2LTAxLTAxVDAwOjAwOjAwLj"
    "AwMFoiLCJleHAiOiIyMDk5LTAxLTAxVDAwOjAwOjAwLjAwMFoifR3rP4KRjXgrP9wk9eKX2HwZQTYxWDi9p_am-9beVqCw6Wn11C"
    "LtOuVVw0Vfx7n-s321NJeh8YxoqaBR8FFTZAg.a2lkLTE";
// Expired 2026-01-02.
inline constexpr const char* pasetoExpired =
    "v4.public.eyJzdWIiOiJ1c2VyLTEiLCJyb2xlIjoiYWRtaW4iLCJkaXNwbGF5TmFtZSI6IlBlcnNvbiIsImtpbmQiOiJ1c2VyX2"
    "Zvcl9wcm9qZWN0IiwiYXVkIjoiaHR0cHM6Ly9hY3Rpby5leGFtcGxlLnRlc3QiLCJpYXQiOiIyMDI2LTAxLTAxVDAwOjAwOjAwLj"
    "AwMFoiLCJleHAiOiIyMDI2LTAxLTAyVDAwOjAwOjAwLjAwMFoife6-SRBxVEobIjn1BeXfRPW5cwOVMzlINmXYv3JZC4HL0lXTSV"
    "VHNMH8htZua8i9anBo3FV1sveggLE0gaTykwY";
inline constexpr const char* pasetoOtherAudience =
    "v4.public.eyJzdWIiOiJ1c2VyLTEiLCJyb2xlIjoiYWRtaW4iLCJkaXNwbGF5TmFtZSI6IlBlcnNvbiIsImtpbmQiOiJ1c2VyX2"
    "Zvcl9wcm9qZWN0IiwiYXVkIjoiaHR0cHM6Ly9vdGhlci5leGFtcGxlLnRlc3QiLCJpYXQiOiIyMDI2LTAxLTAxVDAwOjAwOjAwLj"
    "AwMFoiLCJleHAiOiIyMDk5LTAxLTAxVDAwOjAwOjAwLjAwMFoiff-ffnYQ3BOPK-DO2-_yDTLZjAFOCA33swjaHQvgEYAOqXe9xz"
    "uDJEA4FU1ydfmEaNO3oOqj011eVVy2dJWUHQ4";
inline constexpr const char* pasetoOtherKind =
    "v4.public.eyJzdWIiOiJ1c2VyLTEiLCJyb2xlIjoiYWRtaW4iLCJkaXNwbGF5TmFtZSI6IlBlcnNvbiIsImtpbmQiOiJwcm9qZW"
    "N0IiwiYXVkIjoiaHR0cHM6Ly9hY3Rpby5leGFtcGxlLnRlc3QiLCJpYXQiOiIyMDI2LTAxLTAxVDAwOjAwOjAwLjAwMFoiLCJleH"
    "AiOiIyMDk5LTAxLTAxVDAwOjAwOjAwLjAwMFoifZ1M-5Cl6WJRraJRdvfXOpBoaysFNZALWRk161rNF770_U242rQFU9VEDhO37s"
    "7c7OcoY7ZkyKiyuqifS_jyfQY";
// user-1, general, until 2099.
inline constexpr const char* hs256 =
    "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiJ1c2VyLTEiLCJyb2xlIjoiZ2VuZXJhbCIsImlhdCI6MTc2NzIyNTY"
    "wMCwiZXhwIjo0MDcwOTA4ODAwfQ.ITx73KUYOQ96Ja0b29VEUCJKEYa7eZ9L19RaDb-jNzw";
// userId user-2, no role and no expiry.
inline constexpr const char* hs512WithUserId =
    "eyJhbGciOiJIUzUxMiIsInR5cCI6IkpXVCJ9.eyJ1c2VySWQiOiJ1c2VyLTIiLCJpYXQiOjE3NjcyMjU2MDB9.8EcjEDiqSUlJUp"
    "4QbMEkLwPcPz2v618jddxENVMyZB1mVELTL0y_5du_WsnIz_LEQtg-ODUjZGKwUiS04AcpaQ";
// kid key-1, aud [aud1], issuer https://team.cloudflareaccess.com, one hour, email Owner@Example.test.
inline constexpr const char* accessAssertion =
    "eyJhbGciOiJSUzI1NiIsInR5cCI6IkpXVCIsImtpZCI6ImtleS0xIn0.eyJlbWFpbCI6Ik93bmVyQEV4YW1wbGUudGVzdCIsImlh"
    "dCI6MTc2NzIyNTYwMCwibmJmIjoxNzY3MjI1NjAwLCJleHAiOjE3NjcyMjkyMDAsImlzcyI6Imh0dHBzOi8vdGVhbS5jbG91ZGZs"
    "YXJlYWNjZXNzLmNvbSIsImF1ZCI6WyJhdWQxIl19.Uevo1Z5-gZBckt5if2niF-GTSB_WrDe3LZO4e9tZOUPeR7Iz42QUbXb0rvm"
    "kZ74CgbckpgsqUPle82RE3Fi7xhmAUTLgKikSIPhOhJBafRygCPn4txNaSUSXR0f3afeEa3jE3PMq9NvRbbLJzALWOwBDNdMlvPN"
    "WCZZlmqosONhpvM5RDC4Xr5bKvxryabJyrmzTHDnORM7x00JJUifTqBX-4_oijT7g_v_pncMeMjrZ32L4Yy4c0C10ZL1tAkjPvZ6"
    "4iuEu0WTDTsmhJ7gVkoQU5vhSYYqLhueSFBW6EH8Wl97Se2JV7cuXgwcQha2-DRkguJUcX_47egs5YfqwuQ";
inline constexpr const char* accessJwkModulus =
    "rUQdujIhyGaPgeVzBN_p7UEZLqfjHfetgsZwPFURbTfRUQhlnvCmdGpTOG_AdG0dpCJZSBrXpIrmSdQwGJxjfRN8uCXbTN8cH4Nt"
    "xBf4KFY9uCKIqFpwNICrtGuVQ98ivzjlL_T3fqfHv2qxwCoTXfLtzGIPVaonkDg6iQqIaMOmLuVWkne6FMNrSWFywUviYPak9FIR"
    "yPzst0fIPKB-jEnyWPq0uqiXtoZ3lobYwsDpVBWZv_Kd7f5BJk_iVmAYXC8PyVM5mpwzHHs_810plbM-kFtAQVSclrVtw_Q5Cmy3"
    "j8c7zcC-ECWrwaQhLYPBDCra32kJrRCpPkH2Ge_Y0Q";
}
