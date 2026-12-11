import 'dart:async';

import 'package:material_ui/material_ui.dart';

import 'notifications.dart';
import 'screens/connect_screen.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  unawaited(Notifications.instance.init()); // (ready long before a board's first message)
  runApp(const VesperApp());
}

// Night colours, like the boards' own look: deep blue-black, a soft violet accent.
const vesperAccent = Color(0xFF8C8CFF);
const vesperBackground = Color(0xFF0E1020);
const vesperSurface = Color(0xFF181B2E);

class VesperApp extends StatelessWidget {
  const VesperApp({super.key});

  @override
  Widget build(BuildContext context) {
    final scheme = ColorScheme.fromSeed(
      seedColor: vesperAccent,
      brightness: Brightness.dark,
    ).copyWith(surface: vesperBackground, surfaceContainer: vesperSurface);
    return MaterialApp(
      title: 'Vesper',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorScheme: scheme,
        scaffoldBackgroundColor: vesperBackground,
        useMaterial3: true,
        listTileTheme: const ListTileThemeData(
          // normal-size secondary text: small grey text is hard to read
          subtitleTextStyle: TextStyle(fontSize: 15, color: Color(0xFFB8BCD8)),
        ),
      ),
      home: const ConnectScreen(),
    );
  }
}
