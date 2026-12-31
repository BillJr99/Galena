plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

val appVersionName: String = (System.getenv("GALENA_VERSION")?.takeIf { it.isNotBlank() }
    ?: "0.1.0").trim()
val appVersionCode: Int = (System.getenv("GALENA_COMPANION_VERSION_CODE")?.takeIf { it.isNotBlank() }
    ?: File(rootProject.projectDir, "VERSION-CODE").readText()).trim().toInt()

android {
    namespace = "com.billmongan.galena.companion"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.billmongan.galena.companion"
        minSdk = 26
        targetSdk = 34
        versionCode = appVersionCode
        versionName = appVersionName
    }

    // The companion never flashes, so it carries no signing material. Release builds are
    // unsigned; a release lane that signs and publishes the APK adds its own keystore.
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
    testOptions.unitTests {
        isIncludeAndroidResources = true
        all {
            it.testLogging.exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL
            // Robolectric fetches its android-all jar itself, past the Gradle repositories above, so point it
            // at the same Maven Central mirror or Central's 429 stops the test run.
            it.systemProperty(
                "robolectric.dependency.repo.url",
                "https://maven-central.storage-download.googleapis.com/maven2",
            )
        }
    }
    buildFeatures {
        compose = true
        buildConfig = true
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.09.00")
    implementation(composeBom)
    testImplementation(composeBom)
    testImplementation("androidx.compose.ui:ui-test-junit4")
    debugImplementation("androidx.compose.ui:ui-test-manifest")
    testImplementation("androidx.test.ext:junit:1.2.1")
    testImplementation("org.robolectric:robolectric:4.13")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.2")
    implementation("androidx.core:core-ktx:1.13.1")
    testImplementation("junit:junit:4.13.2")
    // The channel rules run on org.json on a phone; local unit tests use the real parser rather than the mockable
    // android.jar stubs, so the frozen vectors are parsed by the same code either way.
    testImplementation("org.json:json:20240303")
}
