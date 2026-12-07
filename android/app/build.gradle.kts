plugins {
    alias(libs.plugins.android.application)
}

android {
    namespace = "com.jiamingchen.spark"
    compileSdk {
        version = release(37)
    }

    defaultConfig {
        applicationId = "com.jiamingchen.spark"
        minSdk = 31
        targetSdk = 37
        versionCode = 1
        versionName = "1.0"

        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++20"
            }
        }
    }

    buildTypes {
        release {
            optimization {
                enable = true
                packageScope = setOf("androidx.**", "kotlin.**", "kotlinx.**")
            }
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = "3.31.6"
        }
    }

    flavorDimensions += "sample"

    productFlavors {
        create("spark_sandbox") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_sandbox"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_sandbox\"")
        }
        create("spark_clear") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_clear"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_clear\"")
        }
        create("spark_triangle") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_triangle"
                    // Optional offline override: -PshaderMakeSlangPath=<path-to-slangc>
                    if (project.hasProperty("shaderMakeSlangPath")) {
                        arguments += "-DSHADERMAKE_FIND_SLANG=OFF"
                        arguments += "-DSHADERMAKE_SLANG_PATH=${project.property("shaderMakeSlangPath")}"
                    }
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_triangle\"")
        }
    }

    buildFeatures {
        buildConfig = true
    }

    sourceSets {
        getByName("main") {
            java.directories.add("../../third_party/SDL/android-project/app/src/main/java")
        }
        getByName("spark_triangle") {
            assets.directories.add("build/generated/spark_triangle_assets")
        }
    }
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_triangle") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_triangle$buildType")
}

dependencies {
}