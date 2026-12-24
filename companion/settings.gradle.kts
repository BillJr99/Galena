pluginManagement {
    repositories {
        google()
        maven("https://maven-central.storage-download.googleapis.com/maven2") // Google's copy of Maven Central, which answers when Central says 429
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        maven("https://maven-central.storage-download.googleapis.com/maven2") // Google's copy of Maven Central, which answers when Central says 429
        mavenCentral()
    }
}
rootProject.name = "GalenaCompanion"
include(":app")
