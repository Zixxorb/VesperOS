// Settings > Radio > Radio: MeshCore's frequency, bandwidth, spreading factor, coding rate and
// transmit power, changed together and saved with one button (as the board's own Edit radio).

import 'package:material_ui/material_ui.dart';

import '../session.dart';

// LoRa's bandwidths (Hz), as the board's own editor offers them
const _bandwidths = [7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000, 500000];

String khz(int hz) {
  var t = (hz / 1000).toStringAsFixed(2);
  while (t.contains('.') && (t.endsWith('0') || t.endsWith('.'))) {
    t = t.substring(0, t.length - 1);
  }
  return t;
}

String mhz(int khzValue) {
  var t = (khzValue / 1000).toStringAsFixed(3);
  while (t.contains('.') && (t.endsWith('0') || t.endsWith('.'))) {
    t = t.substring(0, t.length - 1);
  }
  return t;
}

class RadioScreen extends StatefulWidget {
  final BoardSession session;
  const RadioScreen({super.key, required this.session});

  @override
  State<RadioScreen> createState() => _RadioScreenState();
}

class _RadioScreenState extends State<RadioScreen> {
  late final _freq = TextEditingController(text: mhz(widget.session.self!.freqKhz));
  late int _bw = _nearestBw(widget.session.self!.bwHz);
  late int _sf = widget.session.self!.sf;
  late int _cr = widget.session.self!.cr;
  late double _power = widget.session.self!.txPower.toDouble();
  bool _saving = false;

  static int _nearestBw(int hz) {
    var best = _bandwidths.first;
    for (final b in _bandwidths) {
      if ((b - hz).abs() < (best - hz).abs()) best = b;
    }
    return best;
  }

  @override
  void dispose() {
    _freq.dispose();
    super.dispose();
  }

  int? get _freqKhz {
    final v = double.tryParse(_freq.text.trim().replaceAll(',', '.'));
    if (v == null || v < 150 || v > 2500) return null;
    return (v * 1000).round();
  }

  Future<void> _save() async {
    final me = widget.session.self!;
    final f = _freqKhz;
    if (f == null) {
      ScaffoldMessenger.of(context).showSnackBar(const SnackBar(content: Text('Frequency: 150 to 2500 MHz')));
      return;
    }
    final radioChanged = f != me.freqKhz || _bw != _nearestBw(me.bwHz) || _sf != me.sf || _cr != me.cr;
    if (radioChanged) {
      final ok = await showDialog<bool>(
        context: context,
        builder: (ctx) => AlertDialog(
          title: const Text('Change the radio?'),
          content: const Text('Nodes on the old settings won\'t hear this one, and it won\'t hear them, '
              'until they change too.'),
          actions: [
            TextButton(onPressed: () => Navigator.of(ctx).pop(false), child: const Text('Cancel')),
            FilledButton(onPressed: () => Navigator.of(ctx).pop(true), child: const Text('Change')),
          ],
        ),
      );
      if (ok != true) return;
    }
    setState(() => _saving = true);
    try {
      await widget.session.setRadio(
          freqKhz: f, bwHz: radioChanged ? _bw : me.bwHz, sf: _sf, cr: _cr, txPower: _power.round());
      if (mounted) Navigator.of(context).pop();
    } catch (e) {
      if (mounted) {
        setState(() => _saving = false);
        ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text('Radio: $e')));
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    final me = widget.session.self!;
    final maxPower = me.maxTxPower > 0 ? me.maxTxPower : 22;
    Widget choice<T>(String label, T value, List<T> values, String Function(T) name, ValueChanged<T> set) => ListTile(
          title: Text(label),
          trailing: DropdownButton<T>(
            value: value,
            items: [for (final v in values) DropdownMenuItem(value: v, child: Text(name(v)))],
            onChanged: _saving ? null : (v) => v == null ? null : setState(() => set(v)),
          ),
        );
    return Scaffold(
      appBar: AppBar(title: const Text('Radio')),
      body: ListView(children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 8, 16, 8),
          child: TextField(
            controller: _freq,
            enabled: !_saving,
            keyboardType: const TextInputType.numberWithOptions(decimal: true),
            decoration: const InputDecoration(labelText: 'Frequency', suffixText: 'MHz'),
            onChanged: (_) => setState(() {}),
          ),
        ),
        choice<int>('Bandwidth', _bw, _bandwidths, (v) => '${khz(v)} kHz', (v) => _bw = v),
        choice<int>('Spreading factor', _sf, [5, 6, 7, 8, 9, 10, 11, 12], (v) => 'SF$v', (v) => _sf = v),
        choice<int>('Coding rate', _cr, [5, 6, 7, 8], (v) => '4/$v (CR$v)', (v) => _cr = v),
        ListTile(
          title: const Text('Transmit power'),
          trailing: Text('${_power.round()} dBm', style: Theme.of(context).textTheme.titleMedium),
          subtitle: Slider(
            value: _power.clamp(-9, maxPower.toDouble()),
            min: -9,
            max: maxPower.toDouble(),
            divisions: maxPower + 9,
            onChanged: _saving ? null : (v) => setState(() => _power = v),
          ),
        ),
        Padding(
          padding: const EdgeInsets.all(16),
          child: FilledButton(
            onPressed: _saving || _freqKhz == null ? null : _save,
            child: _saving
                ? const SizedBox(width: 20, height: 20, child: CircularProgressIndicator(strokeWidth: 2))
                : const Text('Save'),
          ),
        ),
      ]),
    );
  }
}
