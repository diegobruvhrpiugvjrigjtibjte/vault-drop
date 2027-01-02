import java.util.Properties

plugins {
    id("com.android.application")
}

// The key that signs the releases lives outside the repository: its path is in VAULT_KEYSTORE_PROPS, otherwise
// ~/.config/vault-drop/keystore.properties (storeFile, storePassword, keyAlias, keyPassword). Without it the package stays unsigned.
val releaseProps = Properties().apply {
    val f = file(System.getenv("VAULT_KEYSTORE_PROPS") ?: "${System.getProperty("user.home")}/.config/vault-drop/keystore.properties")
    if (f.isFile) f.inputStream().use { load(it) }
}
// the folder made by core/deps.sh, and the machines to build for
val deps = (findProperty("deps") ?: rootProject.file("../work/libs").path).toString()
val abis = (findProperty("abis") ?: "arm64-v8a,armeabi-v7a,x86_64").toString().split(",")

android {
    namespace = "com.vaultsemplice.drop"
    compileSdk = 36
    ndkVersion = "27.1.12297006"

    defaultConfig {
        applicationId = "com.vaultsemplice.drop"
        minSdk = 30
        targetSdk = 36
        versionCode = 2
        versionName = "1.1.0"
        ndk { abiFilters += abis }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DDEPS=$deps", "-DVERSION_NAME=1.1.0", "-DCORE_TESTS=OFF", "-DANDROID_STL=c++_static", "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON")
                targets += "drop"
            }
        }
    }

    externalNativeBuild { cmake { path = file("src/main/cpp/CMakeLists.txt"); version = "3.22.1" } }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    signingConfigs {
        if (releaseProps.getProperty("storeFile") != null) {
            create("release") {
                storeFile = file(releaseProps.getProperty("storeFile"))
                storePassword = releaseProps.getProperty("storePassword")
                keyAlias = releaseProps.getProperty("keyAlias")
                keyPassword = releaseProps.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        debug { applicationIdSuffix = ".test" }
        release { signingConfig = signingConfigs.findByName("release") }
    }

    dependenciesInfo {
        includeInApk = false
        includeInBundle = false
    }

    lint {
        checkReleaseBuilds = false
        disable += listOf("SetTextI18n", "ClickableViewAccessibility")
    }
}
