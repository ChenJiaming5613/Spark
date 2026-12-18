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
                arguments += "-DSPARK_HEADLESS=OFF"
                abiFilters += listOf("arm64-v8a")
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
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_sandbox"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_sandbox\"")
        }
        create("spark_s00_clear") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s00_clear"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s00_clear"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s00_clear\"")
        }
        create("spark_s01_triangle") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s01_triangle"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s01_triangle"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s01_triangle\"")
        }
        create("spark_s02_indexed_quad") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s02_indexed_quad"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s02_indexed_quad"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s02_indexed_quad\"")
        }
        create("spark_s03_textured_quad") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s03_textured_quad"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s03_textured_quad"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s03_textured_quad\"")
        }
        create("spark_s04_render_to_texture") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s04_render_to_texture"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s04_render_to_texture"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s04_render_to_texture\"")
        }
        create("spark_s05_depth_tested_cube") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s05_depth_tested_cube"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s05_depth_tested_cube"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s05_depth_tested_cube\"")
        }
        create("spark_s06_uniform_buffer") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s06_uniform_buffer"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s06_uniform_buffer"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s06_uniform_buffer\"")
        }
        create("spark_s07_scene") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s07_scene"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s07_scene"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s07_scene\"")
        }
        create("spark_s08_gltf_scene") {
            dimension = "sample"

            externalNativeBuild {
                cmake {
                    targets += "spark_s08_gltf_scene"
                    arguments += "-DSPARK_ANDROID_FLAVOR=spark_s08_gltf_scene"
                }
            }

            buildConfigField("String", "NATIVE_LIB_NAME", "\"spark_s08_gltf_scene\"")
        }
    }

    buildFeatures {
        buildConfig = true
    }

    sourceSets {
        getByName("main") {
            java.directories.add("../../third_party/SDL/android-project/app/src/main/java")
        }
        getByName("spark_s01_triangle") {
            assets.directories.add("build/generated/spark_s01_triangle_assets")
        }
        getByName("spark_s02_indexed_quad") {
            assets.directories.add("build/generated/spark_s02_indexed_quad_assets")
        }
        getByName("spark_s03_textured_quad") {
            assets.directories.add("build/generated/spark_s03_textured_quad_assets")
        }
        getByName("spark_s04_render_to_texture") {
            assets.directories.add("build/generated/spark_s04_render_to_texture_assets")
        }
        getByName("spark_s05_depth_tested_cube") {
            assets.directories.add("build/generated/spark_s05_depth_tested_cube_assets")
        }
        getByName("spark_s06_uniform_buffer") {
            assets.directories.add("build/generated/spark_s06_uniform_buffer_assets")
        }
        getByName("spark_s07_scene") {
            assets.directories.add("build/generated/spark_s07_scene_assets")
        }
        getByName("spark_s08_gltf_scene") {
            assets.directories.add("build/generated/spark_s08_gltf_scene_assets")
        }
    }
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s01_triangle") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s01_triangle$buildType")
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s02_indexed_quad") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s02_indexed_quad$buildType")
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s03_textured_quad") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s03_textured_quad$buildType")
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s04_render_to_texture") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s04_render_to_texture$buildType")
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s05_depth_tested_cube") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s05_depth_tested_cube$buildType")
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s06_uniform_buffer") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s06_uniform_buffer$buildType")
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s07_scene") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s07_scene$buildType")
}

tasks.matching { task ->
    task.name.startsWith("mergeSpark_s08_gltf_scene") && task.name.endsWith("Assets")
        && !task.name.contains("AndroidTest")
}.configureEach {
    val buildType = if (name.contains("Release")) "Release" else "Debug"
    dependsOn("externalNativeBuildSpark_s08_gltf_scene$buildType")
}

dependencies {
}
