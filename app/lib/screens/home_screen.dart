// The dashboard: the board's status at the top (battery, radio, versions), then tiles for each part
// of the app (the user's choice, 2026-12-11). Parts still being built show as "Coming".

import 'dart:async';
import 'dart:math';

import 'package:material_ui/material_ui.dart';

import '../keep_alive.dart';
import '../link.dart';
import '../look.dart';
import '../map/map_nodes.dart';
import '../notifications.dart';
import '../session.dart';
import '../starlit.dart';
import 'chats_screen.dart';
import 'contacts_screen.dart';
import 'map_screen.dart';
import 'conversation_screen.dart';
import 'evening.dart';
import 'settings_screen.dart';
import 'update_screen.dart';

class HomeScreen extends StatefulWidget {
  final VesperLink link;
  final String fallbackName;
  const HomeScreen({super.key, required this.link, required this.fallbackName});

  @override
  State<HomeScreen> createState() => _HomeScreenState();
}

class _HomeScreenState extends State<HomeScreen> {
  late final BoardSession _s = BoardSession(widget.link, widget.fallbackName);
  late final ResumeWatcher _resume = ResumeWatcher(() {
    _s.refreshSelf();
    _s.chats.drain(); // (anything that came while the app was in the back)
  }, onPause: _s.chats.flush);
  late final BoardKeepAlive _keepAlive = BoardKeepAlive(_s); // (the foreground service while connected)
  StreamSubscription<String>? _tapSub;

  @override
  void initState() {
    super.initState();
    _resume; // (created: watching)
    _keepAlive;
    _tapSub = Notifications.instance.taps.listen(_onTap);
    _s.load();
  }

  @override
  void dispose() {
    _tapSub?.cancel();
    _keepAlive.stop();
    _resume.dispose();
    _s.dispose();
    super.dispose();
  }

  void _openChats() {
    Notifications.instance.chatsOpened();
    _open(ChatsScreen(session: _s));
  }

  // A notification tapped: the chats, then its conversation (from wherever the app was).
  void _onTap(String payload) {
    final chats = _s.chats;
    if (!mounted || !chats.ready || chats.openId == payload) return;
    if (WifiKeepAlive.busy) return; // (a board being updated over Wi-Fi: that screen stays)
    final conv = chats.store!.conversations[payload];
    if (payload != tapChats && conv == null) return;
    final here = ModalRoute.of(context);
    Navigator.of(context).popUntil((r) => r == here);
    _openChats();
    if (conv != null) {
      Navigator.of(context).push(MaterialPageRoute<void>(
        builder: (_) => ConversationScreen(session: _s, conversation: conv),
      ));
    }
  }

  void _open(Widget screen) async {
    await Navigator.of(context).push(MaterialPageRoute<void>(builder: (_) => screen));
    _s.refreshSelf(); // (back on the dashboard: the name, radio or battery may have changed)
  }

  final _starlitKey = GlobalKey<StarlitViewState>();
  StarlitLook? _starlitLook;

  // the board's own, from its public key (null: not read yet)
  StarlitLook? get _starlit {
    final k = _s.self?.publicKey;
    if (k == null || k.length < 32) return _starlitLook;
    final seed = starlitSeed(k);
    if (_starlitLook?.seed != seed) _starlitLook = StarlitLook(seed);
    return _starlitLook;
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([_s, _s.chats]),
      builder: (context, _) {
        final theme = Theme.of(context);
        final unread = _s.chats.totalUnread;
        return Scaffold(
          appBar: AppBar(
            title: Text(_s.name),
            actions: [
              IconButton(tooltip: 'Read again', icon: const Icon(Icons.refresh), onPressed: _s.load),
            ],
            bottom: _syncBar(context),
          ),
          body: StarlitTouch(
            starlit: _starlitKey,
            child: Stack(children: [
            if (Look.now.value.evening != null)
              Positioned(
                left: 0,
                right: 0,
                bottom: 0,
                height: min(330, MediaQuery.sizeOf(context).height * 0.4),
                child: EveningScene(
                  look: Look.now.value,
                  starlit: _starlit == null
                      ? null
                      : StarlitView(
                          key: _starlitKey,
                          starlit: _starlit!,
                          look: Look.now.value,
                          mail: unread > 0,
                          asleep: _s.lost,
                          hashSize: _s.device?.hashSize ?? 0,
                        ),
                ),
              ),
            RefreshIndicator(
              onRefresh: _s.refreshSelf,
              child: ListView(
                physics: const AlwaysScrollableScrollPhysics(),
                padding: const EdgeInsets.all(16),
                children: [
                  if (_s.lost && !_s.gaveUp)
                    _banner(context, 'Reconnecting to ${_s.name}…', 'Leave', () => Navigator.of(context).pop())
                  else if (_s.lost)
                    _banner(context, 'Disconnected from ${_s.name}.', 'Try again', _s.reconnect)
                  else if (_s.error != null)
                    _banner(context, _s.error!, 'Try again', _s.load)
                  else if (_s.updateAvailable && !_s.updateBannerClosed)
                    // a newer Vesper in the latest release: offered, never installed without a tap
                    Padding(
                      padding: const EdgeInsets.only(bottom: 16),
                      child: MaterialBanner(
                        leading: const Icon(Icons.system_update),
                        content: Text('Vesper ${_s.release!.version} is available for this board.'),
                        actions: [
                          TextButton(
                            onPressed: () {
                              _s.updateBannerClosed = true;
                              setState(() {});
                            },
                            child: const Text('Later'),
                          ),
                          TextButton(onPressed: () => _open(UpdateScreen(session: _s)), child: const Text('See update')),
                        ],
                      ),
                    ),
                  _StatusCard(session: _s),
                  const SizedBox(height: 16),
                  GridView.count(
                    crossAxisCount: 2,
                    shrinkWrap: true,
                    physics: const NeverScrollableScrollPhysics(),
                    mainAxisSpacing: 12,
                    crossAxisSpacing: 12,
                    // (taller with the phone's larger text)
                    childAspectRatio: 1.35 / (1 + max(0, MediaQuery.textScalerOf(context).scale(16) / 16 - 1) * 0.5),
                    children: [
                      _Tile(
                        icon: Icons.chat_bubble_outline,
                        label: 'Chats',
                        note: !_s.chats.ready
                            ? 'Connecting…'
                            : _s.chats.syncLabel ?? (unread > 0 ? '$unread unread' : 'No new messages'),
                        badge: unread,
                        onTap: _s.chats.ready ? _openChats : null,
                      ),
                      _Tile(
                        icon: Icons.people_outline,
                        label: 'Contacts',
                        note: !_s.chats.ready
                            ? 'Connecting…'
                            : _s.chats.heard.isNotEmpty
                                ? '${_s.chats.heard.length} heard'
                                : '${_s.chats.store!.contacts.length} contacts',
                        badge: _s.chats.heard.length,
                        onTap: _s.chats.ready ? () => _open(ContactsScreen(session: _s)) : null,
                      ),
                      _Tile(
                        icon: Icons.map_outlined,
                        label: 'Map',
                        note: !_s.chats.ready ? 'Connecting…' : '${mapNodes(_s.chats).length} on the map',
                        onTap: _s.chats.ready ? () => _open(MapScreen(session: _s)) : null,
                      ),
                      _Tile(
                        icon: Icons.settings_outlined,
                        label: 'Settings',
                        note: _s.settings != null
                            ? '${_s.groups.length} groups'
                            : _s.total > 0
                                ? 'Reading ${_s.done} / ${_s.total}'
                                : 'Connecting…',
                        onTap: () => _open(SettingsScreen(session: _s)),
                      ),
                    ],
                  ),
                  const SizedBox(height: 16),
                  // (with large text it would lie over the Starlit; Settings > About has it)
                  if ((_s.info != null || _s.plain) &&
                      (Look.now.value.evening == null || MediaQuery.textScalerOf(context).scale(16) < 21))
                    Text(
                      _runs,
                      textAlign: TextAlign.center,
                      style: theme.textTheme.bodyMedium?.copyWith(color: theme.colorScheme.onSurfaceVariant),
                    ),
                ],
              ),
            ),
            ]),
          ),
        );
      },
    );
  }

  // What the board runs, under the tiles: Vesper and MeshCore, or (a board without Vesper) MeshCore
  // and the board's maker and model.
  String get _runs {
    final d = _s.device;
    final mesh = d != null && d.firmwareVersion.isNotEmpty ? 'MeshCore ${d.firmwareVersion}' : null;
    final i = _s.info;
    if (i != null) return ['Vesper ${i.version}', i.board, ?mesh].join(' · ');
    return [mesh ?? 'MeshCore', if (d != null && d.manufacturer.isNotEmpty) d.manufacturer].join(' · ');
  }

  // What's being read from the board, under the title: the chats (contacts, channels, messages),
  // then Vesper's settings. Nothing when it's all read.
  PreferredSizeWidget? _syncBar(BuildContext context) {
    final c = _s.chats;
    String? label;
    double? value;
    if (c.syncLabel != null) {
      label = c.syncLabel;
      value = c.syncFraction;
    } else if (_s.settings == null && _s.error == null && !_s.lost) {
      label = _s.total > 0 ? 'Settings ${_s.done} / ${_s.total}' : 'Connecting…';
      value = _s.total > 0 ? _s.done / _s.total : null;
    }
    if (label == null) return null;
    final theme = Theme.of(context);
    return PreferredSize(
      preferredSize: const Size.fromHeight(26),
      child: Column(children: [
        Text('Syncing: $label', style: theme.textTheme.bodySmall?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
        const SizedBox(height: 6),
        LinearProgressIndicator(value: value),
      ]),
    );
  }

  Widget _banner(BuildContext context, String text, String action, VoidCallback onPressed) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 16),
      child: MaterialBanner(
        content: Text(text),
        actions: [TextButton(onPressed: onPressed, child: Text(action))],
      ),
    );
  }
}

// The board at a glance: battery, radio, transmit power.
class _StatusCard extends StatelessWidget {
  final BoardSession session;
  const _StatusCard({required this.session});

  static String _num(double v) {
    var t = v.toStringAsFixed(3);
    while (t.contains('.') && (t.endsWith('0') || t.endsWith('.'))) {
      t = t.substring(0, t.length - 1);
    }
    return t;
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final self = session.self;
    final batt = session.battery;
    final volts = batt != null && batt.millivolts > 0 ? '${(batt.millivolts / 1000).toStringAsFixed(2)} V' : null;
    final pct = session.batteryPercent;
    Widget item(IconData icon, String label, String value) => Expanded(
          child: Column(children: [
            Icon(icon, color: theme.colorScheme.primary),
            const SizedBox(height: 6),
            Text(value, style: theme.textTheme.titleMedium, textAlign: TextAlign.center),
            Text(label,
                style: theme.textTheme.bodySmall?.copyWith(color: theme.colorScheme.onSurfaceVariant), textAlign: TextAlign.center),
          ]),
        );
    return Card(
      child: Padding(
        padding: const EdgeInsets.symmetric(vertical: 18, horizontal: 8),
        child: Column(children: [
          Row(children: [
            item(Icons.battery_std, pct != null && volts != null ? 'Battery · $volts' : 'Battery',
                pct != null ? '$pct%' : volts ?? '–'),
            item(Icons.cell_tower, 'Radio',
                self != null && self.freqKhz > 0 ? '${_num(self.freqMhz)} MHz' : '–'),
            item(Icons.settings_input_antenna, 'Power', self != null && self.freqKhz > 0 ? '${self.txPower} dBm' : '–'),
          ]),
          if (self != null && self.freqKhz > 0) ...[
            const SizedBox(height: 12),
            Text('${_num(self.bwKhz)} kHz · SF${self.sf} · CR${self.cr}',
                style: theme.textTheme.bodyMedium?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
          ],
        ]),
      ),
    );
  }
}

class _Tile extends StatelessWidget {
  final IconData icon;
  final String label, note;
  final VoidCallback? onTap;
  final int badge; // unread
  const _Tile({required this.icon, required this.label, required this.note, this.onTap, this.badge = 0});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final on = onTap != null;
    return Card(
      clipBehavior: Clip.antiAlias,
      child: InkWell(
        onTap: onTap,
        child: Opacity(
          opacity: on ? 1 : 0.45, // (not built yet)
          child: Padding(
            padding: const EdgeInsets.all(14),
            child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Badge(
                isLabelVisible: badge > 0,
                label: Text(badge > 99 ? '99+' : '$badge'),
                child: Icon(icon, size: 30, color: theme.colorScheme.primary),
              ),
              const Spacer(),
              Text(label, style: theme.textTheme.titleMedium),
              Text(note,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: theme.textTheme.bodySmall?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
            ]),
          ),
        ),
      ),
    );
  }
}
