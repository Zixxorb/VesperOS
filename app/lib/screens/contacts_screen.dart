// Contacts: the board's contact list in tabs by type (People, Repeaters, Rooms) and the nodes it
// heard but didn't save (Heard, with an Add button), a search over all of them. A contact's page:
// its route, favourite, message, share, reset route, remove. Nothing here sends on its own: each
// board command is a tap.

import 'package:flutter/services.dart' show Clipboard, ClipboardData;
import 'package:material_ui/material_ui.dart';

import '../chats.dart';
import '../mesh.dart';
import '../remote.dart';
import '../session.dart';
import 'conversation_screen.dart';
import 'map_screen.dart';
import 'remote_screens.dart';
import 'link_banner.dart';

// "just now", "5 min ago", "3 h ago", "2 d ago"; the contact's own clock, so roughly
String agoText(int unixSeconds) {
  if (unixSeconds == 0) return 'never';
  final diff = DateTime.now().millisecondsSinceEpoch ~/ 1000 - unixSeconds;
  if (diff < 60) return 'just now';
  if (diff < 3600) return '${diff ~/ 60} min ago';
  if (diff < 86400) return '${diff ~/ 3600} h ago';
  if (diff < 86400 * 60) return '${diff ~/ 86400} d ago';
  return 'over 2 months ago';
}

String routeText(Contact c) {
  if (!c.routeKnown) return 'No route yet';
  if (c.hops == 0) return 'Direct';
  return '${c.hops} ${c.hops == 1 ? 'hop' : 'hops'}';
}

IconData contactIcon(Contact c) => switch (c.type) {
      contactRepeater => Icons.cell_tower,
      contactRoom => Icons.forum_outlined,
      contactSensor => Icons.sensors,
      _ => Icons.person_outline,
    };

String typeName(Contact c) => switch (c.type) {
      contactRepeater => 'Repeater',
      contactRoom => 'Room server',
      contactSensor => 'Sensor',
      _ => 'Person',
    };

class ContactsScreen extends StatefulWidget {
  final BoardSession session;
  const ContactsScreen({super.key, required this.session});

  @override
  State<ContactsScreen> createState() => _ContactsScreenState();
}

class _ContactsScreenState extends State<ContactsScreen> {
  String _query = '';
  final Set<String> _adding = {};

  BoardSession get _s => widget.session;
  ChatsController get _c => _s.chats;

  bool _matches(Contact c) => _query.isEmpty || c.name.toLowerCase().contains(_query.toLowerCase());

  // favourites first, then the latest advert
  List<Contact> _of(bool Function(Contact) kind) {
    final list = [for (final c in _c.store?.contacts ?? <Contact>[]) if (kind(c) && _matches(c)) c];
    list.sort((a, b) {
      if (a.favourite != b.favourite) return a.favourite ? -1 : 1;
      return b.lastAdvert.compareTo(a.lastAdvert);
    });
    return list;
  }

  void _open(Contact c) {
    Navigator.of(context).push(MaterialPageRoute<void>(builder: (_) => ContactScreen(session: _s, contact: c)));
  }

  Future<void> _add(Contact c) async {
    setState(() => _adding.add(c.keyHex));
    try {
      await _c.addHeard(c);
      if (mounted) ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text('${c.name} added')));
    } catch (e) {
      if (mounted) ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text('Couldn\'t add: $e')));
    } finally {
      if (mounted) setState(() => _adding.remove(c.keyHex));
    }
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([_s, _c]),
      builder: (context, _) {
        final people = _of((c) => c.type == contactChat || c.type == contactSensor || c.type > contactSensor);
        final repeaters = _of((c) => c.type == contactRepeater);
        final rooms = _of((c) => c.type == contactRoom);
        final heard = [for (final c in _c.heardContacts) if (_matches(c)) c];
        final total = _c.store?.contacts.length ?? 0;
        final max = _s.device?.maxContacts ?? 0;
        final full = _c.contactsFull || (max > 0 && total >= max);
        Widget tab(String label, int badge) => Tab(
              // (four across a phone: a long name or large text shrinks to fit)
              child: FittedBox(
                fit: BoxFit.scaleDown,
                child: Row(mainAxisSize: MainAxisSize.min, children: [
                  Text(label),
                  if (badge > 0) ...[const SizedBox(width: 6), Badge(label: Text(badge > 99 ? '99+' : '$badge'))],
                ]),
              ),
            );
        return DefaultTabController(
          length: 4,
          child: Scaffold(
            appBar: AppBar(
              title: Text(max > 0 ? 'Contacts  $total / $max' : 'Contacts'),
              bottom: TabBar(labelPadding: const EdgeInsets.symmetric(horizontal: 4), tabs: [
                tab('People', 0),
                tab('Repeaters', 0),
                tab('Rooms', 0),
                tab('Heard', _c.heard.length),
              ]),
            ),
            body: Column(children: [
              LinkBanner(session: _s),
              if (full)
                const MaterialBanner(
                  content: Text('The board\'s contact list is full. Remove some to make room for new ones.'),
                  actions: [SizedBox()],
                ),
              Padding(
                padding: const EdgeInsets.fromLTRB(16, 8, 16, 4),
                child: TextField(
                  decoration: const InputDecoration(
                    prefixIcon: Icon(Icons.search),
                    hintText: 'Search by name',
                    border: OutlineInputBorder(),
                    isDense: true,
                  ),
                  onChanged: (v) => setState(() => _query = v.trim()),
                ),
              ),
              Expanded(
                child: TabBarView(children: [
                  _list(people, 'No people yet.'),
                  _list(repeaters, 'No repeaters yet.'),
                  _list(rooms, 'No room servers yet.'),
                  _heard(heard),
                ]),
              ),
            ]),
          ),
        );
      },
    );
  }

  Widget _list(List<Contact> list, String empty) {
    if (list.isEmpty) return _empty(_query.isNotEmpty ? 'Nothing matches.' : (_c.syncing ? 'Reading contacts…' : empty));
    return ListView.builder(
      itemCount: list.length,
      itemBuilder: (context, i) {
        final c = list[i];
        return ListTile(
          leading: CircleAvatar(child: Icon(contactIcon(c))),
          title: Row(children: [
            Flexible(child: Text(c.name, maxLines: 1, overflow: TextOverflow.ellipsis)),
            if (c.favourite) ...[const SizedBox(width: 6), const Icon(Icons.star, size: 16)],
          ]),
          subtitle: Text('${routeText(c)} · ${agoText(c.lastAdvert)}', maxLines: 1, overflow: TextOverflow.ellipsis),
          onTap: () => _open(c),
        );
      },
    );
  }

  Widget _heard(List<Contact> list) {
    if (list.isEmpty) {
      final auto = (_c.self?.manualAddContacts ?? 0) & 1 == 0;
      return _empty(_query.isNotEmpty
          ? 'Nothing matches.'
          : auto
              ? 'Nodes the board hears but doesn\'t save show here.\n\nThe board saves new nodes by itself now '
                  '(Settings > Messages > Add new contacts automatically), so they only show here when its list is full.'
              : 'Nodes the board hears but doesn\'t save show here, while the app is connected.');
    }
    return ListView.builder(
      itemCount: list.length,
      itemBuilder: (context, i) {
        final c = list[i];
        final busy = _adding.contains(c.keyHex);
        return ListTile(
          leading: CircleAvatar(child: Icon(contactIcon(c))),
          title: Text(c.name, maxLines: 1, overflow: TextOverflow.ellipsis),
          subtitle: Text('${typeName(c)} · ${agoText(c.lastAdvert)}', maxLines: 1, overflow: TextOverflow.ellipsis),
          trailing: busy
              ? const SizedBox(width: 24, height: 24, child: CircularProgressIndicator(strokeWidth: 2))
              : FilledButton.tonal(onPressed: _s.lost ? null : () => _add(c), child: const Text('Add')),
        );
      },
    );
  }

  Widget _empty(String text) {
    final theme = Theme.of(context);
    return Center(
      child: Padding(
        padding: const EdgeInsets.all(32),
        child: Text(text,
            textAlign: TextAlign.center,
            style: theme.textTheme.bodyLarge?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
      ),
    );
  }
}

// One contact: what the board knows of it, and what can be done with it.
class ContactScreen extends StatefulWidget {
  final BoardSession session;
  final Contact contact;
  final bool fromMap; // (opened from the map: Position goes back to it)
  const ContactScreen({super.key, required this.session, required this.contact, this.fromMap = false});

  @override
  State<ContactScreen> createState() => _ContactScreenState();
}

class _ContactScreenState extends State<ContactScreen> {
  bool _busy = false;

  BoardSession get _s => widget.session;
  ChatsController get _c => _s.chats;

  // the contact as the board has it now (it changes as adverts and routes come in); null: removed
  Contact? get _now {
    for (final c in _c.store?.contacts ?? <Contact>[]) {
      if (c.keyHex == widget.contact.keyHex) return c;
    }
    return null;
  }

  void _say(String text) {
    if (mounted) ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text(text)));
  }

  Future<void> _run(Future<void> Function() action, {String? done}) async {
    setState(() => _busy = true);
    try {
      await action();
      if (done != null) _say(done);
    } catch (e) {
      _say('Couldn\'t do that: $e');
    } finally {
      if (mounted) setState(() => _busy = false);
    }
  }

  Future<void> _remove(Contact c) async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text('Remove ${c.name}?'),
        content: const Text('It comes off the board\'s contact list. The messages stay on this phone. '
            'If the board adds new contacts by itself, it comes back at its next advert.'),
        actions: [
          TextButton(onPressed: () => Navigator.pop(ctx, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(ctx, true), child: const Text('Remove')),
        ],
      ),
    );
    if (ok != true || !mounted) return;
    await _run(() => _c.removeContact(c));
    if (mounted && _now == null) Navigator.of(context).pop();
  }

  // A repeater's or room's: log in / out, its page or status, the saved password
  List<Widget> _remoteRows(BuildContext context, Contact c, bool gone) {
    final login = _s.remote.loggedIn[c.keyHex];
    final room = c.type == contactRoom;
    final on = !_s.lost && !gone && !_busy;
    return [
      if (login == null)
        ListTile(
          leading: const Icon(Icons.login),
          title: const Text('Log in'),
          subtitle: Text(room ? 'Then its chat opens with the posts since your last visit' : 'Status, telemetry, neighbors, commands'),
          enabled: on,
          onTap: () => openLogin(context, _s, c),
        )
      else ...[
        ListTile(
          leading: Icon(room ? Icons.insights_outlined : Icons.cell_tower),
          title: Text(room ? 'Status' : 'Status, telemetry, neighbors, commands'),
          subtitle: Text('Logged in as ${login.roleName}'),
          enabled: !gone,
          onTap: () => Navigator.of(context).push(MaterialPageRoute<void>(
            builder: (_) => room ? RoomStatusScreen(session: _s, contact: c) : RepeaterScreen(session: _s, contact: c),
          )),
        ),
        ListTile(
          leading: const Icon(Icons.logout),
          title: const Text('Log out'),
          enabled: on,
          onTap: () => _run(() => _s.remote.logout(c), done: 'Logged out'),
        ),
      ],
      FutureBuilder<String?>(
        future: RemoteController.savedPassword(c),
        builder: (context, snap) => snap.data == null
            ? const SizedBox.shrink()
            : ListTile(
                leading: const Icon(Icons.password),
                title: const Text('Forget saved password'),
                onTap: () async {
                  await RemoteController.forgetPassword(c);
                  setState(() {});
                  _say('Password forgotten');
                },
              ),
      ),
    ];
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([_s, _c, _s.remote]),
      builder: (context, _) {
        final c = _now ?? widget.contact;
        final gone = _now == null;
        final can = !_busy && !_s.lost && !gone;
        final theme = Theme.of(context);
        final hops = c.routeHops;
        Widget row(String k, String v) => ListTile(dense: true, title: Text(k), trailing: Text(v));
        return Scaffold(
          appBar: AppBar(title: Text(c.name, maxLines: 1, overflow: TextOverflow.ellipsis)),
          body: ListView(children: [
            LinkBanner(session: _s),
            if (gone && !_s.lost)
              const MaterialBanner(content: Text('No longer on the board\'s contact list.'), actions: [SizedBox()]),
            if (_busy) const LinearProgressIndicator(),
            ListTile(
              leading: CircleAvatar(child: Icon(contactIcon(c))),
              title: Text(c.name),
              subtitle: Text(typeName(c)),
            ),
            row('Last advert', agoText(c.lastAdvert)),
            row('Route', routeText(c)),
            if (hops.isNotEmpty)
              Padding(
                padding: const EdgeInsets.fromLTRB(16, 0, 16, 8),
                child: Text('Via ${hops.join(' › ')}',
                    style: theme.textTheme.bodySmall?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
              ),
            if (c.hasPosition)
              ListTile(
                dense: true,
                title: const Text('Position'),
                trailing: Row(mainAxisSize: MainAxisSize.min, spacing: 8, children: [
                  Text('Show on the map', style: TextStyle(color: theme.colorScheme.primary)),
                  Icon(Icons.map_outlined, size: 20, color: theme.colorScheme.primary),
                ]),
                onTap: () => widget.fromMap
                    ? Navigator.of(context).pop()
                    : Navigator.of(context)
                        .push(MaterialPageRoute<void>(builder: (_) => MapScreen(session: _s, at: c))),
              )
            else
              row('Position', 'Not shared'),
            row('Key', '${c.keyHex.substring(0, 12)}…'),
            const Divider(),
            if (c.canChat)
              ListTile(
                leading: const Icon(Icons.chat_bubble_outline),
                title: Text(c.type == contactRoom ? 'Open the room\'s chat' : 'Message'),
                onTap: gone
                    ? null
                    : () => Navigator.of(context).push(MaterialPageRoute<void>(
                          builder: (_) => ConversationScreen(session: _s, conversation: _c.conversationForContact(c)),
                        )),
              ),
            if (c.type == contactRepeater || c.type == contactRoom) ..._remoteRows(context, c, gone),
            SwitchListTile(
              secondary: const Icon(Icons.star_outline),
              title: const Text('Favorite'),
              subtitle: const Text('Listed first; the board never replaces it when its list is full'),
              value: c.favourite,
              onChanged: can ? (v) => _run(() => _c.setFavourite(c, v)) : null,
            ),
            ListTile(
              leading: const Icon(Icons.alt_route),
              title: const Text('Reset route'),
              subtitle: const Text('The next message goes to the whole mesh and finds a new one'),
              enabled: can && c.routeKnown,
              onTap: () => _run(() => _c.resetRoute(c), done: 'Route reset'),
            ),
            ListTile(
              leading: const Icon(Icons.cell_tower),
              title: const Text('Share with nearby nodes'),
              subtitle: const Text('Sends its advert once, to nodes in range (no repeaters)'),
              enabled: can,
              onTap: () => _run(() => _c.shareContact(c), done: 'Sent to nearby nodes'),
            ),
            ListTile(
              leading: const Icon(Icons.link),
              title: const Text('Copy contact link'),
              subtitle: const Text('A meshcore:// link other MeshCore apps can add it from'),
              enabled: can,
              onTap: () => _run(() async {
                await Clipboard.setData(ClipboardData(text: await _c.contactLink(c)));
              }, done: 'Link copied'),
            ),
            ListTile(
              leading: const Icon(Icons.key_outlined),
              title: const Text('Copy key'),
              onTap: () async {
                await Clipboard.setData(ClipboardData(text: c.keyHex));
                _say('Key copied');
              },
            ),
            ListTile(
              leading: Icon(Icons.delete_outline, color: can ? theme.colorScheme.error : null),
              title: Text('Remove from the board', style: can ? TextStyle(color: theme.colorScheme.error) : null),
              enabled: can,
              onTap: () => _remove(c),
            ),
          ]),
        );
      },
    );
  }
}
