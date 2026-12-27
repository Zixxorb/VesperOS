plugins {
    id("com.android.application")
    // The Flutter Gradle Plugin must be applied after the Android and Kotlin Gradle plugins.
    id("dev.flutter.flutter-gradle-plugin")
}

// The app's own signing key, outside the repo (app/README.md, Signing): VESPER_APP_KEYSTORE and
// VESPER_APP_KEY_PASSWORD, or ~/.config/vesper/app-signing.p12 and .pass. Without it a release build
// is signed with this PC's debug key: for trying it only, it can't update a published Vesper.
val vesperKeystore = file(System.getenv("VESPER_APP_KEYSTORE") ?: "${System.getProperty("user.home")}/.config/vesper/app-signing.p12")
val vesperKeyPassword: String? = System.getenv("VESPER_APP_KEY_PASSWORD")
    ?: File(vesperKeystore.parentFile, "app-signing.pass").takeIf { it.canRead() }?.readText()?.trim()
val hasVesperKey = vesperKeystore.isFile && !vesperKeyPassword.isNullOrEmpty()

android {
    namespace = "io.github.zixxorb.vesper"
    // (37: androidx.core 1.19, pulled in by flutter_local_notifications, needs it; targetSdk unchanged)
    compileSdk = 37
    ndkVersion = flutter.ndkVersion

    compileOptions {
        // (flutter_local_notifications uses newer Java APIs: desugared for older Androids)
        isCoreLibraryDesugaringEnabled = true
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    defaultConfig {
        applicationId = "io.github.zixxorb.vesper"
        // You can update the following values to match your application needs.
        // For more information, see: https://flutter.dev/to/review-gradle-config.
        minSdk = flutter.minSdkVersion
        targetSdk = 36  // (at 37 a T-Deck over Wi-Fi needs ACCESS_LOCAL_NETWORK, declared and asked for)
        // Uses the version code from pubspec.yaml. When using split APKs, 1000 * ABI_VERSION
        // is added automatically by Flutter. (https://developer.android.com/studio/build/configure-apk-splits#configure-APK-versions)
        // You can force using the value of versionCode by specifying the `-P force-version-code-ignoring-abi=true`
        // flag during build.
        versionCode = flutter.versionCode
        versionName = flutter.versionName
    }

    signingConfigs {
        if (hasVesperKey) create("vesper") {
            storeFile = vesperKeystore
            storeType = "PKCS12"
            storePassword = vesperKeyPassword
            keyAlias = "vesper"
            keyPassword = vesperKeyPassword
        }
    }

    buildTypes {
        release {
            if (!hasVesperKey) logger.warn("Vesper's signing key isn't here: this release build is signed with the debug key.")
            signingConfig = signingConfigs.getByName(if (hasVesperKey) "vesper" else "debug")
        }
    }

    // (release lint crashes on JDK 17 reading webview_flutter_android's generated Kotlin: it calls
    // List.removeLast, a JDK 21 method. A tool bug, not the app's; flutter analyze and the tests
    // check the app's code.)
    lint {
        checkReleaseBuilds = false
    }
}

kotlin {
    compilerOptions {
        jvmTarget = org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17
    }
}

flutter {
    source = "../.."
}

dependencies {
    coreLibraryDesugaring("com.android.tools:desugar_jdk_libs:2.1.4")
}
