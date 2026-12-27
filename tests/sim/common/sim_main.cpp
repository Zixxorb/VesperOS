// Runs the firmware (MeshCore's own setup() and loop()) and does what the script says, one line at a
// time on stdin, answering "ok ..." or "error ..." on stdout. sim.py is the friendly side of it.
//
//   wait MS              the firmware runs for that long (its time, not the PC's)
//   tap X Y              a quick touch, panel pixels
//   press PIN [MS]       a real button: the trackball's press is 0, the SF32's A, B and C 34, 35 and 33
//   hold X Y MS          a touch held still
//   drag X0 Y0 X1 Y1 MS  a finger moving: swipes, scrolling (a quick one is a flick)
//   shot FILE            the panel as it is now, raw RGB565, to FILE
//   clock UNIX           what time the board thinks it is
//   texts                the text on the screen now, one JSON object a line, then "ok" (sim_text.cpp)
//   ... the nodes around it (sim_air.cpp: node, advert, dm, chan, signal, answers)
//   app HEX              a frame from the phone app (sim_app.h)
//   ... and the board's own (simBoardCommand: keys, the devices' state)
#include "sim.h"
#include "sim_air.h"
#include "sim_app.h"
#include <Arduino.h>
#include <stdarg.h>
#include <string>
#include <rtthread.h>

void setup();
void loop();
extern volatile bool sf32_ui_animating;
extern volatile uint8_t sf32_ui_wait_ms;
bool simBoardCommand(const char* cmd, char* args);  // tdeck/, sf32/: false: not one of its commands
void simTextDump();

[[noreturn]] void simExit(const char* why) {
  printf("exit %s\n", why);
  fflush(stdout);
  _Exit(0);
}

static void run(uint32_t ms) {
  const uint64_t until = simNowUs() + (uint64_t)ms * 1000;
  while (simNowUs() < until) {
    loop();
    // as src/main.cpp's: shorter waits while something moves
    simAdvanceUs((sf32_ui_animating ? (sf32_ui_wait_ms ? sf32_ui_wait_ms : 1) : 4) * 1000);
  }
}

static bool shot(const char* path) {
  FILE* f = fopen(path, "wb");
  if (!f) return false;
  size_t n = (size_t)sim_panel.w * sim_panel.h;
  bool ok = fwrite(sim_panel.px, 2, n, f) == n;
  return fclose(f) == 0 && ok;
}

int main(int argc, char** argv) {
  // sim FOLDER CLOCK SEED
  if (argc != 4) { fprintf(stderr, "run it with tests/sim/sim.py\n"); return 2; }
  setenv("TZ", "UTC0", 1);
  simFilesRoot(argv[1]);
  simSetClock((uint32_t)strtoul(argv[2], nullptr, 10));
  srandom((unsigned)strtoul(argv[3], nullptr, 10));
  setup();
  printf("ok ready %d %d\n", sim_panel.w, sim_panel.h);
  fflush(stdout);
  char line[1024];
  while (fgets(line, sizeof(line), stdin)) {
    line[strcspn(line, "\r\n")] = 0;
    char* args = strchr(line, ' ');
    if (args) *args++ = 0; else args = line + strlen(line);
    int a = 0, b = 0, c = 0, d = 0, e = 0;
    int n = sscanf(args, "%d %d %d %d %d", &a, &b, &c, &d, &e);
    if (!strcmp(line, "wait") && n == 1) run(a);
    else if (!strcmp(line, "tap") && n == 2) { simTouchDown(a, b); run(40); simTouchUp(); run(20); }
    else if (!strcmp(line, "press") && (n == 1 || n == 2)) { sim_pin_pressed = a; run(n == 2 ? b : 60); sim_pin_pressed = -1; run(60); }
    else if (!strcmp(line, "hold") && n == 3) { simTouchDown(a, b); run(c); simTouchUp(); run(20); }
    else if (!strcmp(line, "drag") && n == 5) {
      simTouchDown(a, b);
      const int steps = e / 16 > 0 ? e / 16 : 1;
      for (int i = 1; i <= steps; i++) { run(16); simTouchMove(a + (c - a) * i / steps, b + (d - b) * i / steps); }
      simTouchUp();
      run(20);
    }
    else if (!strcmp(line, "shot") && *args) {
      if (!shot(args)) { printf("error can't write %s\n", args); fflush(stdout); continue; }
      printf("ok %d %d %u %u\n", sim_panel.on, sim_panel.brightness, (unsigned)sim_panel.sends, (unsigned)sim_panel.rows);
      fflush(stdout);
      continue;
    }
    else if (!strcmp(line, "clock") && n == 1) simSetClock((uint32_t)strtoul(args, nullptr, 10));
    else if (!strcmp(line, "texts")) simTextDump();
    else if (!simAirCommand(line, args) && !simAppCommand(line, args) && !simBoardCommand(line, args)) { printf("error %s?\n", line); fflush(stdout); continue; }
    printf("ok\n");
    fflush(stdout);
  }
  return 0;
}
