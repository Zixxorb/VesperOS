// Finds Vesper / MeshCore boards nearby and connects to one.

import 'dart:async';

import 'package:material_ui/material_ui.dart';
import 'package:universal_ble/universal_ble.dart';

import '../link.dart';
import '../notifications.dart';
import 'home_screen.dart';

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

  @override
  void initState() {
    super.initState();
    UniversalBle.onScanResult = _onResult;
    WidgetsBinding.instance.addPostFrameCallback((_) => _scan());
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
      setState(() => _error = 'Can\'t scan: $e');
    }
  }

  Future<void> _stop() async {
    _stopTimer?.cancel();
    try {
      await UniversalBle.stopScan();
    } catch (_) {}
    if (mounted) setState(() => _scanning = false);
  }

  Future<void> _connect(BleDevice d) async {
    await _stop();
    setState(() {
      _connecting = d.deviceId;
      _error = null;
    });
    final link = VesperLink(d.deviceId);
    try {
      await link.open();
      if (!mounted) {
        await link.close();
        return;
      }
      await Navigator.of(context).push(MaterialPageRoute(
        builder: (_) => HomeScreen(link: link, fallbackName: d.name ?? 'Board'),
      ));
      await link.close();
    } catch (e) {
      await link.close();
      if (mounted) setState(() => _error = 'Couldn\'t connect: $e');
    } finally {
      if (mounted) setState(() => _connecting = null);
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
          tooltip: 'About',
          icon: const Icon(Icons.info_outline),
          onPressed: () => showAboutDialog(
            context: context,
            applicationName: 'Vesper',
            applicationLegalese: 'Settings and more for Vesper boards. MIT licence.',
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
