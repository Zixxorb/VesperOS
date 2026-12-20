// Chats: two tabs, Channels and Direct (as the MeshCore app). Each row: the name, the last
// message, its time and the unread count; newest first.

import 'package:material_ui/material_ui.dart';

import '../chats.dart';
import '../dates.dart';
import '../mesh.dart';
import '../session.dart';
import 'conversation_screen.dart';
import 'link_banner.dart';

// "2:05 PM" (or "14:05", as the phone's clock) today, "Mon" this week, "Dec 3" (US) or "3 Dec" before
String shortTime(int ms) {
  if (ms == 0) return '';
  final t = DateTime.fromMillisecondsSinceEpoch(ms);
  final now = DateTime.now();
  final today = DateTime(now.year, now.month, now.day);
  if (!t.isBefore(today)) return clockTime(t);
  if (today.difference(t).inDays < 6) return const ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'][t.weekday - 1];
  return shortDay(t);
}

class ChatsScreen extends StatelessWidget {
  final BoardSession session;
  const ChatsScreen({super.key, required this.session});

  ChatsController get _c => session.chats;

  void _open(BuildContext context, Conversation conv) {
    Navigator.of(context).push(MaterialPageRoute<void>(
      builder: (_) => ConversationScreen(session: session, conversation: conv),
    ));
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([session, _c]),
      builder: (context, _) {
        Widget tab(String label, int unread) => Tab(
              child: Row(mainAxisSize: MainAxisSize.min, children: [
                Text(label),
                if (unread > 0) ...[const SizedBox(width: 8), Badge(label: Text(unread > 99 ? '99+' : '$unread'))],
              ]),
            );
        return DefaultTabController(
          length: 2,
          child: Scaffold(
            appBar: AppBar(
              title: const Text('Chats'),
              bottom: TabBar(tabs: [
                tab('Channels', _c.unreadIn(channels: true)),
                tab('Direct', _c.unreadIn(channels: false)),
              ]),
            ),
            body: Column(children: [
              LinkBanner(session: session),
              if (_c.syncLabel != null) ..._progress(context, _c.syncLabel!),
              Expanded(
                child: TabBarView(children: [
                  _channels(context),
                  _direct(context),
                ]),
              ),
            ]),
          ),
        );
      },
    );
  }

  // The sync: a thin bar (with an end where the total is known) and what it's reading.
  List<Widget> _progress(BuildContext context, String label) {
    final theme = Theme.of(context);
    return [
      LinearProgressIndicator(value: _c.syncFraction),
      Align(
        alignment: AlignmentDirectional.centerStart,
        child: Padding(
          padding: const EdgeInsets.fromLTRB(16, 4, 16, 4),
          child: Text(label, style: theme.textTheme.bodySmall?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
        ),
      ),
    ];
  }

  Widget _channels(BuildContext context) {
    final rows = _c.channelRows;
    if (rows.isEmpty) return _empty(context, _c.syncing ? 'Reading channels…' : 'No channels on this board.');
    return ListView(children: [
      for (final (ch, conv) in rows)
        _ChatRow(
          icon: Icons.tag,
          name: ch.name,
          conversation: conv,
          onTap: () => _open(context, _c.conversationForChannel(ch)),
          // a long press: read, without opening it (the user's ask, 2026-12-19; Direct too, 12-20)
          onLongPress: conv != null && conv.unread > 0 ? () => _c.readFromList(conv) : null,
        ),
    ]);
  }

  Widget _direct(BuildContext context) {
    final rows = _c.directRows;
    if (rows.isEmpty) return _empty(context, _c.syncing ? 'Reading contacts…' : 'No contacts yet.');
    return ListView(children: [
      for (final (contact, conv) in rows)
        _ChatRow(
          icon: contact?.type == contactRoom ? Icons.forum_outlined : Icons.person_outline,
          name: contact?.name ?? conv!.name,
          conversation: conv,
          onTap: () => _open(context, contact != null ? _c.conversationForContact(contact) : conv!),
          onLongPress: conv != null && conv.unread > 0 ? () => _c.readFromList(conv) : null, // (as Channels)
        ),
    ]);
  }

  Widget _empty(BuildContext context, String text) {
    final theme = Theme.of(context);
    return Center(
      child: Text(text, style: theme.textTheme.bodyLarge?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
    );
  }
}

class _ChatRow extends StatelessWidget {
  final IconData icon;
  final String name;
  final Conversation? conversation;
  final VoidCallback onTap;
  final VoidCallback? onLongPress;
  const _ChatRow(
      {required this.icon, required this.name, required this.conversation, required this.onTap, this.onLongPress});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final last = conversation?.last;
    final unread = conversation?.unread ?? 0;
    final who = last == null ? null : (last.outgoing ? 'You' : last.sender);
    final preview = last == null ? '' : (who != null ? '$who: ${last.text}' : last.text);
    return ListTile(
      leading: CircleAvatar(child: Icon(icon)),
      title: Text(name, maxLines: 1, overflow: TextOverflow.ellipsis,
          style: unread > 0 ? const TextStyle(fontWeight: FontWeight.bold) : null),
      subtitle: preview.isEmpty ? null : Text(preview, maxLines: 1, overflow: TextOverflow.ellipsis),
      trailing: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        crossAxisAlignment: CrossAxisAlignment.end,
        children: [
          Text(shortTime(last?.arrived ?? 0),
              style: theme.textTheme.bodySmall?.copyWith(
                  color: unread > 0 ? theme.colorScheme.primary : theme.colorScheme.onSurfaceVariant)),
          const SizedBox(height: 4),
          if (unread > 0) Badge(
              label: Text(unread > 99 ? '99+' : '$unread'),
              backgroundColor: theme.colorScheme.primary,
              textColor: theme.colorScheme.onPrimary,
            ),
        ],
      ),
      onTap: onTap,
      onLongPress: onLongPress, // (the list tile's own buzz says it took)
    );
  }
}
