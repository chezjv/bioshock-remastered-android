plugins { id("com.android.application") }

android {
    namespace = "ch.plum.bioshockremastered"
    compileSdk = 35
    ndkVersion = "27.3.13750724"
    buildToolsVersion = "35.0.0"
    defaultConfig {
        applicationId = "ch.plum.bioshockremastered"
        minSdk = 29
        targetSdk = 35
        versionCode = 2
        versionName = "0.1.1"
        ndk { abiFilters += "arm64-v8a" }
    }
    // libbioshockremastered.so (clean-room runtime + Lazy JIT or local self-built AOT bundle)
    // is built via ./build.sh and never committed.
    // DD-Turnip-Emu is downloaded on-demand in the launcher (never bundled in jniLibs/).
    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }
    buildTypes {
        getByName("debug") { isDebuggable = true }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
