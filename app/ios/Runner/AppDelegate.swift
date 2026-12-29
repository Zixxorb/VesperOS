import CoreMotion
import Flutter
import UIKit
import UserNotifications
import flutter_foreground_task

@main
@objc class AppDelegate: FlutterAppDelegate, FlutterImplicitEngineDelegate {
  private let facing = FacingStream()

  override func application(
    _ application: UIApplication,
    didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?
  ) -> Bool {
    // A message's notification while the app is open, and a tap on one (flutter_local_notifications)
    UNUserNotificationCenter.current().delegate = self as? UNUserNotificationCenterDelegate
    // flutter_foreground_task is only used on Android, but it registers a background task here as well, and
    // iOS ends an app that does that after its launch, which is when the plugins now start. Done here, in time,
    // the plugin doesn't try again. The task never runs: Info.plist has no "fetch" background mode.
    SwiftFlutterForegroundTaskPlugin.registerAppRefreshForBackgroundLaunch()
    return super.application(application, didFinishLaunchingWithOptions: launchOptions)
  }

  func didInitializeImplicitFlutterEngine(_ engineBridge: FlutterImplicitEngineBridge) {
    GeneratedPluginRegistrant.register(with: engineBridge.pluginRegistry)
    let messenger = engineBridge.applicationRegistrar.messenger()
    FlutterMethodChannel(name: "vesper/system", binaryMessenger: messenger)
      .setMethodCallHandler { call, result in AppDelegate.system(call, result) }
    FlutterEventChannel(name: "vesper/facing", binaryMessenger: messenger).setStreamHandler(facing)
  }

  private static func system(_ call: FlutterMethodCall, _ result: @escaping FlutterResult) {
    switch call.method {
    case "openNotificationSettings":  // (notifications.dart: iOS asks only once)
      var page = UIApplication.openSettingsURLString
      if #available(iOS 16.0, *) { page = UIApplication.openNotificationSettingsURLString }
      guard let url = URL(string: page) else { return result(false) }
      UIApplication.shared.open(url, options: [:]) { result($0) }
    case "keepScreenOn":  // (a board being read or updated over Wi-Fi: keep_alive.dart)
      UIApplication.shared.isIdleTimerDisabled = (call.arguments as? Bool) ?? false
      result(true)
    case "keepOutOfBackups":  // (a folder and all in it: platform.dart)
      guard let path = call.arguments as? String else {
        return result(FlutterError(code: "path", message: "No folder given", details: nil))
      }
      var url = URL(fileURLWithPath: path, isDirectory: true)
      var values = URLResourceValues()
      values.isExcludedFromBackup = true
      do {
        try url.setResourceValues(values)
        result(true)
      } catch {
        result(FlutterError(code: "backup", message: "Couldn't keep it out of backups", details: nil))
      }
    default:
      result(FlutterMethodNotImplemented)
    }
  }
}

// Which way the phone faces, for the 3D map's compass (lib/map/compass.dart): the same 13 numbers as
// Android's (MainActivity.kt), about 30 times a second, only while the app listens. Nothing is sent.
class FacingStream: NSObject, FlutterStreamHandler {
  private let motion = CMMotionManager()
  private var columns = true  // (how the rotation is laid out: Facing.columnsFit)

  func onListen(withArguments arguments: Any?, eventSink events: @escaping FlutterEventSink) -> FlutterError? {
    let frames = CMMotionManager.availableAttitudeReferenceFrames()
    // (true north needs your position, which the Map has when it gives one)
    let hasPlace = (arguments as? [String: Any])?["lat"] is NSNumber
    let frame: CMAttitudeReferenceFrame
    if hasPlace && frames.contains(.xTrueNorthZVertical) {
      frame = .xTrueNorthZVertical
    } else if frames.contains(.xMagneticNorthZVertical) {
      frame = .xMagneticNorthZVertical
    } else {
      return FlutterError(code: "none", message: "This device has no compass", details: nil)
    }
    motion.deviceMotionUpdateInterval = 1.0 / 30
    motion.startDeviceMotionUpdates(using: frame, to: .main) { [weak self] m, _ in
      guard let self, let m else { return }  // (an error: not ready yet, readings follow)
      let r = m.attitude.rotationMatrix
      if let fit = Facing.columnsFit(r, m.gravity) { self.columns = fit }
      events(
        Facing.reading(
          r, m.gravity, columns: self.columns, turn: FacingStream.turn(),
          status: Int(m.magneticField.accuracy.rawValue) + 1))
    }
    return nil
  }

  func onCancel(withArguments arguments: Any?) -> FlutterError? {
    motion.stopDeviceMotionUpdates()
    return nil
  }

  // The screen's turn as Android counts it: 1 with the device's right side at the top, 3 its left
  private static func turn() -> Int {
    let scene = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first
    switch scene?.interfaceOrientation {
    case .landscapeRight: return 1
    case .portraitUpsideDown: return 2
    case .landscapeLeft: return 3
    default: return 0
    }
  }
}

enum Facing {
  // iOS measures from north, west and up; Android's readings are the phone's three axes in east, north and up:
  // [0-2] how far each points east, [3-5] north, [6-8] up. Then the screen's turn, the heading's own accuracy
  // (-1: iOS gives none), how sure the compass is (0 to 3) and the difference from true north (0: iOS has
  // put it right already).
  static func reading(_ r: CMRotationMatrix, _ g: CMAcceleration, columns: Bool, turn: Int, status: Int) -> [Double] {
    // (in plain steps: Swift gives up on long mixed sums)
    let north: [Double] = columns ? [r.m11, r.m21, r.m31] : [r.m11, r.m12, r.m13]
    let west: [Double] = columns ? [r.m12, r.m22, r.m32] : [r.m21, r.m22, r.m23]
    var v: [Double] = [-west[0], -west[1], -west[2]]
    v.append(contentsOf: north)
    let up: [Double] = [-g.x, -g.y, -g.z]
    v.append(contentsOf: up)
    let rest: [Double] = [Double(turn), -1, Double(status), 0]
    v.append(contentsOf: rest)
    return v
  }

  // Apple doesn't say plainly whether the world's axes are the matrix's columns or its rows. Up is known for
  // certain (against gravity), so whichever of the two gives it is right. Nil: too alike to tell (lying flat).
  static func columnsFit(_ r: CMRotationMatrix, _ g: CMAcceleration) -> Bool? {
    func off(_ x: Double, _ y: Double, _ z: Double) -> Double { abs(x + g.x) + abs(y + g.y) + abs(z + g.z) }
    let c = off(r.m13, r.m23, r.m33)
    let w = off(r.m31, r.m32, r.m33)
    return abs(c - w) < 0.3 ? nil : c < w
  }
}
