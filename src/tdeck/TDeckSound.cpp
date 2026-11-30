// The T-Deck's speaker: a MAX98357A I2S amplifier (LilyGo's utilities.h: WS 5, BCK 7, DOUT 6),
// powered from the board's switched supply. The sounds are the SF32's own
// (src/platform/SF32SoundSynth.inc: chimes, themes, events, taps), only the output differs:
// a sound task feeds I2S 10 ms at a time while something plays and stops the I2S clocks ~60 ms
// after (the amplifier shuts down without them). The MAX98357A starts in about a millisecond,
// with no volume ramp, so there's nothing to keep open between sounds (keepOpen, powerSave: no-ops,
// ready() always), unlike the SF32's codec. Volume: the amplifier's gain is fixed, so it's done on
// the samples (Low / Medium / High as on the SF32, under a trim for this speaker).
#include <Arduino.h>
#include <driver/i2s.h>
#include <math.h>
#include <string.h>
#include "SF32Sound.h"

#define SAMPLE_RATE  16000
#define CHUNK        320       // bytes per 10 ms of 16-bit mono (the synthesis's unit)
#define PIN_I2S_WS   5
#define PIN_I2S_BCK  7
#define PIN_I2S_DOUT 6
#define I2S_PORT     I2S_NUM_0
// Under the SF32's levels: this amplifier and speaker are louder than the SF32's. (To be judged by
// ear; Low / Medium / High keep their steps under it.)
#define TDECK_TRIM_DB  -8.0f

// the sound task reads the sounds while the UI changes them (a theme, a preview): a spinlock
// (the task and the UI loop are both on core 1, but it holds across cores too)
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
#define SOUND_LOCK()   portENTER_CRITICAL(&s_lock)
#define SOUND_UNLOCK() portEXIT_CRITICAL(&s_lock)

SF32Sound sound;
#include "SF32SoundSynth.inc"

static QueueHandle_t s_q = NULL;
static volatile bool s_busy = false, s_running = false;
static volatile uint8_t s_cur_kind = 0;  // what's playing while s_busy
static bool s_installed = false;

static bool i2sStart() {
  if (!s_installed) {
    i2s_config_t cfg = {};
    cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    cfg.sample_rate = SAMPLE_RATE;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;  // (the same sample on both: the amplifier mixes them)
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = 0;
    cfg.dma_buf_count = 4;   // 4 x 10 ms (internal RAM: 2.5 KB)
    cfg.dma_buf_len = CHUNK / 2;
    cfg.use_apll = false;    // (the PLL: the same pitch at 80 MHz or 240)
    cfg.tx_desc_auto_clear = true;  // (silence, not the last chunk again, if the task is late)
    if (i2s_driver_install(I2S_PORT, &cfg, 0, NULL) != ESP_OK) return false;
    i2s_pin_config_t pins = {};
    pins.mck_io_num = I2S_PIN_NO_CHANGE;
    pins.bck_io_num = PIN_I2S_BCK;
    pins.ws_io_num = PIN_I2S_WS;
    pins.data_out_num = PIN_I2S_DOUT;
    pins.data_in_num = I2S_PIN_NO_CHANGE;
    if (i2s_set_pin(I2S_PORT, &pins) != ESP_OK) { i2s_driver_uninstall(I2S_PORT); return false; }
    s_installed = true;
    return true;  // (installed: running)
  }
  return i2s_start(I2S_PORT) == ESP_OK;
}

static void i2sStop() {
  i2s_zero_dma_buffer(I2S_PORT);
  i2s_stop(I2S_PORT);
}

extern "C" void sf32_cpu_full_speed();

static void sound_task(void*) {
  // (sample buffers in PSRAM: i2s_write copies them into its DMA buffers; internal RAM is short)
  int16_t* mono = (int16_t*)ps_malloc(CHUNK);
  int16_t* stereo = (int16_t*)ps_malloc(CHUNK * 2);
  if (!mono || !stereo) { vTaskDelete(NULL); return; }
  static Tone cur[4];        // the sound playing, copied when it starts (the UI may change s_snd)
  const Tone* notes = NULL;  // = cur while something plays
  int tap_style = 0;         // or a synthesised tap sound
  uint32_t snd_n = 0;
  float gain = 1;
  unsigned long idle_since = 0;
  for (;;) {
    uint32_t msg = 0xFFFF;
    if (!s_running) {
      if (xQueueReceive(s_q, &msg, portMAX_DELAY) != pdTRUE) continue;
    } else if (xQueueReceive(s_q, &msg, 0) != pdTRUE) {
      msg = 0xFFFF;
    }
    if (msg != 0xFFFF) {
      int kind = msg & 0xFF, half_db = (int8_t)((msg >> 8) & 0xFF);
      if (!s_running) {
        sf32_cpu_full_speed();
        if (!i2sStart()) { s_busy = false; continue; }
        s_running = true;
      }
      gain = powf(10.0f, (half_db / 2.0f + TDECK_TRIM_DB) / 20.0f);
      s_cur_kind = kind;
      s_busy = true;
      SOUND_LOCK();
      memcpy(cur, s_snd[kind < SF32Sound::CHIME_N ? kind : SF32Sound::CHIME_TEST], sizeof(cur));
      SOUND_UNLOCK();
      notes = cur;
      tap_style = kind >= SF32Sound::CHIME_CLICK && kind <= SF32Sound::CHIME_SWISH ? kind - SF32Sound::CHIME_CLICK + 1
                : (kind >= SF32Sound::CHIME_THUMP && kind <= SF32Sound::CHIME_TYPE ? kind - SF32Sound::CHIME_THUMP + 5 : 0);
      snd_n = 0;
    }
    if (notes) {
      bool more = tap_style ? fill_tap(mono, tap_style, snd_n) : fill(mono, notes, snd_n);
      if (!more) { notes = NULL; idle_since = millis(); }
      snd_n += CHUNK / 2;
    } else {
      memset(mono, 0, CHUNK);
    }
    if (!notes && uxQueueMessagesWaiting(s_q) == 0) s_busy = false;
    for (int i = 0; i < CHUNK / 2; i++) {
      float v = mono[i] * gain;
      int16_t s = (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
      stereo[2 * i] = stereo[2 * i + 1] = s;
    }
    size_t written = 0;
    i2s_write(I2S_PORT, stereo, CHUNK * 2, &written, pdMS_TO_TICKS(100));  // (paces it: real time)
    if (!notes && uxQueueMessagesWaiting(s_q) == 0 && millis() - idle_since > 60) {
      i2sStop();
      s_running = false;
    }
  }
}

#ifdef TDECK_SHOT
extern "C" void tdeck_heap_log(const char* stage);
#endif
static bool startTask() {
  if (!s_snd_set) sound.setTheme(0, 0, 0);  // Classic until the UI chooses
  if (s_q) return true;
  s_q = xQueueCreate(2, sizeof(uint32_t));
  if (!s_q) return false;
  // core 1 with the UI loop, just above it (1): a busy frame can't starve it into stutters
#ifdef TDECK_SHOT
  tdeck_heap_log("before sound");
#endif
  if (xTaskCreatePinnedToCore(sound_task, "sound", 3072, NULL, 2, NULL, 1) != pdPASS) {
    vQueueDelete(s_q);
    s_q = NULL;
    return false;
  }
  return true;
}

bool SF32Sound::running() { return s_running; }
bool SF32Sound::playing() { return s_busy; }
bool SF32Sound::ready() { return true; }          // (no ramp to wait out)
void SF32Sound::powerSave(bool) {}                // (the clocks stop between sounds anyway)
void SF32Sound::keepOpen(bool, Volume) {}

void SF32Sound::tone(uint16_t hz, uint16_t ms, Volume vol, uint8_t count) {
  // like chime(): may replace a tap sound, nothing else (its notes are rewritten here)
  if (vol == VOL_OFF || (s_busy && !isTapKind(s_cur_kind))) return;
  Tone t[4] = {{hz, 0, ms, W_SINE, E_BELL, 0}, T_END, T_END, T_END};
  if (count > 1) { t[1] = T_GAP(ms); t[2] = t[0]; }
  SOUND_LOCK();
  memcpy(s_snd[CHIME_CUSTOM], t, sizeof(t));
  SOUND_UNLOCK();
  chime(CHIME_CUSTOM, vol);
}

void SF32Sound::chime(Chime kind, Volume vol) {
  if (vol == VOL_OFF) return;
  // busy with a chime: skipped; a tap sound still playing gives way to anything (as on the SF32)
  if (s_busy && !isTapKind(s_cur_kind)) return;
  if (!startTask()) return;
  int half_db = volume_half_db(vol);
  s_cur_kind = kind;
  s_busy = true;
  uint32_t msg = (uint32_t)kind | ((uint32_t)(uint8_t)(int8_t)half_db << 8);
  if (xQueueSend(s_q, &msg, 0) != pdTRUE) s_busy = false;
}

// before powering off (TDeckBoard::powerOff): the I2S pins let go before the rail goes off
void tdeck_sound_off() {
  if (s_installed) {
    i2sStop();
    i2s_driver_uninstall(I2S_PORT);
    s_installed = false;
  }
  for (int pin : {PIN_I2S_WS, PIN_I2S_BCK, PIN_I2S_DOUT}) pinMode(pin, INPUT);
}
