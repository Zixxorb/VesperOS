#include "sim_app.h"
#include <Arduino.h>
#include <deque>
#include <stdio.h>
#include <string.h>
#include <string>

static const size_t MAX_FRAME = 176;  // (MeshCore's MAX_FRAME_SIZE: the interfaces' buffers)
static std::deque<std::string> s_in;

size_t simAppTake(uint8_t* frame) {
  if (s_in.empty()) return 0;
  const std::string f = s_in.front();
  s_in.pop_front();
  memcpy(frame, f.data(), f.size());
  return f.size();
}

void simAppSend(const uint8_t* frame, size_t len) {
  printf("frame ");
  for (size_t i = 0; i < len; i++) printf("%02x", frame[i]);
  printf("\n");
}

bool simAppCommand(const char* cmd, const char* args) {
  if (strcmp(cmd, "app")) return false;
  std::string f;
  unsigned b;
  for (const char* p = args; sscanf(p, "%2x", &b) == 1 && p[1]; p += 2) f.push_back((char)b);
  if (f.empty() || f.size() > MAX_FRAME || f.size() * 2 != strlen(args)) return false;
  s_in.push_back(f);
  return true;
}
