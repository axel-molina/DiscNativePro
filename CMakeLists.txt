cmake_minimum_required(VERSION 3.22)

# P44 (Notion #20): piso de macOS en 13.3 (Ventura). Las dylibs de ONNX Runtime
# vendorizadas (wheel 1.27.0, libonnxruntime*.dylib) tienen minos 13.3 (medido
# con otool) y JUCE 8 baja hasta macOS 11, así que 13.3 es el piso real que
# viaja en el .app. Sin esto el target hereda el macOS de la máquina que
# compila (CI macos-latest) y el binario queda "requires macOS 26.0".
# FORCE: el valor queda cacheado tras el primer configure; sin FORCE la build
# existente seguiría pidiendo el valor viejo.
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING
        "Minimum macOS version (floor imposed by vendored ONNX dylibs)" FORCE)
endif()

project(DiscNativePro VERSION 1.7.0 LANGUAGES C CXX)

if(APPLE)
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(DISCNATIVEPRO_REQUIRE_STEM_MODELS "Require both verified stem models for official packages" OFF)
set(STEMS_MODEL "${CMAKE_CURRENT_SOURCE_DIR}/assets/models/htdemucs_fp32.onnx")
set(STEMS2_MODEL "${CMAKE_CURRENT_SOURCE_DIR}/assets/models/uvr_mdxnet_voc_ft_fp16.onnx")
if(DISCNATIVEPRO_REQUIRE_STEM_MODELS)
    set(STEMS_MODEL_SIZE 171373582)
    set(STEMS_MODEL_SHA256 "afaab4c0171c65f2d15f45db5dd528402862c8daeaf3ccec4a8c48f56a65328a")
    set(STEMS2_MODEL_SIZE 33400054)
    set(STEMS2_MODEL_SHA256 "ba78609ca94d5f8aabfd5b95e07840c99d91fb51a217d9599c5da815d90492c2")
    foreach(MODEL IN ITEMS STEMS_MODEL STEMS2_MODEL)
        if(NOT EXISTS "${${MODEL}}" OR IS_DIRECTORY "${${MODEL}}")
            message(FATAL_ERROR "Official packages require ${${MODEL}} before configuring")
        endif()
        file(SIZE "${${MODEL}}" MODEL_SIZE)
        file(SHA256 "${${MODEL}}" MODEL_SHA256)
        if(NOT MODEL_SIZE EQUAL "${${MODEL}_SIZE}" OR NOT MODEL_SHA256 STREQUAL "${${MODEL}_SHA256}")
            message(FATAL_ERROR "Invalid size or SHA256 for ${${MODEL}}")
        endif()
    endforeach()
endif()

# App version: CI passes -DAPP_VERSION from release tag (v1.2.0 -> 1.2.0).
# Local builds derive it from git describe (v1.0.0-3-gabc123 -> 1.0.0-3-gabc123),
# so the updater compares truthful versions instead of a generic -dev marker.
if(NOT DEFINED APP_VERSION OR "${APP_VERSION}" STREQUAL "")
    execute_process(COMMAND git describe --tags --dirty --always
                    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                    OUTPUT_VARIABLE GIT_DESCRIBE
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
    if(GIT_DESCRIBE STREQUAL "")
        set(APP_VERSION "${PROJECT_VERSION}")
    elseif(GIT_DESCRIBE MATCHES "^v[0-9]+(\\.[0-9]+){0,2}$")
        # Exactamente en un tag de release: el tag manda (CI también pasa
        # -DAPP_VERSION desde el tag v*).
        string(REGEX REPLACE "^v" "" APP_VERSION "${GIT_DESCRIBE}")
    else()
        # P70: entre tags (p. ej. v1.4.3-50-g...) o dirty, el describe sigue
        # reportando el tag anterior. Usar la versión del proyecto (1.6.1)
        # para que los builds locales anuncien el release en preparación.
        set(APP_VERSION "${PROJECT_VERSION}")
    endif()
endif()

string(REGEX MATCH "^[0-9]+(\\.[0-9]+){0,2}" APP_VERSION_NORMALIZED "${APP_VERSION}")
if(APP_VERSION_NORMALIZED STREQUAL "")
    set(APP_VERSION_NORMALIZED "${PROJECT_VERSION}")
endif()
set(APP_VERSION "${APP_VERSION_NORMALIZED}")
message(STATUS "DiscNativePro APP_VERSION: ${APP_VERSION}")

# Versión numérica para metadatos del bundle (CFBundleShortVersionString /
# VS_VERSION_INFO). git describe puede producir "1.3.0-1-g4dda9cb", que no es
# válido para el bundle, así que se recorta al prefijo X.Y.Z.
set(APP_BUNDLE_VERSION "${APP_VERSION}")
message(STATUS "DiscNativePro bundle version: ${APP_BUNDLE_VERSION}")

include(FetchContent)

# Fetch JUCE 8
message(STATUS "Fetching JUCE 8 framework...")
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# LAME MP3 encoder (vendorizado en third_party/lame) para el broadcast Icecast
add_subdirectory(third_party/lame)

juce_add_gui_app(DiscNativePro
    PRODUCT_NAME "DiscNativePro"
    COMPANY_NAME "DiscPro"
    BUNDLE_ID "com.discpro.discnativepro"
    VERSION "${APP_BUNDLE_VERSION}"
    NEEDS_CURL TRUE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
)

target_sources(DiscNativePro
    PRIVATE
        src/Main.cpp
        src/audio/DeckPlayer.h
        src/audio/DeckPlayer.cpp
        src/audio/DjMixer.h
        src/audio/DjMixer.cpp
        src/audio/BeatDetector.h
        src/audio/BeatDetector.cpp
        src/audio/BeatUtils.cpp
        src/audio/SilenceDetector.cpp
        src/audio/ReplayGain.cpp
        src/audio/TrackSection.h
        src/audio/SectionAnalyzer.h
        src/audio/SectionAnalyzer.cpp
        src/audio/DynamicBeatgrid.h
        src/audio/KeyDetector.h
        src/audio/KeyDetector.cpp
        src/audio/DeckFxChain.h
        src/audio/DeckFxChain.cpp
        src/audio/StretchAdapter.h
        src/audio/StretchAdapter.cpp
        src/audio/SamplerBank.h
        src/audio/SamplerBank.cpp
        src/audio/AudioEngine.h
        src/audio/AudioEngine.cpp
        src/audio/AudioRecorder.h
        src/audio/AudioRecorder.cpp
        src/audio/BroadcastService.h
        src/audio/BroadcastService.cpp
        src/audio/MicChannel.h
        src/audio/MicChannel.cpp
        src/audio/MasterLimiter.h
        src/audio/MasterLimiter.cpp
        src/audio/Mp3Exporter.h
        src/audio/Mp3Exporter.cpp
        src/services/FfmpegLocator.h
        src/services/FfmpegLocator.cpp
        src/services/SeratoImport.cpp
        src/audio/SampleTrackGenerator.h
        src/audio/SampleTrackGenerator.cpp
        src/midi/MidiManager.h
        src/midi/MidiManager.cpp
        src/midi/MidiMapping.h
        src/midi/MidiMapping.cpp
        src/midi/MidiControllerProfile.h
        src/midi/MidiControllerProfile.cpp
        src/services/YouTubeService.h
        src/services/YouTubeService.cpp
        src/services/YouTubeAudioDownloader.h
        src/services/YouTubeAudioDownloader.cpp
        src/services/MixxxPresetCatalog.h
        src/services/MixxxPresetCatalog.cpp
        src/services/MixxxMappingImporter.h
        src/services/MixxxMappingImporter.cpp
        src/services/VdjMappingImporter.h
        src/services/VdjMappingImporter.cpp
        src/services/ThumbnailCache.h
        src/services/ThumbnailCache.cpp
        src/services/AIService.h
        src/services/AIService.cpp
        src/services/SecretStore.h
        src/services/SecretStore.cpp
        src/services/LanguageManager.h
        src/services/LanguageManager.cpp
        src/services/WaveformTheme.h
        src/services/WaveformTheme.cpp
        src/services/UpdateService.h
        src/services/UpdateService.cpp
        src/services/InstallContext.h
        src/services/InstallContext.cpp
        src/services/UsbDriveScanner.h
        src/services/UsbDriveScanner.cpp
        src/services/LibraryCacheManager.h
        src/services/LibraryCacheManager.cpp
        src/services/PlaylistStore.h
        src/services/PlaylistStore.cpp
        src/services/StemSeparationService.h
        src/services/StemSeparationService.cpp
        src/services/OnnxStemEngine.cpp
        src/services/TwoStemEngine.h
        src/services/TwoStemEngine.cpp
        third_party/kissfft/kiss_fft.c
        third_party/kissfft/kiss_fftr.c
        src/services/AsyncFolderScanner.h
        src/services/AsyncFolderScanner.cpp
        src/services/SoundCloudService.h
        src/services/SoundCloudService.cpp
        src/services/QrCodeDjService.h
        src/services/QrCodeDjService.cpp
        src/ui/TopBarComponent.h
        src/ui/TopBarComponent.cpp
        src/ui/BpmFormat.h
        src/ui/DjKnob.h
        src/ui/VuMeter.h
        src/ui/JogWheel.h
        src/ui/JogWheel.cpp
        src/ui/OverviewWaveform.h
        src/ui/OverviewWaveform.cpp
        src/ui/MarqueeLabel.h
        src/ui/MarqueeLabel.cpp
        src/ui/VerticalWaveform.h
        src/ui/VerticalWaveform.cpp
        src/ui/ChannelStripComponent.h
        src/ui/ChannelStripComponent.cpp
        src/ui/CenterColumnComponent.h
        src/ui/CenterColumnComponent.cpp
        src/ui/ScrollingWaveform.h
        src/ui/ScrollingWaveform.cpp
        src/ui/SectionPanelComponent.h
        src/ui/SectionPanelComponent.cpp
        src/ui/DeckComponent.h
        src/ui/DeckComponent.cpp
        src/ui/GridEditorComponent.h
        src/ui/GridEditorComponent.cpp
        src/ui/YouTubeVideoComponent.h
        src/ui/YouTubeEmbedHtml.h
        src/ui/YouTubeEmbedHtml.cpp
        src/ui/MixerComponent.h
        src/ui/MixerComponent.cpp
        src/ui/LibraryComponent.h
        src/ui/LibraryComponent.cpp
        src/ui/LibrarySearchQuery.cpp
        src/ui/YouTubeLibraryView.h
        src/ui/YouTubeLibraryView.cpp
        src/ui/UsbLibraryView.h
        src/ui/UsbLibraryView.cpp
        src/ui/AIMatchView.h
        src/ui/AIMatchView.cpp
        src/ui/SoundCloudLibraryView.h
        src/ui/SoundCloudLibraryView.cpp
        src/ui/FolderTreeComponent.h
        src/ui/FolderTreeComponent.cpp
        src/ui/MidiModalComponent.h
        src/ui/MidiModalComponent.cpp
        src/ui/MidiMappingTableComponent.h
        src/ui/MidiMappingTableComponent.cpp
        src/ui/SettingsModalComponent.h
        src/ui/SettingsModalComponent.cpp
        src/ui/UiTypeScale.h
        src/ui/UiPalette.h
        src/ui/WelcomeModalComponent.h
        src/ui/WelcomeModalComponent.cpp
        src/ui/FxSlotComponent.h
        src/ui/FxSlotComponent.cpp
        src/ui/FxPanelComponent.h
        src/ui/FxPanelComponent.cpp
        src/ui/SamplerPanelComponent.h
        src/ui/SamplerPanelComponent.cpp
        src/ui/MainComponent.h
        src/ui/MainComponent.cpp
        src/ui/CoverArtGenerator.h
        src/ui/CoverArtGenerator.cpp
        src/ui/DjLookAndFeel.h
        src/ui/DjLookAndFeel.cpp
        src/ui/AppFonts.h
        src/ui/AppFonts.cpp
        src/ui/AppLookAndFeel.h
        src/ui/LucideIcons.h
        src/ui/LucideIcons.cpp
        src/ui/DjButton.h
        src/ui/QrCodeDjNotificationComponent.h
        src/ui/QrCodeDjNotificationComponent.cpp
        src/ui/QrCodeDjHistoryComponent.h
        src/ui/QrCodeDjHistoryComponent.cpp
)

# P37: tipografía unificada embebida en el binario (SIL OFL). Pesos estáticos:
# la selección de estilos de fuentes variables no es fiable entre backends.
juce_add_binary_data(DiscNativeProFonts
    SOURCES
        assets/fonts/Sora-Regular.ttf
        assets/fonts/Sora-Bold.ttf
        assets/fonts/JetBrainsMono-Regular.ttf
        assets/fonts/JetBrainsMono-Bold.ttf
)

target_include_directories(DiscNativePro
    PRIVATE
        src
        third_party/kissfft
)

# P26: kissfft es vendorizado (BSD) y compila dentro del target principal;
# sus warnings de conversión propios se silencian sin relajar el nivel
# estricto del resto del proyecto (mismo criterio que StretchAdapter).
set_source_files_properties(
    third_party/kissfft/kiss_fft.c
    third_party/kissfft/kiss_fftr.c
    PROPERTIES COMPILE_OPTIONS "-w"
)

target_compile_definitions(DiscNativePro
    PRIVATE
        DISCNATIVEPRO_VERSION="${APP_VERSION}"
        JUCE_USE_MP3AUDIOFORMAT=1
)

target_link_libraries(DiscNativePro
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
        mp3lame
        DiscNativeProFonts
)

# -----------------------------------------------------------------------------
# P23: ONNX Runtime (motor ML de stems, vendorizado en third_party/onnxruntime).
# La runtime se enlaza y el dylib/dll/so se copia al bundle/junto al exe en el
# post-build. Los modelos son opcionales solo en builds de desarrollo.
# -----------------------------------------------------------------------------
set(ORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime")

if(APPLE)
    target_include_directories(DiscNativePro PRIVATE "${ORT_ROOT}/macos/include")
    target_link_libraries(DiscNativePro PRIVATE "${ORT_ROOT}/macos/lib/libonnxruntime.dylib")
    set_target_properties(DiscNativePro PROPERTIES
        BUILD_RPATH "@executable_path/../Frameworks"
        INSTALL_RPATH "@executable_path/../Frameworks"
    )
    add_custom_command(TARGET DiscNativePro POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Frameworks"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ORT_ROOT}/macos/lib/libonnxruntime-wheel-1.27.0.dylib"
            "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Frameworks/libonnxruntime.1.dylib"
        COMMENT "Bundling ONNX Runtime into app Frameworks"
    )

    # P30: Sparkle 2 (vendorizado) para auto-update "instalar al reiniciar".
    # El framework ya trae install name @rpath/Sparkle... y BUILD_RPATH arriba
    # apunta a Contents/Frameworks, donde se copia en el POST_BUILD.
    set(SPARKLE_FW "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sparkle/Sparkle.framework")
    if (EXISTS "${SPARKLE_FW}")
        target_sources(DiscNativePro PRIVATE
            src/services/MacSparkleUpdater.h
            src/services/MacSparkleUpdater.mm
        )
        set_source_files_properties(src/services/MacSparkleUpdater.mm
            PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(DiscNativePro PRIVATE "${SPARKLE_FW}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            # cp -R preserva los symlinks de la raíz (Resources -> Versions/...);
            # cmake -E copy_directory los desreferencia y codesign rechaza el
            # framework ("bundle format is ambiguous").
            COMMAND ${CMAKE_COMMAND} -E rm -rf
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Frameworks/Sparkle.framework"
            COMMAND cp -R
                "${SPARKLE_FW}"
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Frameworks/"
            # El framework vendido trae com.apple.FinderInfo que codesign
            # rechaza ("resource fork... detritus not allowed").
            COMMAND xattr -cr
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Frameworks/Sparkle.framework"
            COMMENT "Bundling Sparkle.framework into app Frameworks"
        )
        # P30: sin SUPublicEDKey en el Info.plist, Sparkle rechaza los items
        # firmados del appcast. La clave pública se pasa con
        # -DSPARKLE_EDDSA_PUBLIC_KEY="<b64>" (generada con
        # third_party/sparkle/bin/generate_keys). Sin variable, no se inyecta.
        if (SPARKLE_EDDSA_PUBLIC_KEY)
            # plutil -replace es idempotente (PlistBuddy Add falla si ya existe).
            add_custom_command(TARGET DiscNativePro POST_BUILD
                COMMAND plutil
                    -replace SUPublicEDKey
                    -string "${SPARKLE_EDDSA_PUBLIC_KEY}"
                    "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Info.plist"
                COMMAND plutil
                    -replace SUEnableAutomaticChecks
                    -bool true
                    "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Info.plist"
                COMMENT "Injecting Sparkle SUPublicEDKey into Info.plist"
            )
        endif()
    endif()

    # P44 (Notion #20): declarar el piso en el Info.plist para que macOS
    # muestre «… requires macOS 13.3 o superior» en vez de fallar en silencio
    # en una Mac más vieja. plutil -replace es idempotente.
    add_custom_command(TARGET DiscNativePro POST_BUILD
        COMMAND plutil
            -replace LSMinimumSystemVersion
            -string "${CMAKE_OSX_DEPLOYMENT_TARGET}"
            "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Info.plist"
        COMMENT "Setting LSMinimumSystemVersion in Info.plist"
    )

    if (EXISTS "${STEMS_MODEL}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources/models"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${STEMS_MODEL}"
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources/models/"
            COMMENT "Bundling htdemucs model into app resources"
        )
    endif()
elseif(WIN32)
    target_include_directories(DiscNativePro PRIVATE "${ORT_ROOT}/windows/include")
    target_link_libraries(DiscNativePro PRIVATE "${ORT_ROOT}/windows/lib/onnxruntime.lib")
    add_custom_command(TARGET DiscNativePro POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ORT_ROOT}/windows/lib/onnxruntime.dll"
            "$<TARGET_FILE_DIR:DiscNativePro>/onnxruntime.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ORT_ROOT}/windows/lib/onnxruntime_providers_shared.dll"
            "$<TARGET_FILE_DIR:DiscNativePro>/onnxruntime_providers_shared.dll"
        COMMENT "Bundling ONNX Runtime next to executable"
    )
    if (EXISTS "${STEMS_MODEL}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:DiscNativePro>/models"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${STEMS_MODEL}"
                "$<TARGET_FILE_DIR:DiscNativePro>/models/htdemucs_fp32.onnx"
            COMMENT "Bundling htdemucs model next to executable"
        )
    endif()
elseif(UNIX AND NOT APPLE)
    target_include_directories(DiscNativePro PRIVATE "${ORT_ROOT}/linux/include")
    target_link_libraries(DiscNativePro PRIVATE "${ORT_ROOT}/linux/lib/libonnxruntime.so")
    set_target_properties(DiscNativePro PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN"
    )
    add_custom_command(TARGET DiscNativePro POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ORT_ROOT}/linux/lib/libonnxruntime.so.1.31.1"
            "$<TARGET_FILE_DIR:DiscNativePro>/"
        COMMENT "Bundling ONNX Runtime next to executable"
    )
    if (EXISTS "${STEMS_MODEL}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:DiscNativePro>/models"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${STEMS_MODEL}"
                "$<TARGET_FILE_DIR:DiscNativePro>/models/"
            COMMENT "Bundling htdemucs model next to executable"
        )
    endif()
endif()

# El modelo 2-stem se empaqueta junto al de 4 stems.
if(APPLE)
    if (EXISTS "${STEMS2_MODEL}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources/models"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${STEMS2_MODEL}"
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources/models/"
            COMMENT "Bundling 2-stem model into app resources"
        )
    endif()
elseif(WIN32)
    if (EXISTS "${STEMS2_MODEL}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:DiscNativePro>/models"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${STEMS2_MODEL}"
                "$<TARGET_FILE_DIR:DiscNativePro>/models/"
            COMMENT "Bundling 2-stem model next to executable"
        )
    endif()
elseif(UNIX AND NOT APPLE)
    if (EXISTS "${STEMS2_MODEL}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:DiscNativePro>/models"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${STEMS2_MODEL}"
                "$<TARGET_FILE_DIR:DiscNativePro>/models/"
            COMMENT "Bundling 2-stem model next to executable"
        )
    endif()
endif()

if(APPLE)
    target_sources(DiscNativePro
        PRIVATE
            src/ui/YouTubeVideoComponent.mm
    )
    target_compile_definitions(DiscNativePro
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )
    target_link_libraries(DiscNativePro
        PRIVATE
            "-framework WebKit"
            "-framework Cocoa"
            "-framework Security"
    )

    set(YT_DLP_CANDIDATE "$ENV{HOME}/Library/Application Support/DiscNativePro/bin/yt-dlp")
    if (EXISTS "${YT_DLP_CANDIDATE}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${YT_DLP_CANDIDATE}"
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources/yt-dlp"
            COMMENT "Bundling yt-dlp into app resources"
        )
    endif()

    # ffmpeg (transporte RTMP del broadcast). Igual que yt-dlp: se copia al bundle
    # si existe localmente; si no, la app lo descarga en runtime (FfmpegLocator).
    set(FFMPEG_CANDIDATE "$ENV{HOME}/Library/Application Support/DiscNativePro/bin/ffmpeg")
    if (EXISTS "${FFMPEG_CANDIDATE}")
        add_custom_command(TARGET DiscNativePro POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${FFMPEG_CANDIDATE}"
                "$<TARGET_BUNDLE_DIR:DiscNativePro>/Contents/Resources/ffmpeg"
            COMMENT "Bundling ffmpeg into app resources"
        )
    endif()
elseif(WIN32)
    # Descargar automáticamente el SDK oficial de Microsoft.Web.WebView2
    include(FetchContent)
    FetchContent_Declare(
        microsoft_webview2
        URL "https://globalcdn.nuget.org/packages/microsoft.web.webview2.1.0.1901.177.nupkg"
        DOWNLOAD_NAME "microsoft.web.webview2.zip"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(microsoft_webview2)

    target_sources(DiscNativePro
        PRIVATE
            src/ui/YouTubeVideoComponent_win.cpp
    )
    target_compile_definitions(DiscNativePro
        PRIVATE
            JUCE_WEB_BROWSER=1
            JUCE_USE_WIN_WEBVIEW2=1
            JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
            JUCE_USE_CURL=0
            # Fuerza el rasterizador GDI software (comportamiento JUCE 7) en vez
            # de Direct2D, que deja la ventana sin pintar en equipos con GPU
            # híbrida Intel+AMD. Reversible cuando JUCE estabilice D2D.
            JUCE_DIRECT2D=0
    )

    if(${CMAKE_SYSTEM_PROCESSOR} STREQUAL "arm64")
        set(WV2_ARCH "arm64")
    elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(WV2_ARCH "x86")
    else()
        set(WV2_ARCH "x64")
    endif()

    target_include_directories(DiscNativePro
        PRIVATE
            "${microsoft_webview2_SOURCE_DIR}/build/native/include"
    )

    target_link_libraries(DiscNativePro
        PRIVATE
            psapi
            mfplat
            mfreadwrite
            mfuuid
            advapi32
            "${microsoft_webview2_SOURCE_DIR}/build/native/${WV2_ARCH}/WebView2LoaderStatic.lib"
    )

    add_custom_command(TARGET DiscNativePro POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${microsoft_webview2_SOURCE_DIR}/runtimes/win-${WV2_ARCH}/native/WebView2Loader.dll"
            "$<TARGET_FILE_DIR:DiscNativePro>/WebView2Loader.dll"
    )
elseif(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
    pkg_search_module(WEBKIT REQUIRED IMPORTED_TARGET webkit2gtk-4.1 webkit2gtk-4.0)

    target_sources(DiscNativePro
        PRIVATE
            src/ui/YouTubeVideoComponent_linux.cpp
    )
    target_compile_definitions(DiscNativePro
        PRIVATE
            JUCE_WEB_BROWSER=1
            JUCE_USE_CURL=1
    )
    target_link_libraries(DiscNativePro
        PRIVATE
            PkgConfig::GTK3
            PkgConfig::WEBKIT
    )
endif()

# -----------------------------------------------------------------------------
# P27: empaquetado Linux (.deb) — binario, runtime ONNX, .desktop e icono.
# Ambos modelos van a /usr/share/DiscNativePro/models; ONNX a /usr/lib/DiscNativePro.
# -----------------------------------------------------------------------------
if(UNIX AND NOT APPLE)
    set_target_properties(DiscNativePro PROPERTIES
        INSTALL_RPATH "$ORIGIN:/usr/lib/DiscNativePro"
    )
    install(TARGETS DiscNativePro RUNTIME DESTINATION bin)
    foreach(MODEL IN ITEMS "${STEMS_MODEL}" "${STEMS2_MODEL}")
        if(EXISTS "${MODEL}")
            install(FILES "${MODEL}" DESTINATION share/DiscNativePro/models)
        endif()
    endforeach()
    if(EXISTS "${ORT_ROOT}/linux/lib/libonnxruntime.so.1.31.1")
        install(FILES "${ORT_ROOT}/linux/lib/libonnxruntime.so.1.31.1"
                RENAME "libonnxruntime.so.1"
                DESTINATION lib/DiscNativePro)
    endif()
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
            RENAME "discnativepro.png"
            DESTINATION share/icons/hicolor/256x256/apps)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/install/linux/discnativepro.desktop"
            DESTINATION share/applications)

    set(CPACK_GENERATOR "DEB")
    set(CPACK_PACKAGE_NAME "discnativepro")
    set(CPACK_PACKAGE_VENDOR "DiscNativePro")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Consola DJ nativa: doble deck, stems, FX sincronizados y MIDI")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Axel Molina <ivanmolina052@gmail.com>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libgtk-3-0, libwebkit2gtk-4.1-0 | libwebkit2gtk-4.0-37, libasound2, libjack-jackd2-0 | libjack0, libfreetype6, libcurl4, libx11-6, libxcomposite1, libxcursor1, libxext6, libxinerama1, libxrandr2, libxrender1, libglu1-mesa, libgl1")
    set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
    include(CPack)
endif()
