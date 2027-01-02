import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

val repoRoot = rootProject.projectDir.parentFile
val appVersionName: String = (System.getenv("GALENA_VERSION")?.takeIf { it.isNotBlank() }
    ?: "0.1.0").trim()
val appVersionCode: Int = (System.getenv("GALENA_FLASHER_VERSION_CODE")?.takeIf { it.isNotBlank() }
    ?: File(rootProject.projectDir, "VERSION-CODE").readText()).trim().toInt()

android {
    namespace = "com.billmongan.galena.flasher"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.billmongan.galena.flasher"
        minSdk = 26
        targetSdk = 34
        versionCode = appVersionCode
        versionName = appVersionName
    }

    // Release signing material lives outside the repository: GALENA_KEYSTORE_DIR when set,
    // else keystore/ at the repo root. Git ignores both files; never commit key material.
    val keyDir = System.getenv("GALENA_KEYSTORE_DIR")?.takeIf { it.isNotBlank() }?.let { File(it) }
        ?: File(repoRoot, "keystore")
    val signing = Properties().apply {
        val f = File(keyDir, "signing.properties")
        if (f.exists()) f.inputStream().use { load(it) }
    }
    val hasKey = File(keyDir, "galena-flasher.jks").exists() && signing.getProperty("storePassword") != null
    signingConfigs {
        create("release") {
            storeFile = File(keyDir, "galena-flasher.jks")
            storePassword = signing.getProperty("storePassword")
            keyAlias = signing.getProperty("keyAlias")
            keyPassword = signing.getProperty("keyPassword")
        }
    }
    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = if (hasKey) signingConfigs.getByName("release") else null
        }
    }
    if (!hasKey) {
        logger.warn("GALENA-FLASHER: no signing key in $keyDir: the release APK will be UNSIGNED")
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
    buildFeatures {
        compose = true
        buildConfig = true
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.09.00")
    implementation(composeBom)
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.2")
    implementation("androidx.core:core-ktx:1.13.1")
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.json:json:20240303")
}
