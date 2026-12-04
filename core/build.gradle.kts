plugins {
    kotlin("multiplatform") version "2.4.21"
    `maven-publish`
}

group = "io.github.nullhater"
version = "0.1.0-SNAPSHOT"

kotlin {
    macosArm64 {
        binaries.framework {
            baseName = rootProject.name
            isStatic = true
        }
    }

    mingwX64 {
        binaries.sharedLib {
            baseName = rootProject.name
        }
    }

    sourceSets {
        commonMain.dependencies {
            implementation("com.squareup.okio:okio:3.18.2")
            implementation("org.jetbrains.kotlinx:kotlinx-serialization-json:1.11.0")
        }

        commonTest.dependencies {
            implementation(kotlin("test"))
        }
    }
}

publishing {
    publications.withType<MavenPublication>().configureEach {
        artifactId = when (name) {
            "kotlinMultiplatform" -> rootProject.name
            else -> "${rootProject.name}-${name.lowercase()}"
        }
    }
}
