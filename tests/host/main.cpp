// tests/host: Vesper's logic (src/vesper/) checked on a PC. ./run.sh builds and runs it.
#include "check.h"

int g_checks = 0, g_failed = 0;

#define RUN(name)                \
  do {                           \
    void name();                 \
    printf("%s\n", #name);       \
    name();                      \
  } while (0)

int main() {
  RUN(time_rules_dst_us);
  RUN(time_rules_dst_eu);
  RUN(time_rules_offsets);
  RUN(time_rules_zones);
  RUN(time_rules_hours);
  RUN(alerts_messages);
  RUN(alerts_event_sounds);
  RUN(advert_schedule_off);
  RUN(advert_schedule_nearby);
  RUN(advert_schedule_mesh_covers_nearby);
  RUN(advert_schedule_millis_wrap);
  RUN(advert_schedule_labels);
  RUN(spam_filter_sos_never_hidden);
  RUN(spam_filter_sos_never_hidden_direct);
  RUN(spam_filter_sos_text);
  RUN(spam_filter_off);
  RUN(spam_filter_names);
  RUN(spam_filter_blocks);
  RUN(spam_filter_words);
  RUN(spam_filter_repeats);
  RUN(spam_filter_repeats_clock);
  RUN(spam_filter_hidden_list);
  RUN(spam_filter_lists);
  RUN(spam_filter_saved_format);
  RUN(spam_filter_bad_file);
  RUN(spam_split_sender);
  RUN(mute_list_toggle);
  RUN(mute_list_gone_channels);
  RUN(mute_list_full);
  RUN(mute_list_saved_format);
  RUN(mesh_time_agreeing);
  RUN(mesh_time_one_node_once);
  RUN(mesh_time_disagreeing);
  RUN(mesh_time_ageing);
  RUN(mesh_time_full);
  RUN(mesh_time_millis_wrap);
  RUN(sun_times);
  RUN(moon_phase);
  RUN(moon_rise_to_set);
  RUN(activity_counting);
  RUN(activity_too_early);
  RUN(activity_hours);
  RUN(activity_millis_wrap);
  RUN(finds_lines);
  RUN(finds_best_only);
  RUN(finds_caps);
  RUN(finds_days);
  RUN(finds_saved_record);
  RUN(battery_curves);
  RUN(battery_shown_sf32);
  RUN(battery_shown_tdeck);
  RUN(battery_history_samples);
  RUN(battery_history_restart);
  RUN(battery_history_format);
  RUN(battery_drain_rate);
  RUN(batt_watch_every_10s);
  RUN(batt_watch_alerts);
  RUN(batt_watch_rearm);
  RUN(batt_watch_low_power);
  RUN(batt_watch_shown_later);
  RUN(usage_counting);
  RUN(usage_packets_from_the_start);
  RUN(usage_sleep_and_radios);
  RUN(usage_usb);
  RUN(usage_list_order);
  RUN(sound_prefs_file);
  RUN(held_change);
  RUN(ui_prefs_layout);
  RUN(ui_prefs_current);
  RUN(ui_prefs_older);
  RUN(ui_prefs_checks);
  RUN(ui_prefs_every_version);
  RUN(vesper_cli_replies);
  RUN(vesper_cli_table);
  RUN(vesper_cli_text);
  printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
