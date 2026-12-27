// The app's look, picked from a sheet: each in its own colours, on at once.

import 'package:material_ui/material_ui.dart';

import '../look.dart';

Future<void> showLookPicker(BuildContext context) => showModalBottomSheet<void>(
      context: context,
      showDragHandle: true,
      isScrollControlled: true,
      builder: (_) => const LookPicker(),
    );

class LookPicker extends StatelessWidget {
  const LookPicker({super.key});

  @override
  Widget build(BuildContext context) {
    return SafeArea(
      child: ValueListenableBuilder<Look>(
        valueListenable: Look.now,
        builder: (context, now, _) => SingleChildScrollView(
          padding: const EdgeInsets.fromLTRB(16, 0, 16, 16),
          child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.stretch, children: [
            Text('App colors', style: Theme.of(context).textTheme.titleLarge, textAlign: TextAlign.center),
            const SizedBox(height: 4),
            Text('The board has its own, in Display > Theme color.',
                style: Theme.of(context).textTheme.bodyMedium, textAlign: TextAlign.center),
            const SizedBox(height: 12),
            for (final l in Look.all) _row(l, l.id == now.id),
          ]),
        ),
      ),
    );
  }

  Widget _row(Look l, bool on) => Padding(
        padding: const EdgeInsets.only(bottom: 10),
        child: Semantics(
          button: true,
          selected: on,
          child: Material(
            color: l.background,
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(16),
              side: BorderSide(color: on ? l.accent : l.card, width: 2),
            ),
            clipBehavior: Clip.antiAlias,
            child: InkWell(
              onTap: () => Look.pick(l),
              child: Padding(
                padding: const EdgeInsets.all(14),
                child: Row(children: [
                  for (final c in [l.card, l.bubble, l.accent, l.alert])
                    Container(
                      width: 22,
                      height: 22,
                      margin: const EdgeInsets.only(right: 5),
                      decoration: BoxDecoration(color: c, shape: BoxShape.circle),
                    ),
                  const SizedBox(width: 9),
                  Expanded(
                    child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                      Text(l.name, style: TextStyle(fontSize: 17, fontWeight: FontWeight.w600, color: l.text)),
                      Text(l.note, style: TextStyle(fontSize: 14, color: l.text2)),
                    ]),
                  ),
                  if (on) Icon(Icons.check, color: l.accent),
                ]),
              ),
            ),
          ),
        ),
      );
}
