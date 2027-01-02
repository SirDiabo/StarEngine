add_custom_target(star_tests)
find_package(Threads REQUIRED)

set(STAR_SRC "${CMAKE_SOURCE_DIR}/src")

function(star_add_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBRARIES" ${ARGN})

    add_executable(${name} ${name}.cpp ${ARG_SOURCES})
    target_include_directories(${name} PRIVATE "${STAR_SRC}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_features(${name} PRIVATE cxx_std_17)

    if(ARG_LIBRARIES)
        target_link_libraries(${name} PRIVATE ${ARG_LIBRARIES})
    endif()

    if(MSVC)
        target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(${name} PRIVATE /utf-8)
    endif()

    if(STARENGINE_TEST_SANITIZE AND NOT MSVC)
        target_compile_options(${name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
        target_link_options(${name} PRIVATE -fsanitize=address,undefined)
    endif()

    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 300)
    add_dependencies(star_tests ${name})
endfunction()

star_add_test(test_crypto
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Core/PackageCipher.cpp")

star_add_test(test_baked_key
    SOURCES
        "${STAR_SRC}/Core/BakedKey.cpp")

star_add_test(test_cooked_text
    SOURCES
        "${STAR_SRC}/Core/CookedText.cpp")

star_add_test(test_cooked_model
    SOURCES
        "${STAR_SRC}/Core/CookedModel.cpp")

star_add_test(test_main_thread_queue
    SOURCES
        "${STAR_SRC}/Core/MainThreadQueue.cpp"
    LIBRARIES Threads::Threads)

star_add_test(test_wav_memory
    SOURCES
        "${STAR_SRC}/Runtime/Audio/WavFile.cpp"
    LIBRARIES Threads::Threads)

star_add_test(test_cooked_entry
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_package_cooker
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Core/PackageCooker.cpp"
        "${STAR_SRC}/Core/ObjMtlParser.cpp"
        "${STAR_SRC}/Core/PathSafety.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/CookedText.cpp"
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_cooked_file
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Core/CookedFile.cpp"
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/ContentPathResolver.cpp"
        "${STAR_SRC}/Core/CookedText.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_inflate
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Core/PackageCompression.cpp"
    LIBRARIES raylib)

star_add_test(test_starpak
    SOURCES
        "${STAR_SRC}/Core/StarPak.cpp")

star_add_test(test_paths_process
    SOURCES
        "${STAR_SRC}/Core/PathSafety.cpp"
        "${STAR_SRC}/Core/SafeProcess.cpp")

star_add_test(test_trust_cache
    SOURCES
        "${STAR_SRC}/Core/TrustStore.cpp"
        "${STAR_SRC}/Core/BuildCacheGuard.cpp"
        "${STAR_SRC}/Core/PathSafety.cpp")

star_add_test(test_culling
    LIBRARIES raylib)

star_add_test(test_rotation_math
    LIBRARIES raylib)

star_add_test(test_map_range)

star_add_test(test_text_editing)

star_add_test(test_module_thumbnail
    SOURCES
        "${STAR_SRC}/Core/ImageHeader.cpp"
        "${STAR_SRC}/Core/ModuleThumbnail.cpp")

star_add_test(test_conversion_temp
    SOURCES
        "${STAR_SRC}/Core/ConversionTemp.cpp")

star_add_test(test_module_catalog
    SOURCES
        "${STAR_SRC}/Core/ModuleVersion.cpp"
        "${STAR_SRC}/Core/ModuleCatalog.cpp"
        "${STAR_SRC}/Core/ModuleManifest.cpp"
        "${STAR_SRC}/Core/LayoutSerializer.cpp")

star_add_test(test_source_vendoring
    SOURCES
        "${STAR_SRC}/Core/SourceVendoring.cpp"
        "${STAR_SRC}/Core/ObjMtlParser.cpp"
        "${STAR_SRC}/Core/PathSafety.cpp")

star_add_test(test_engine_root
    SOURCES
        "${STAR_SRC}/Core/EngineRoot.cpp"
        "${STAR_SRC}/Core/ExecutablePath.cpp")

star_add_test(test_mesh_visibility)

star_add_test(test_asset_references
    SOURCES
        "${STAR_SRC}/Core/AssetReferences.cpp"
)

star_add_test(test_star_map
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Runtime/ComponentIds.cpp"
        "${STAR_SRC}/Runtime/StarMap.cpp"
        "${STAR_SRC}/Runtime/ComponentRegistry.cpp"
        "${STAR_SRC}/Runtime/Object.cpp"
        "${STAR_SRC}/Core/ObjectRefRegistry.cpp"
        "${STAR_SRC}/Core/CookedFile.cpp"
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/ContentPathResolver.cpp"
        "${STAR_SRC}/Core/CookedText.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_actor_overrides
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Runtime/ComponentIds.cpp"
        "${STAR_SRC}/Runtime/ActorOverrides.cpp"
        "${STAR_SRC}/Runtime/StarMap.cpp"
        "${STAR_SRC}/Runtime/ComponentRegistry.cpp"
        "${STAR_SRC}/Runtime/Object.cpp"
        "${STAR_SRC}/Core/ObjectRefRegistry.cpp"
        "${STAR_SRC}/Core/CookedFile.cpp"
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/ContentPathResolver.cpp"
        "${STAR_SRC}/Core/CookedText.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_component_ids
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Runtime/ComponentIds.cpp"
        "${STAR_SRC}/Runtime/ComponentTree.cpp"
        "${STAR_SRC}/Runtime/ActorAsset.cpp"
        "${STAR_SRC}/Runtime/ComponentRegistry.cpp"
        "${STAR_SRC}/Runtime/Object.cpp"
        "${STAR_SRC}/Core/ObjectRefRegistry.cpp"
        "${STAR_SRC}/Core/ProgrammingInterfaceRegistry.cpp"
        "${STAR_SRC}/Core/SectionFileIO.cpp"
        "${STAR_SRC}/Core/CookedFile.cpp"
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/ContentPathResolver.cpp"
        "${STAR_SRC}/Core/CookedText.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_actor_class_cache
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Runtime/ActorClassCache.cpp"
        "${STAR_SRC}/Runtime/EngineClasses.cpp"
        "${STAR_SRC}/Core/PathSafety.cpp"
        "${STAR_SRC}/Core/ObjectKindRegistry.cpp"
        "${STAR_SRC}/Core/ClassSignature.cpp"
        "${STAR_SRC}/Runtime/ComponentIds.cpp"
        "${STAR_SRC}/Runtime/ComponentTree.cpp"
        "${STAR_SRC}/Runtime/ActorOverrides.cpp"
        "${STAR_SRC}/Runtime/ActorAsset.cpp"
        "${STAR_SRC}/Runtime/ComponentRegistry.cpp"
        "${STAR_SRC}/Runtime/Object.cpp"
        "${STAR_SRC}/Core/ObjectRefRegistry.cpp"
        "${STAR_SRC}/Core/ProgrammingInterfaceRegistry.cpp"
        "${STAR_SRC}/Core/SectionFileIO.cpp"
        "${STAR_SRC}/Core/CookedFile.cpp"
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/ContentPathResolver.cpp"
        "${STAR_SRC}/Core/CookedText.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_save_keys)

star_add_test(test_component_refs)

star_add_test(test_asset_save_path
    SOURCES
        "${STAR_SRC}/Core/PathSafety.cpp")

star_add_test(test_exposed_values
    SOURCES
        TestModuleStub.cpp
        "${STAR_SRC}/Runtime/ActorOverrides.cpp"
        "${STAR_SRC}/Runtime/StarMap.cpp"
        "${STAR_SRC}/Runtime/ComponentIds.cpp"
        "${STAR_SRC}/Runtime/ComponentRegistry.cpp"
        "${STAR_SRC}/Runtime/Object.cpp"
        "${STAR_SRC}/Core/ObjectRefRegistry.cpp"
        "${STAR_SRC}/Core/CookedFile.cpp"
        "${STAR_SRC}/Core/CookedEntry.cpp"
        "${STAR_SRC}/Core/ContentPathResolver.cpp"
        "${STAR_SRC}/Core/CookedText.cpp"
        "${STAR_SRC}/Core/StarPak.cpp"
        "${STAR_SRC}/Core/PackageCipher.cpp"
        "${STAR_SRC}/Core/PackageCompression.cpp"
        "${STAR_SRC}/Core/Profiler.cpp"
    LIBRARIES raylib)

star_add_test(test_spawn_manifest
    SOURCES
        "${STAR_SRC}/Core/SpawnManifest.cpp")

star_add_test(test_attachment_math
    LIBRARIES raylib)

star_add_test(test_package_bundle
    SOURCES
        "${STAR_SRC}/Core/PackageBundle.cpp"
        "${STAR_SRC}/Core/EngineRoot.cpp"
        "${STAR_SRC}/Core/ExecutablePath.cpp"
        "${STAR_SRC}/Core/IconBuilder.cpp"
    LIBRARIES raylib)

star_add_test(test_panel_cache)

star_add_test(test_movement_buffer
    SOURCES
        "${STAR_SRC}/Runtime/Networking/MovementBuffer.cpp")

star_add_test(test_script_api
    SOURCES
        "${STAR_SRC}/Core/ScriptApi.cpp"
        "${STAR_SRC}/Core/ObjectRefRegistry.cpp"
        "${STAR_SRC}/Runtime/Object.cpp")

star_add_test(test_starscript_module_builtins
    SOURCES
        "${STAR_SRC}/Modules/Starscript/StarscriptModuleBuiltins.cpp")

star_add_test(test_module_settings
    SOURCES
        "${STAR_SRC}/Core/ModuleSettings.cpp"
        "${STAR_SRC}/Core/LayoutSerializer.cpp")

star_add_test(test_class_signature
    SOURCES
        "${STAR_SRC}/Core/ClassSignature.cpp")

star_add_test(test_game_version
    SOURCES
        "${STAR_SRC}/Core/GameVersion.cpp")

star_add_test(test_packaged_game_config
    SOURCES
        "${STAR_SRC}/Runtime/PackagedGameConfig.cpp")

star_add_test(test_module_settings_pages
    SOURCES
        "${STAR_SRC}/Core/ModuleSettingsPages.cpp"
        "${STAR_SRC}/Core/ModuleSettings.cpp"
        "${STAR_SRC}/Core/LayoutSerializer.cpp")

star_add_test(test_overlay_placement
    LIBRARIES raylib)

star_add_test(test_input_keys
    SOURCES
        "${STAR_SRC}/Core/InputKeyNames.cpp"
    LIBRARIES raylib)

star_add_test(test_log_file
    SOURCES
        "${STAR_SRC}/Editor/LogFile.cpp"
        "${STAR_SRC}/Core/PathSafety.cpp")

star_add_test(test_module_uninstall
    SOURCES
        "${STAR_SRC}/Core/ModuleUninstall.cpp"
        "${STAR_SRC}/Core/PathSafety.cpp"
        "${STAR_SRC}/Core/CMakeBuild.cpp")
