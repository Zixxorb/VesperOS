// A tiny test helper for tests/host (no framework): CHECK(cond) and CHECK_EQ(a, b) count failures,
// print where, and run.sh fails the run if any did.
#pragma once
#include <stdio.h>
#include <string.h>

extern int g_checks, g_failed;

#define CHECK(cond)                                                              \
  do {                                                                           \
    g_checks++;                                                                  \
    if (!(cond)) { g_failed++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)

#define CHECK_EQ(a, b)                                                           \
  do {                                                                           \
    g_checks++;                                                                  \
    long long _a = (long long)(a), _b = (long long)(b);                          \
    if (_a != _b) { g_failed++; printf("  FAIL %s:%d: %s == %lld, expected %lld\n", __FILE__, __LINE__, #a, _a, _b); } \
  } while (0)

#define CHECK_STR(a, b)                                                          \
  do {                                                                           \
    g_checks++;                                                                  \
    if (strcmp((a), (b)) != 0) { g_failed++; printf("  FAIL %s:%d: %s == \"%s\", expected \"%s\"\n", __FILE__, __LINE__, #a, (a), (b)); } \
  } while (0)

// one test: a function, run by name from main.cpp
#define TEST(name) void name()
