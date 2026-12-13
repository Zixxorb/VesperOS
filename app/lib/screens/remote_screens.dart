// Repeaters and room servers: the login dialog, a repeater's page (tabs Status, Telemetry,
// Neighbours, Commands) and a room's status. Every request is a button: nothing is asked of a
// node until the user taps.

import 'package:material_ui/material_ui.dart';

import '../mesh.dart';
import '../remote.dart';
import '../session.dart';
import 'contacts_screen.dart' show agoText;
import 'conversation_screen.dart';

String durationText(int s) {
  if (s < 60) return '$s s';
  if (s < 3600) return '${s ~/ 60} min';
  if (s < 86400) return '${s ~/ 3600} h ${(s % 3600) ~/ 60} min';
  return '${s ~/ 86400} d ${(s % 86400) ~/ 3600} h';
}

// The login, then (on success, with [navigate]) the repeater's page or the room's chat; a caller
// already on that screen passes navigate: false.
Future<void> openLogin(BuildContext context, BoardSession s, Contact c, {bool navigate = true}) async {
  final r = await showDialog<LoginResult>(context: context, builder: (_) => _LoginDialog(session: s, contact: c));
  if (r == null || !navigate || !context.mounted) return;
  Navigator.of(context).push(MaterialPageRoute<void>(
    builder: (_) => c.type == contactRoom
        ? ConversationScreen(session: s, conversation: s.chats.conversationForContact(c))
        : RepeaterScreen(session: s, contact: c),
  ));
}

class _LoginDialog extends StatefulWidget {
  final BoardSession session;
  final Contact contact;
  const _LoginDialog({required this.session, required this.contact});

  @override
  State<_LoginDialog> createState() => _LoginDialogState();
}

class _LoginDialogState extends State<_LoginDialog> {
  final _pw = TextEditingController();
  bool _remember = true, _show = false, _busy = false;
  String? _error;

  @override
  void initState() {
    super.initState();
    RemoteController.savedPassword(widget.contact).then((v) {
      if (v != null && mounted) setState(() => _pw.text = v);
    });
  }

  @override
  void dispose() {
    _pw.dispose();
    super.dispose();
  }

  Future<void> _go() async {
    setState(() {
      _busy = true;
      _error = null;
    });
    try {
      final r = await widget.session.remote.login(widget.contact, _pw.text);
      if (_remember) {
        await RemoteController.savePassword(widget.contact, _pw.text);
      } else {
        await RemoteController.forgetPassword(widget.contact);
      }
      if (mounted) Navigator.of(context).pop(r);
    } catch (e) {
      if (mounted) setState(() => _error = '$e');
    } finally {
      if (mounted) setState(() => _busy = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    return AlertDialog(
      title: Text('Log in to ${widget.contact.name}'),
      content: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
        TextField(
          controller: _pw,
          obscureText: !_show,
          enabled: !_busy,
          maxLength: 15,
          autofocus: true,
          decoration: InputDecoration(
            labelText: 'Password',
            helperText: 'Empty: as a guest, if it allows that',
            suffixIcon: IconButton(
              icon: Icon(_show ? Icons.visibility_off : Icons.visibility),
              onPressed: () => setState(() => _show = !_show),
            ),
          ),
          onSubmitted: (_) => _busy ? null : _go(),
        ),
        CheckboxListTile(
          contentPadding: EdgeInsets.zero,
          value: _remember,
          onChanged: _busy ? null : (v) => setState(() => _remember = v ?? true),
          title: const Text('Remember on this phone'),
        ),
        if (_busy) const LinearProgressIndicator(),
        if (_error != null) Text(_error!, style: TextStyle(color: theme.colorScheme.error)),
      ]),
      actions: [
        TextButton(onPressed: _busy ? null : () => Navigator.pop(context), child: const Text('Cancel')),
        FilledButton(onPressed: _busy ? null : _go, child: const Text('Log in')),
      ],
    );
  }
}

// ---- A status as a list (repeater or room) ----

class StatusView extends StatelessWidget {
  final RemoteStatus s;
  const StatusView(this.s, {super.key});

  @override
  Widget build(BuildContext context) {
    final rows = <(String, String)>[
      ('Battery', '${(s.battMv / 1000).toStringAsFixed(2)} V'),
      ('Up for', durationText(s.uptimeS)),
      ('Noise floor', '${s.noiseFloor} dBm'),
      ('Last signal', '${s.lastRssi} dBm, SNR ${s.lastSnr.toStringAsFixed(1)} dB'),
      ('Received', '${s.recv} (flood ${s.recvFlood}, direct ${s.recvDirect})'),
      ('Sent', '${s.sent} (flood ${s.sentFlood}, direct ${s.sentDirect})'),
      ('Duplicates dropped', 'flood ${s.floodDups}, direct ${s.directDups}'),
      ('Transmit time', durationText(s.airTimeS)),
      if (s.rxAirTimeS != null) ('Receive time', durationText(s.rxAirTimeS!)),
      if (s.recvErrors != null) ('Receive errors', '${s.recvErrors}'),
      ('Waiting to send', '${s.txQueue}'),
      if (s.errEvents != 0) ('Error events', '${s.errEvents}'),
      if (s.posted != null) ('Posts', '${s.posted}'),
      if (s.postPushes != null) ('Posts sent out', '${s.postPushes}'),
    ];
    return Column(children: [
      for (final (k, v) in rows) ListTile(dense: true, title: Text(k), trailing: Text(v)),
    ]);
  }
}

// A tab's body: what it shows, a button that asks, and the last error.
class _AskPanel extends StatelessWidget {
  final String button, hint;
  final bool busy, enabled;
  final String? error;
  final VoidCallback onAsk;
  final Widget? child;
  const _AskPanel(
      {required this.button,
      required this.hint,
      required this.busy,
      required this.enabled,
      required this.onAsk,
      this.error,
      this.child});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    return ListView(padding: const EdgeInsets.only(bottom: 24), children: [
      Padding(
        padding: const EdgeInsets.fromLTRB(16, 16, 16, 8),
        child: Row(children: [
          FilledButton.icon(
            onPressed: busy || !enabled ? null : onAsk,
            icon: busy
                ? const SizedBox(width: 18, height: 18, child: CircularProgressIndicator(strokeWidth: 2))
                : const Icon(Icons.refresh),
            label: Text(button),
          ),
        ]),
      ),
      if (error != null)
        Padding(
          padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
          child: Text(error!, style: TextStyle(color: theme.colorScheme.error)),
        ),
      if (child != null)
        child!
      else
        Padding(
          padding: const EdgeInsets.all(16),
          child: Text(hint, style: theme.textTheme.bodyMedium?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
        ),
    ]);
  }
}

// ---- A repeater's page ----

class RepeaterScreen extends StatefulWidget {
  final BoardSession session;
  final Contact contact;
  const RepeaterScreen({super.key, required this.session, required this.contact});

  @override
  State<RepeaterScreen> createState() => _RepeaterScreenState();
}

class _RepeaterScreenState extends State<RepeaterScreen> {
  RemoteStatus? _status;
  List<Reading>? _readings;
  NeighbourPage? _neigh;
  final List<Neighbour> _neighbours = [];
  String? _busy; // which tab is waiting
  final Map<String, String> _errors = {};
  final _cmd = TextEditingController();

  BoardSession get _s => widget.session;
  RemoteController get _r => _s.remote;
  Contact get _c => widget.contact;

  @override
  void dispose() {
    _cmd.dispose();
    super.dispose();
  }

  Future<void> _ask(String tab, Future<void> Function() f) async {
    setState(() {
      _busy = tab;
      _errors.remove(tab);
    });
    try {
      await f();
    } catch (e) {
      _errors[tab] = '$e';
    } finally {
      if (mounted) setState(() => _busy = null);
    }
  }

  String _nameOf(String prefixHex) {
    for (final c in _s.chats.store?.contacts ?? <Contact>[]) {
      if (c.keyHex.startsWith(prefixHex)) return c.name;
    }
    return prefixHex.substring(0, 8);
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([_s, _r]),
      builder: (context, _) {
        final login = _r.loggedIn[_c.keyHex];
        final can = login != null && !_s.lost && _busy == null;
        return DefaultTabController(
          length: 4,
          child: Scaffold(
            appBar: AppBar(
              title: Text(_c.name, maxLines: 1, overflow: TextOverflow.ellipsis),
              bottom: const TabBar(isScrollable: true, tabs: [
                Tab(text: 'Status'),
                Tab(text: 'Telemetry'),
                Tab(text: 'Neighbours'),
                Tab(text: 'Commands'),
              ]),
            ),
            body: Column(children: [
              if (_s.lost) const MaterialBanner(content: Text('The board disconnected.'), actions: [SizedBox()]),
              if (login == null && !_s.lost)
                MaterialBanner(
                  content: const Text('Not logged in.'),
                  actions: [
                    TextButton(onPressed: () => openLogin(context, _s, _c, navigate: false), child: const Text('Log in'))
                  ],
                ),
              Expanded(
                child: TabBarView(children: [
                  _AskPanel(
                    button: 'Ask for status',
                    hint: 'Battery, uptime, packets, noise floor and signal, from the repeater itself.',
                    busy: _busy == 'status',
                    enabled: can,
                    error: _errors['status'],
                    onAsk: () => _ask('status', () async => _status = await _r.status(_c)),
                    child: _status == null ? null : StatusView(_status!),
                  ),
                  _AskPanel(
                    button: 'Ask for telemetry',
                    hint: 'Its sensor readings: battery voltage, temperature and any sensors it has.',
                    busy: _busy == 'telemetry',
                    enabled: can,
                    error: _errors['telemetry'],
                    onAsk: () => _ask('telemetry', () async => _readings = await _r.telemetry(_c)),
                    child: _readings == null
                        ? null
                        : Column(children: [
                            if (_readings!.isEmpty) const ListTile(title: Text('No readings')),
                            for (final r in _readings!)
                              ListTile(
                                dense: true,
                                title: Text(r.label),
                                subtitle: r.channel == 1 ? null : Text('Channel ${r.channel}'),
                                trailing: Text(r.value),
                              ),
                          ]),
                  ),
                  _AskPanel(
                    button: _neigh == null ? 'Ask for neighbours' : 'Ask again',
                    hint: 'The repeaters it hears directly, strongest first.',
                    busy: _busy == 'neighbours',
                    enabled: can,
                    error: _errors['neighbours'],
                    onAsk: () => _ask('neighbours', () async {
                      final p = await _r.neighbours(_c);
                      _neigh = p;
                      _neighbours
                        ..clear()
                        ..addAll(p.list);
                    }),
                    child: _neigh == null
                        ? null
                        : Column(children: [
                            ListTile(dense: true, title: Text('Hears ${_neigh!.total}')),
                            for (final n in _neighbours)
                              ListTile(
                                dense: true,
                                leading: const Icon(Icons.cell_tower),
                                title: Text(_nameOf(n.prefixHex)),
                                subtitle: Text('Heard ${agoText(DateTime.now().millisecondsSinceEpoch ~/ 1000 - n.heardSecsAgo)}'),
                                trailing: Text('SNR ${n.snr.toStringAsFixed(1)} dB'),
                              ),
                            if (_neighbours.length < _neigh!.total)
                              TextButton(
                                onPressed: can
                                    ? () => _ask('neighbours', () async {
                                          final p = await _r.neighbours(_c, offset: _neighbours.length);
                                          _neigh = p;
                                          _neighbours.addAll(p.list);
                                        })
                                    : null,
                                child: const Text('More'),
                              ),
                          ]),
                  ),
                  _commands(context, login, can),
                ]),
              ),
            ]),
          ),
        );
      },
    );
  }

  Widget _commands(BuildContext context, LoginResult? login, bool can) {
    final theme = Theme.of(context);
    if (login != null && !login.admin) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(32),
          child: Text('Logged in as ${login.roleName}. Commands need the admin password.',
              textAlign: TextAlign.center,
              style: theme.textTheme.bodyLarge?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
        ),
      );
    }
    final lines = _r.console[_c.keyHex] ?? const <CliLine>[];
    final busy = lines.any((l) => l.reply == null);
    void send() {
      final t = _cmd.text.trim();
      if (t.isEmpty) return;
      _cmd.clear();
      _r.command(_c, t);
    }

    final mono = theme.textTheme.bodyMedium?.copyWith(fontFamily: 'monospace');
    return Column(children: [
      Expanded(
        child: lines.isEmpty
            ? Center(
                child: Padding(
                  padding: const EdgeInsets.all(32),
                  child: Text('Commands go to the repeater as you type them, e.g. "ver", "get name", "clock".',
                      textAlign: TextAlign.center,
                      style: theme.textTheme.bodyMedium?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
                ),
              )
            : ListView(reverse: true, padding: const EdgeInsets.all(12), children: [
                for (final l in lines.reversed)
                  Padding(
                    padding: const EdgeInsets.only(bottom: 10),
                    child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                      Text('> ${l.command}', style: mono?.copyWith(color: theme.colorScheme.primary)),
                      Text(l.reply ?? '…',
                          style: mono?.copyWith(color: l.failed ? theme.colorScheme.error : null)),
                    ]),
                  ),
              ]),
      ),
      SafeArea(
        top: false,
        child: Padding(
          padding: const EdgeInsets.fromLTRB(12, 4, 8, 8),
          child: Row(children: [
            Expanded(
              child: TextField(
                controller: _cmd,
                enabled: login != null && !_s.lost,
                autocorrect: false,
                enableSuggestions: false,
                style: mono,
                decoration: const InputDecoration(hintText: 'Command', border: OutlineInputBorder(), isDense: true),
                onSubmitted: (_) => busy ? null : send(),
              ),
            ),
            IconButton(
              icon: const Icon(Icons.send),
              onPressed: login != null && !_s.lost && !busy ? send : null,
            ),
          ]),
        ),
      ),
    ]);
  }
}

// ---- A room's status ----

class RoomStatusScreen extends StatefulWidget {
  final BoardSession session;
  final Contact contact;
  const RoomStatusScreen({super.key, required this.session, required this.contact});

  @override
  State<RoomStatusScreen> createState() => _RoomStatusScreenState();
}

class _RoomStatusScreenState extends State<RoomStatusScreen> {
  RemoteStatus? _status;
  bool _busy = false;
  String? _error;

  @override
  Widget build(BuildContext context) {
    final s = widget.session;
    return ListenableBuilder(
      listenable: Listenable.merge([s, s.remote]),
      builder: (context, _) {
        final login = s.remote.loggedIn[widget.contact.keyHex];
        return Scaffold(
          appBar: AppBar(title: Text('${widget.contact.name}: status', maxLines: 1, overflow: TextOverflow.ellipsis)),
          body: _AskPanel(
            button: 'Ask for status',
            hint: login == null ? 'Log in first.' : 'Battery, uptime, packets and posts, from the room server itself.',
            busy: _busy,
            enabled: login != null && !s.lost,
            error: _error,
            onAsk: () async {
              setState(() {
                _busy = true;
                _error = null;
              });
              try {
                _status = await s.remote.status(widget.contact);
              } catch (e) {
                _error = '$e';
              } finally {
                if (mounted) setState(() => _busy = false);
              }
            },
            child: _status == null ? null : StatusView(_status!),
          ),
        );
      },
    );
  }
}
