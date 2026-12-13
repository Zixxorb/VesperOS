// The link's state at the top of a screen: nothing while connected, "Reconnecting to <board>…"
// while it's tried again (session.dart, up to 5 minutes), then "Disconnected" with Try again.

import 'package:material_ui/material_ui.dart';

import '../session.dart';

class LinkBanner extends StatelessWidget {
  final BoardSession session;
  const LinkBanner({super.key, required this.session});

  @override
  Widget build(BuildContext context) {
    final s = session;
    if (!s.lost) return const SizedBox.shrink();
    if (s.reconnecting) {
      return MaterialBanner(
        leading: const SizedBox(width: 20, height: 20, child: CircularProgressIndicator(strokeWidth: 2)),
        content: Text('Reconnecting to ${s.name}…'),
        actions: const [SizedBox()],
      );
    }
    return MaterialBanner(
      leading: const Icon(Icons.bluetooth_disabled),
      content: Text('Disconnected from ${s.name}.'),
      actions: [TextButton(onPressed: s.reconnect, child: const Text('Try again'))],
    );
  }
}
