// Finds Vesper / MeshCore boards nearby and connects to one. The last board is remembered: the
// app connects to it again when it opens (the user's choice, 2026-12-13), unless the user left it
// with Back last time.

import 'dart:async';

import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'package:universal_ble/universal_ble.dart';

import '../link.dart';
import '../notifications.dart';
import '../platform.dart';
import '../session.dart';
import '../store.dart';
import '../version.dart';
import 'home_screen.dart';
import 'look_picker.dart';
import 'map_screen.dart';
import 'wifi_screen.dart';

class ConnectScreen extends StatefulWidget {
  const ConnectScreen({super.key});

  @override
  State<ConnectScreen> createState() => _ConnectScreenState();
}

class _ConnectScreenState extends State<ConnectScreen> {
  final Map<String, BleDevice> _found = {};
  bool _scanning = false;
  String? _connecting; // device id
  String? _error;
  Timer? _stopTimer;
  VesperLink? _link; // the one connecting (Cancel)
  String? _lastId, _lastName; // the last board used

  static const _kId = 'last_board_id', _kName = 'last_board_name', _kAuto = 'last_board_auto';

  @override
  void initState() {
    super.initState();
    UniversalBle.onScanResult = _onResult;
    WidgetsBinding.instance.addPostFrameCallback((_) => _startUp());
  }

  // The last board again if the app was left connected to it; else a scan
  Future<void> _startUp() async {
    final p = await SharedPreferences.getInstance();
    _lastId = p.getString(_kId);
    _lastName = p.getString(_kName);
    if (mounted) setState(() {});
    if (_lastId != null && (p.getBool(_kAuto) ?? false) && !_asideOpen) {
      try {
        await UniversalBle.requestPermissions();
        await Notifications.instance.askPermission();
        if (await UniversalBle.getBluetoothAvailabilityState() != AvailabilityState.poweredOff && !_asideOpen) {
          if (await _connectTo(_lastId!, _lastName ?? 'Board', auto: true)) return;
        }
      } catch (_) {}
    }
    if (mounted && !_asideOpen) await _scan();
  }

  static Future<void> _remember(String id, String name, bool auto) async {
    final p = await SharedPreferences.getInstance();
    await p.setString(_kId, id);
    await p.setString(_kName, name);
    await p.setBool(_kAuto, auto);
  }

  @override
  void dispose() {
    _stopTimer?.cancel();
    UniversalBle.onScanResult = null;
    UniversalBle.stopScan().catchError((_) {});
    super.dispose();
  }

  void _onResult(BleDevice d) {
    final name = d.name ?? '';
    final isBoard = d.services.any((s) => s.toLowerCase() == nusService) || name.startsWith('MeshCore-');
    if (!isBoard || !mounted) return;
    setState(() => _found[d.deviceId] = d);
  }

  Future<void> _scan() async {
    setState(() {
      _error = null;
      _found.clear();
    });
    try {
      await UniversalBle.requestPermissions();
      // (asked here, on the first screen: asked later it could meet the pairing prompt and be lost)
      await Notifications.instance.askPermission();
      final state = await UniversalBle.getBluetoothAvailabilityState();
      if (state == AvailabilityState.poweredOff) {
        setState(() => _error = 'Bluetooth is off on this phone.');
        return;
      }
      await UniversalBle.startScan(scanFilter: ScanFilter(withServices: [nusService]));
      setState(() => _scanning = true);
      _stopTimer?.cancel();
      _stopTimer = Timer(const Duration(seconds: 12), _stop);
    } catch (e) {
      if (!mounted) return;
      final refused = onIos && '$e'.toLowerCase().contains('not authorized');
      setState(() => _error = refused
          ? 'Vesper isn\'t allowed to use Bluetooth. Turn it on in Settings > Privacy & Security > Bluetooth.'
          : 'Can\'t scan: $e');
    }
  }

  Future<void> _stop() async {
    _stopTimer?.cancel();
    try {
      await UniversalBle.stopScan();
    } catch (_) {}
    if (mounted) setState(() => _scanning = false);
  }

  Future<void> _connect(BleDevice d) => _connectTo(d.deviceId, d.name ?? 'Board');

  // Connects, then the dashboard until the user leaves it. False: it didn't connect.
  Future<bool> _connectTo(String id, String name, {bool auto = false}) async {
    await _stop();
    setState(() {
      _connecting = id;
      _error = null;
    });
    final link = _link = VesperLink(id);
    try {
      await link.open();
      if (_cancelled) throw LinkException('Cancelled'); // (Cancel came as it connected)
      if (!mounted) {
        await link.close();
        return true;
      }
      await _remember(id, name, true); // (opening the app comes back here)
      if (!mounted) {
        await link.close();
        return true;
      }
      setState(() {
        _lastId = id;
        _lastName = name;
      });
      await Navigator.of(context).push(MaterialPageRoute(
        builder: (_) => HomeScreen(link: link, fallbackName: name),
      ));
      await _remember(id, name, false); // left with Back: the board list next time
      await link.close();
      return true;
    } catch (e) {
      await link.close();
      if (mounted && !_cancelled) {
        setState(() => _error = auto ? 'Couldn\'t reach $name: $e' : 'Couldn\'t connect: $e');
      }
      return false;
    } finally {
      _cancelled = false;
      _link = null;
      if (mounted) setState(() => _connecting = null);
    }
  }

  bool _cancelled = false;

  Future<void> _cancel() async {
    _cancelled = true;
    final id = _connecting, name = _lastName;
    if (id != null && id == _lastId && name != null) await _remember(id, name, false);
    await _link?.close();
  }

  // A board over Wi-Fi, or the Map: no Bluetooth needed. A board being connected is given up first (it would
  // open its dashboard on top), without changing that it's tried again the next time the app opens.
  bool _asideOpen = false;

  Future<void> _openWifi() => _openAside(() async => const WifiScreen());

  // The Map without a board: the nodes saved from the last one
  Future<void> _openMap() => _openAside(() async => _SavedMap(await ChatStore.latest()));

  Future<void> _openAside(Future<Widget> Function() screen) async {
    if (_asideOpen) return;
    _asideOpen = true;
    try {
      if (_connecting != null) {
        _cancelled = true;
        await _link?.close();
        for (var i = 0; i < 100 && mounted && _connecting != null; i++) {
          await Future<void>.delayed(const Duration(milliseconds: 100));
        }
      }
      await _stop();
      if (!mounted || _connecting != null || !(ModalRoute.of(context)?.isCurrent ?? true)) return;
      final page = await screen();
      if (!mounted || _connecting != null) return; // (a board tapped meanwhile)
      await Navigator.of(context).push(MaterialPageRoute<void>(builder: (_) => page));
    } finally {
      _asideOpen = false;
    }
  }

  @override
  Widget build(BuildContext context) {
    final devices = _found.values.toList()
      ..sort((a, b) => (b.rssi ?? -200).compareTo(a.rssi ?? -200));
    final theme = Theme.of(context);
    return Scaffold(
      appBar: AppBar(title: const Text('Vesper'), actions: [
        IconButton(
          tooltip: 'App colors',
          icon: const Icon(Icons.palette_outlined),
          onPressed: () => showLookPicker(context),
        ),
        IconButton(
          tooltip: 'About',
          icon: const Icon(Icons.info_outline),
          onPressed: () => showAboutDialog(
            context: context,
            applicationName: 'Vesper',
            applicationVersion: 'Version $appVersion',
            applicationLegalese: 'Settings and more for Vesper boards. MIT license.',
          ),
        ),
      ]),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 4, 16, 8),
            child: Text(
              'A board talks to one app at a time: disconnect the MeshCore app first '
              '(or turn its Bluetooth link off), then pick your board.',
              style: theme.textTheme.bodyLarge,
            ),
          ),
          if (_error != null)
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
              child: Text(_error!, style: theme.textTheme.bodyLarge?.copyWith(color: theme.colorScheme.error)),
            ),
          if (_lastId != null && !_found.containsKey(_lastId))
            ListTile(
              leading: const Icon(Icons.history),
              title: Text(_lastName ?? _lastId!),
              subtitle: Text(_connecting == _lastId ? 'Connecting…' : 'Last used'),
              trailing: _connecting == _lastId
                  ? TextButton(onPressed: _cancel, child: const Text('Cancel'))
                  : const Icon(Icons.chevron_right),
              onTap: _connecting == null ? () => _connectTo(_lastId!, _lastName ?? 'Board') : null,
            ),
          ListTile(
            leading: const Icon(Icons.wifi),
            title: const Text('Board over Wi-Fi'),
            subtitle: const Text('Read its logs or update it, without Bluetooth'),
            trailing: const Icon(Icons.chevron_right),
            onTap: _openWifi,
          ),
          if (_lastId != null)
            ListTile(
              leading: const Icon(Icons.map_outlined),
              title: const Text('Map'),
              subtitle: const Text('The nodes saved from your last board, without connecting'),
              trailing: const Icon(Icons.chevron_right),
              onTap: _openMap,
            ),
          if (_scanning) const LinearProgressIndicator(),
          Expanded(
            child: devices.isEmpty
                ? Center(
                    child: Text(_scanning ? 'Looking for boards…' : 'No boards found',
                        style: theme.textTheme.titleMedium),
                  )
                : ListView(
                    children: [
                      for (final d in devices)
                        ListTile(
                          leading: const Icon(Icons.memory),
                          title: Text(d.name ?? d.deviceId),
                          subtitle: Text(d.rssi != null ? 'Signal ${d.rssi} dBm' : d.deviceId),
                          trailing: _connecting == d.deviceId
                              ? const SizedBox(width: 24, height: 24, child: CircularProgressIndicator(strokeWidth: 3))
                              : const Icon(Icons.chevron_right),
                          onTap: _connecting == null ? () => _connect(d) : null,
                        ),
                    ],
                  ),
          ),
        ],
      ),
      floatingActionButton: FloatingActionButton.extended(
        onPressed: _scanning || _connecting != null ? null : _scan,
        icon: const Icon(Icons.bluetooth_searching),
        label: const Text('Scan'),
      ),
    );
  }
}

// The Map on what was saved from the last board: a session that never connects, gone with the page
class _SavedMap extends StatefulWidget {
  final ChatStore? store;
  const _SavedMap(this.store);

  @override
  State<_SavedMap> createState() => _SavedMapState();
}

class _SavedMapState extends State<_SavedMap> {
  late final _s = BoardSession(VesperLink(''), '')..chats.store = widget.store;

  @override
  void dispose() {
    _s.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) => MapScreen(session: _s, saved: true);
}
