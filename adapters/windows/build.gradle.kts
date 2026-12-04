plugins {
    kotlin("multiplatform") version "2.4.21"
}

kotlin {
    mingwX64 {
        binaries.sharedLib {
            baseName = "tagnotes"
        }
    }

    sourceSets {
        commonMain {
            kotlin.srcDir("../../core/src/commonMain/kotlin")
            dependencies {
                // This version supports Unicode file paths on Windows.
                implementation("com.squareup.okio:okio:3.18.2")
                implementation("org.jetbrains.kotlinx:kotlinx-serialization-json:1.11.0")
            }
        }
    }
}
