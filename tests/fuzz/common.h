#pragma once
#include <fuzzer/FuzzedDataProvider.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
// heap copy of exactly n bytes so ASan sees any overread
struct Buf { std::vector<uint8_t> v; uint8_t* p; size_t n;
  Buf(const std::vector<uint8_t>& x) : v(x) { n = v.size(); p = (uint8_t*)malloc(n ? n : 1); if (n) memcpy(p, v.data(), n); }
  ~Buf() { free(p); } };
// a NUL-terminated heap string of exactly strlen+1 bytes
struct Str { char* s; Str(const std::string& x) { s = (char*)malloc(x.size() + 1); memcpy(s, x.c_str(), x.size() + 1); } ~Str() { free(s); } };
static inline std::string cstr(FuzzedDataProvider& fdp, size_t max) { std::string s = fdp.ConsumeRandomLengthString(max); s = std::string(s.c_str()); return s; }
#define ORACLE(c, msg) do { if (!(c)) { fprintf(stderr, "ORACLE FAILED: %s (%s:%d)\n", msg, __FILE__, __LINE__); abort(); } } while (0)
