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
            version = "3.22.1"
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
    }

    buildFeatures {
        buildConfig = true
    }

    sourceSets {
        getByName("main") {
            java.directories.add("../../third_party/SDL/android-project/app/src/main/java")
        }
    }
}

dependencies {
}