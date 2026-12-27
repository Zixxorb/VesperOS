// The app's look: three evenings, as the boards' own themes of those names (ui_screens.inc: Night,
// Dusk, Afterglow; docs/design), and Classic, the app's first one. Picked on the first screen or in
// Settings, kept on the phone; the board's theme is its own setting.

import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';

class Look {
  final String id, name, note;
  final Color background, card, bubble, accent, onAccent, text, text2, alert;
  final EveningColors? evening; // the home screen's scene (Classic: none)
  const Look(this.id, this.name, this.note,
      {required this.background,
      required this.card,
      required this.bubble,
      required this.accent,
      required this.onAccent,
      required this.text,
      required this.text2,
      required this.alert,
      this.evening});

  static const night = Look('night', 'Night', 'Black, with violet and lavender',
      background: Color(0xFF07060F),
      card: Color(0xFF1D1A38),
      bubble: Color(0xFF3B3470),
      accent: Color(0xFFB4A5FF),
      onAccent: Color(0xFF171233),
      text: Color(0xFFF6F3FF),
      text2: Color(0xFFBEB8DE),
      alert: Color(0xFFFFB454),
      evening: EveningColors(Color(0xFF3A2C6E), Color(0xFF17132E), Color(0xFF0D0A1C)));
  static const dusk = Look('dusk', 'Dusk', 'Indigo, just after sunset',
      background: Color(0xFF141130),
      card: Color(0xFF2B2658),
      bubble: Color(0xFF4A418F),
      accent: Color(0xFFB4A5FF),
      onAccent: Color(0xFF171233),
      text: Color(0xFFF6F3FF),
      text2: Color(0xFFC4BEE6),
      alert: Color(0xFFFFB454),
      evening: EveningColors(Color(0xFF6A4B93), Color(0xFF241E4C), Color(0xFF100D28)));
  static const afterglow = Look('afterglow', 'Afterglow', 'Plum and peach, the last of the light',
      background: Color(0xFF120A18),
      card: Color(0xFF33203E),
      bubble: Color(0xFF6B3B50),
      accent: Color(0xFFFFA97A),
      onAccent: Color(0xFF2A1220),
      text: Color(0xFFFFF4EC),
      text2: Color(0xFFD6B8C8),
      alert: Color(0xFFFFD05A),
      evening: EveningColors(Color(0xFFB4586A), Color(0xFF3A1F3E), Color(0xFF1B0F22)));
  static const classic = Look('classic', 'Classic', 'Navy and grey, as before',
      background: Color(0xFF0E1020),
      card: Color(0xFF1B1B21),
      bubble: Color(0xFF424178),
      accent: Color(0xFFC1C1FF),
      onAccent: Color(0xFF2A2A60),
      text: Color(0xFFE5E1E9),
      text2: Color(0xFFB8BCD8),
      alert: Color(0xFFFFB4AB));
  static const all = [night, dusk, afterglow, classic];

  static final ValueNotifier<Look> now = ValueNotifier(night);
  static const _key = 'look';

  static Future<void> load() async {
    try {
      final id = (await SharedPreferences.getInstance()).getString(_key);
      now.value = all.firstWhere((l) => l.id == id, orElse: () => night);
    } catch (e) {
      debugPrint('Look: $e'); // (the app starts all the same)
    }
  }

  static Future<void> pick(Look l) async {
    now.value = l;
    await (await SharedPreferences.getInstance()).setString(_key, l.id);
  }

  ThemeData get theme {
    final scheme = ColorScheme.fromSeed(seedColor: accent, brightness: Brightness.dark).copyWith(
      surface: background,
      surfaceContainerLowest: background,
      surfaceContainerLow: card,
      surfaceContainer: card,
      surfaceContainerHigh: card,
      surfaceContainerHighest: card,
      primary: accent,
      onPrimary: onAccent,
      primaryContainer: bubble,
      onPrimaryContainer: text,
      onSurface: text,
      onSurfaceVariant: text2,
      error: const Color(0xFFFFB4AB), // (what went wrong, and removing: red, not the badges' amber)
      surfaceTint: Colors.transparent,
    );
    return ThemeData(
      colorScheme: scheme,
      scaffoldBackgroundColor: background,
      useMaterial3: true,
      // (the same with a page scrolled under it: not a block of the cards' colour above the cards)
      appBarTheme: AppBarTheme(backgroundColor: background, scrolledUnderElevation: 0),
      badgeTheme: BadgeThemeData(backgroundColor: alert, textColor: onAccent),
      listTileTheme: ListTileThemeData(
        // normal-size secondary text: small grey text is hard to read
        subtitleTextStyle: TextStyle(fontSize: 15, color: text2),
      ),
    );
  }
}

class EveningColors {
  final Color low, hill, hillNear; // the sky at the horizon, the far and near hills
  const EveningColors(this.low, this.hill, this.hillNear);
}
