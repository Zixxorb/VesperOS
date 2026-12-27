// One conversation: the messages (own on the right with how far they got), and a text field.
// Nothing is sent but by the Send button (or "Send again" on a failed one).

import 'dart:convert';

import 'package:flutter/services.dart' show Clipboard, ClipboardData;
import 'package:material_ui/material_ui.dart';

import '../chats.dart';
import '../dates.dart';
import '../mesh.dart';
import '../session.dart';
import 'remote_screens.dart';
import 'link_banner.dart';

class ConversationScreen extends StatefulWidget {
  final BoardSession session;
  final Conversation conversation;
  const ConversationScreen({super.key, required this.session, required this.conversation});

  @override
  State<ConversationScreen> createState() => _ConversationScreenState();
}

class _ConversationScreenState extends State<ConversationScreen> {
  // A room not logged into on this connection: a soft hint (a login from before may still hold on
  // the server, so posting isn't blocked)
  List<Widget> _roomLogin(BuildContext context) {
    final s = widget.session;
    final room = _c.contactOf(_conv);
    if (room == null || room.type != contactRoom || s.lost || s.remote.loggedIn.containsKey(room.keyHex)) return const [];
    return [
      MaterialBanner(
        content: const Text('Not logged in to this room: posts may not get through, and new ones only come in after a login.'),
        actions: [TextButton(onPressed: () => openLogin(context, s, room, navigate: false), child: const Text('Log in'))],
      ),
    ];
  }

  final _text = TextEditingController();
  late final ResumeWatcher _resume = ResumeWatcher(() => _c.open(_conv), onPause: () => _c.close(_conv));
  ChatsController get _c => widget.session.chats;
  Conversation get _conv => widget.conversation;

  @override
  void initState() {
    super.initState();
    _resume; // (created: watching)
    _c.open(_conv);
    _text.addListener(() => setState(() {}));
  }

  @override
  void dispose() {
    _resume.dispose();
    _c.close(_conv);
    _text.dispose();
    super.dispose();
  }

  int get _bytes => utf8.encode(_text.text).length;

  bool get _canSend {
    final t = _text.text.trim();
    return t.isNotEmpty && _bytes <= _c.maxBytesFor(_conv) && widget.session.link.isOpen && _c.ready;
  }

  void _send() {
    if (!_canSend) return;
    final t = _text.text.trim();
    _text.clear();
    _c.send(_conv, t);
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([widget.session, _c, widget.session.remote]),
      builder: (context, _) {
        final msgs = _conv.messages;
        final contact = _c.contactOf(_conv);
        return Scaffold(
          appBar: AppBar(
            title: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Text(_conv.name, maxLines: 1, overflow: TextOverflow.ellipsis),
              Text(
                _conv.isChannel ? 'Channel' : _route(contact),
                style: Theme.of(context).textTheme.bodySmall,
              ),
            ]),
          ),
          body: Column(children: [
            LinkBanner(session: widget.session),
            ..._roomLogin(context),
            Expanded(
              child: msgs.isEmpty
                  ? const Center(child: Text('No messages yet.'))
                  : ListView.builder(
                      reverse: true, // (the newest at the bottom, where the field is)
                      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
                      itemCount: msgs.length,
                      itemBuilder: (context, i) => _bubble(context, msgs[msgs.length - 1 - i]),
                    ),
            ),
            _composer(context),
          ]),
        );
      },
    );
  }

  static String _route(Contact? c) {
    if (c == null) return 'Not in the board\'s contacts';
    if (c.type == contactRoom) return 'Room server';
    if (c.outPathLen == 0xFF) return 'No route yet: sent to the whole mesh';
    final hops = c.outPathLen & 63;
    return hops == 0 ? 'Direct, in range' : 'Route: $hops ${hops == 1 ? 'hop' : 'hops'}';
  }

  Widget _bubble(BuildContext context, ChatMessage m) {
    final theme = Theme.of(context);
    final mine = m.outgoing;
    final failed = m.status == MsgStatus.failed;
    final fg = mine ? theme.colorScheme.onPrimaryContainer : theme.colorScheme.onSurface;
    final small = theme.textTheme.bodySmall?.copyWith(color: fg.withValues(alpha: 0.7));
    return Align(
      alignment: mine ? Alignment.centerRight : Alignment.centerLeft,
      child: ConstrainedBox(
        constraints: BoxConstraints(maxWidth: MediaQuery.of(context).size.width * 0.8),
        child: Card(
          color: failed
              ? theme.colorScheme.errorContainer
              : mine
                  ? theme.colorScheme.primaryContainer
                  : theme.colorScheme.surfaceContainerHigh,
          margin: const EdgeInsets.symmetric(vertical: 3),
          clipBehavior: Clip.antiAlias,
          child: InkWell(
            onTap: failed ? () => _failed(context, m) : null,
            onLongPress: () => _details(context, m),
            child: Padding(
              padding: const EdgeInsets.fromLTRB(12, 8, 12, 6),
              child: Column(crossAxisAlignment: CrossAxisAlignment.start, mainAxisSize: MainAxisSize.min, children: [
                if (!mine && m.sender != null)
                  Text(m.sender!, style: theme.textTheme.labelLarge?.copyWith(color: theme.colorScheme.primary)),
                Text(m.text, style: theme.textTheme.bodyLarge?.copyWith(color: fg)),
                const SizedBox(height: 2),
                Row(mainAxisSize: MainAxisSize.min, children: [
                  Text(_time(m.shownMs), style: small),
                  if (mine) ...[
                    const SizedBox(width: 6),
                    Icon(_statusIcon(m.status), size: 15, color: failed ? theme.colorScheme.error : small?.color),
                    const SizedBox(width: 3),
                    Text(_statusLabel(m), style: small),
                  ],
                ]),
              ]),
            ),
          ),
        ),
      ),
    );
  }

  static IconData _statusIcon(MsgStatus s) {
    switch (s) {
      case MsgStatus.sending:
        return Icons.schedule;
      case MsgStatus.sent:
        return Icons.check;
      case MsgStatus.delivered:
        return Icons.done_all;
      case MsgStatus.failed:
        return Icons.error_outline;
      case MsgStatus.received:
        return Icons.call_received;
    }
  }

  static String _statusLabel(ChatMessage m) {
    switch (m.status) {
      case MsgStatus.sending:
        return 'Sending';
      case MsgStatus.sent:
        return m.awaiting && m.attempt > 0 ? 'Sent · try ${m.attempt + 1}' : 'Sent';
      case MsgStatus.delivered:
        return 'Delivered';
      case MsgStatus.failed:
        return 'Failed · tap to resend';
      case MsgStatus.received:
        return '';
    }
  }

  // "2:05 PM" (or "14:05", as the phone's clock), with the day if not today
  static String _time(int ms) {
    final t = DateTime.fromMillisecondsSinceEpoch(ms);
    final hm = clockTime(t);
    final now = DateTime.now();
    if (t.year == now.year && t.month == now.month && t.day == now.day) return hm;
    return '${numericDay(t)} $hm'; // (12/18 in the US, 18/12 elsewhere: dates.dart)
  }

  // "12/18/2026 7:11:05 PM" (the phone's date order and clock)
  static String _full(int ms) {
    final t = DateTime.fromMillisecondsSinceEpoch(ms);
    return '${numericDate(t)} ${clockTime(t, seconds: true)}';
  }

  Future<void> _failed(BuildContext context, ChatMessage m) async {
    // (asked first: a stray tap never sends)
    final again = await showModalBottomSheet<bool>(
      context: context,
      showDragHandle: true,
      builder: (ctx) => SafeArea(
        child: Column(mainAxisSize: MainAxisSize.min, children: [
          ListTile(
            leading: const Icon(Icons.send),
            title: const Text('Send again'),
            subtitle: Text(m.text, maxLines: 2, overflow: TextOverflow.ellipsis),
            enabled: widget.session.link.isOpen,
            onTap: () => Navigator.of(ctx).pop(true),
          ),
          ListTile(
            leading: const Icon(Icons.close),
            title: const Text('Cancel'),
            onTap: () => Navigator.of(ctx).pop(false),
          ),
        ]),
      ),
    );
    if (again == true) _c.resend(_conv, m);
  }

  void _details(BuildContext context, ChatMessage m) {
    final rows = <(String, String)>[
      if (m.sender != null && !m.outgoing) ('From', m.sender!),
      ('Sent', _full(m.time * 1000)),
      if (!m.outgoing) ('Received', _full(m.arrived)),
      if (m.pathLen != null) ('Route', m.pathLen == 0xFF ? 'Direct' : '${m.pathLen! & 63} ${(m.pathLen! & 63) == 1 ? 'hop' : 'hops'}'),
      if (m.snr != null) ('SNR', '${m.snr!.toStringAsFixed(2)} dB'),
      if (m.outgoing) ('Status', _statusLabel(m).split(' · ').first),
      if (m.outgoing && !_conv.isChannel) ('Tries', '${m.attempt + 1}'),
      if (m.roundTripMs != null) ('Round trip', '${(m.roundTripMs! / 1000).toStringAsFixed(1)} s'),
    ];
    showModalBottomSheet<void>(
      context: context,
      showDragHandle: true,
      builder: (ctx) => SafeArea(
        child: SingleChildScrollView(
          child: Column(mainAxisSize: MainAxisSize.min, children: [
            ListTile(
              leading: const Icon(Icons.copy),
              title: const Text('Copy text'),
              onTap: () async {
                Navigator.of(ctx).pop();
                await Clipboard.setData(ClipboardData(text: m.text));
                if (context.mounted) {
                  // (short: it's over the text field)
                  ScaffoldMessenger.of(context).showSnackBar(
                      const SnackBar(content: Text('Message copied'), duration: Duration(milliseconds: 1500)));
                }
              },
            ),
            const Divider(height: 1),
            for (final (k, v) in rows) ListTile(dense: true, title: Text(k), trailing: Text(v)),
            const SizedBox(height: 8),
          ]),
        ),
      ),
    );
  }

  Widget _composer(BuildContext context) {
    final theme = Theme.of(context);
    final max = _c.maxBytesFor(_conv);
    final used = _bytes;
    final near = used >= max - 20;
    return SafeArea(
      top: false,
      child: Padding(
        padding: const EdgeInsets.fromLTRB(10, 4, 6, 8),
        child: Row(crossAxisAlignment: CrossAxisAlignment.end, children: [
          Expanded(
            child: TextField(
              controller: _text,
              minLines: 1,
              maxLines: 5,
              keyboardType: TextInputType.multiline,
              textCapitalization: TextCapitalization.sentences,
              decoration: InputDecoration(
                hintText: _conv.isChannel ? 'Message to ${_conv.name}' : 'Message',
                border: const OutlineInputBorder(borderRadius: BorderRadius.all(Radius.circular(22))),
                contentPadding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
                // (bytes, not letters: what the radio counts; shown near the end)
                counterText: near ? '$used / $max' : null,
                counterStyle: used > max ? TextStyle(color: theme.colorScheme.error) : null,
              ),
            ),
          ),
          IconButton(
            tooltip: 'Send',
            icon: const Icon(Icons.send),
            color: theme.colorScheme.primary,
            onPressed: _canSend ? _send : null,
          ),
        ]),
      ),
    );
  }
}
