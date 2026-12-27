import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

import 'look.dart';
import 'map/tiles.dart';
import 'notifications.dart';
import 'screens/connect_screen.dart';
import 'units.dart';

void main() async {
  WidgetsFlutterBinding.ensureInitialized();
  await Units.load();
  await Look.load(); // (before the first frame: no flash of other colours)
  unawaited(Notifications.instance.init()); // (ready long before a board's first message)
  // The 3D map's bundled MapLibre GL JS (not a Dart package: listed in About > licences by hand)
  LicenseRegistry.addLicense(() async* {
    yield LicenseEntryWithLineBreaks(['MapLibre GL JS'], await rootBundle.loadString('assets/map3d/MAPLIBRE_LICENSE.txt'));
    yield const LicenseEntryWithLineBreaks(['Map data'], mapDataCredits);
  });
  runApp(const VesperApp());
}

class VesperApp extends StatelessWidget {
  const VesperApp({super.key});

  @override
  Widget build(BuildContext context) => ValueListenableBuilder<Look>(
        valueListenable: Look.now,
        builder: (context, look, _) => MaterialApp(
          title: 'Vesper',
          debugShowCheckedModeBanner: false,
          theme: look.theme,
          home: const ConnectScreen(),
        ),
      );
}
