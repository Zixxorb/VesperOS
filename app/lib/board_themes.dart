// The board's theme colors, for the dots beside their names in Settings > Display > Theme color: each
// theme's accent (THEMES in src/companion_ui/ui_screens.inc; test/board_themes_test.dart holds them to
// it). By name: a board with others, or in another order, still gets the right ones, or none.

import 'package:material_ui/material_ui.dart';

const boardThemes = <String, Color>{
  'MeshCore': Color(0xFF4C8DFF),
  'Cyan': Color(0xFF38BDF8),
  'Teal': Color(0xFF2DD4BF),
  'Green': Color(0xFF4ADE80),
  'Purple': Color(0xFFA78BFA),
  'Pink': Color(0xFFF472B6),
  'Red': Color(0xFFF87171),
  'Orange': Color(0xFFFB923C),
  'Mono': Color(0xFFE5E7EB),
  'ChattaMesh': Color(0xFF6E70E6),
  'Sakura': Color(0xFFFFA7C4),
  'Anime': Color(0xFFFF70B8),
  'Magic': Color(0xFFB88CFF),
  'Alchemy': Color(0xFFE8B84A),
  'Night': Color(0xFFB4A5FF),
  'Dusk': Color(0xFFB4A5FF),
  'Afterglow': Color(0xFFFFA97A),
};

const _rainbow = SweepGradient(colors: [
  Color(0xFFFF5C5C),
  Color(0xFFFFB454),
  Color(0xFF7FDC6A),
  Color(0xFF38BDF8),
  Color(0xFFA78BFA),
  Color(0xFFFF5C5C),
]);

// The theme's dot (null: not one it knows)
Widget? themeDot(String name) {
  final color = boardThemes[name];
  if (color == null && name != 'Rainbow') return null;
  return Container(
    width: 24,
    height: 24,
    decoration: BoxDecoration(shape: BoxShape.circle, color: color, gradient: color == null ? _rainbow : null),
  );
}
