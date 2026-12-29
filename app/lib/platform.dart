// What differs on an iPhone or iPad, and where the files that must never leave the device go.

import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart' show MethodChannel;
import 'package:path_provider/path_provider.dart';

// (defaultTargetPlatform, not Platform: tests can set it)
bool get onIos => defaultTargetPlatform == TargetPlatform.iOS;

// The folder for what's kept out of the phone's own backups: remembered node passwords, what was
// read from a board over Wi-Fi (its backups hold channel keys) and the saved map areas.
// Android: the app's own folder, those left out by name (android/app/src/main/res/xml). iOS has no
// such list, only a mark on a file or folder, and a file written anew loses it: so there they
// share a folder of their own, and the folder is marked. Throws if it can't be: then nothing is
// written there.
Future<Directory> privateStorage() async {
  final base = await getApplicationSupportDirectory();
  if (!onIos) return base;
  final d = Directory('${base.path}/private');
  await d.create(recursive: true);
  await const MethodChannel('vesper/system').invokeMethod<void>('keepOutOfBackups', d.path);
  return d;
}
