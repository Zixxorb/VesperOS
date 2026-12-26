package io.github.zixxorb.vesper

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.hardware.GeomagneticField
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.os.Build
import android.os.SystemClock
import android.provider.Settings
import android.view.WindowManager
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    // Android's notification settings for this app (Settings > Messages: after a refusal Android
    // won't show its prompt again, so the user turns them on there)
    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        MethodChannel(flutterEngine.dartExecutor.binaryMessenger, "vesper/system").setMethodCallHandler { call, result ->
            if (call.method == "openNotificationSettings") {
                val i = Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS)
                    .putExtra(Settings.EXTRA_APP_PACKAGE, packageName)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                startActivity(i)
                result.success(true)
            } else if (call.method == "keepScreenOn") {  // (a T-Deck updating over Wi-Fi: keep_alive.dart)
                val f = WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                if (call.arguments == true) window.addFlags(f) else window.clearFlags(f)
                result.success(true)
            } else {
                result.notImplemented()
            }
        }
        EventChannel(flutterEngine.dartExecutor.binaryMessenger, "vesper/facing").setStreamHandler(Facing(this))
    }
}

// Which way the phone faces, for the 3D map's compass (eye level where you are): the phone's own
// orientation (Android's rotation vector: compass, gyro and gravity together), ~30 readings a second,
// only while the app listens. Each reading: the rotation matrix (9), the screen's turn (0-3), the
// heading's own accuracy (radians, -1 unknown), the reading's accuracy (0-3) and the compass's
// difference from true north where you are (degrees east; worked out on the phone, nothing sent).
private class Facing(private val activity: Activity) : EventChannel.StreamHandler, SensorEventListener {
    private val sensors = activity.getSystemService(Context.SENSOR_SERVICE) as SensorManager
    private var sink: EventChannel.EventSink? = null
    private var declination = 0.0
    private var last = 0L
    private val r = FloatArray(9)

    override fun onListen(arguments: Any?, events: EventChannel.EventSink) {
        val s = sensors.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
        if (s == null) {
            events.error("none", "This phone has no compass", null)
            return
        }
        val a = arguments as? Map<*, *>
        val lat = (a?.get("lat") as? Number)?.toFloat()
        val lng = (a?.get("lng") as? Number)?.toFloat()
        declination = if (lat != null && lng != null) {
            GeomagneticField(lat, lng, 0f, System.currentTimeMillis()).declination.toDouble()
        } else 0.0
        sink = events
        last = 0L
        sensors.registerListener(this, s, SensorManager.SENSOR_DELAY_GAME)
    }

    override fun onCancel(arguments: Any?) {
        sensors.unregisterListener(this)
        sink = null
    }

    override fun onSensorChanged(e: SensorEvent) {
        val out = sink ?: return
        val now = SystemClock.uptimeMillis()
        if (now - last < 33) return
        last = now
        // (only the first four values make the rotation: some phones refuse more)
        SensorManager.getRotationMatrixFromVector(r, if (e.values.size > 4) e.values.copyOf(4) else e.values)
        val v = DoubleArray(13)
        for (i in 0 until 9) v[i] = r[i].toDouble()
        v[9] = rotation().toDouble()
        v[10] = if (e.values.size > 4) e.values[4].toDouble() else -1.0
        v[11] = e.accuracy.toDouble()
        v[12] = declination
        out.success(v)
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) {}

    @Suppress("DEPRECATION")
    private fun rotation(): Int =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) activity.display?.rotation ?: 0
        else activity.windowManager.defaultDisplay.rotation
}
