cmake_minimum_required(VERSION 3.27)
project(KatsodiNative VERSION 0.1.0 LANGUAGES CXX)

# Katsodi's own desktop client: C++20, Qt Quick/QML. Nothing here renders
# website pages; data comes from the versioned native API of the server.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# development: API origin from KATSODI_API_ORIGIN (loopback only), default
#              http://127.0.0.1:8787, separate settings and credentials.
# production:  the fixed origin below; nothing at runtime can change it.
set(KATSODI_CHANNEL "development" CACHE STRING "development or production")
set_property(CACHE KATSODI_CHANNEL PROPERTY STRINGS development production)
set(KATSODI_PRODUCTION_ORIGIN "https://katsodi.watch")

find_package(Qt6 6.11 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Sql Multimedia ShaderTools Test)

# Voice: the official LiveKit C++ SDK, prebuilt (tools/install-livekit.py).
# Without it the client still builds and shows voice as unavailable.
find_package(LiveKit 1.13 CONFIG QUIET PATHS "$ENV{KATSODI_LIVEKIT_DIR}" NO_DEFAULT_PATH)
# The SDK ships a Release DLL only and passes std::string across its API, so
# the client links against the release C runtime (Debug is refused).
set(CMAKE_MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release)
if(LiveKit_FOUND AND CMAKE_BUILD_TYPE STREQUAL "Debug")
  message(FATAL_ERROR "With LiveKit use RelWithDebInfo or Release (the SDK uses the release CRT).")
endif()
message(STATUS "LiveKit voice: ${LiveKit_FOUND}")
qt_standard_project_setup(REQUIRES 6.11)

execute_process(
  COMMAND git rev-parse --short HEAD
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  OUTPUT_VARIABLE KATSODI_REVISION
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET)
if(NOT KATSODI_REVISION)
  set(KATSODI_REVISION "unknown")
endif()
configure_file(src/app/BuildConfig.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/BuildConfig.h @ONLY)

# First-party warnings only; third-party targets keep their own flags.
function(katsodi_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

# --- Core: domain, infrastructure and presentation models (no QML) -------
qt_add_library(katsodi_core STATIC
  src/domain/Text.h src/domain/Text.cpp
  src/domain/Records.h src/domain/Records.cpp
  src/domain/Annotations.h src/domain/Annotations.cpp
  src/domain/DeepLink.h src/domain/DeepLink.cpp
  src/infrastructure/api/ApiClient.h src/infrastructure/api/ApiClient.cpp
  src/infrastructure/credentials/CredentialStore.h src/infrastructure/credentials/CredentialStore.cpp
  src/application/Session.h src/application/Session.cpp
  src/presentation/Preferences.h src/presentation/Preferences.cpp
  src/presentation/ThemeController.h src/presentation/ThemeController.cpp
  src/presentation/Strings.h src/presentation/Strings.cpp
  src/presentation/FandomModel.h src/presentation/FandomModel.cpp
  src/presentation/RoomListModel.h src/presentation/RoomListModel.cpp
  src/presentation/ChatModel.h src/presentation/ChatModel.cpp
  src/presentation/RoomController.h src/presentation/RoomController.cpp
  src/presentation/VoiceController.h src/presentation/VoiceController.cpp
  src/presentation/SearchModel.h src/presentation/SearchModel.cpp
  src/presentation/PlayerController.h src/presentation/PlayerController.cpp
  src/infrastructure/storage/LocalLibrary.h src/infrastructure/storage/LocalLibrary.cpp
  src/media/VoiceEngine.h
  src/media/ScreenEngine.h
  src/presentation/ScreenController.h src/presentation/ScreenController.cpp
  src/presentation/BrowserController.h src/presentation/BrowserController.cpp
  src/presentation/PeopleController.h src/presentation/PeopleController.cpp
  src/presentation/MusicController.h src/presentation/MusicController.cpp
  src/presentation/MusicPlayerController.h src/presentation/MusicPlayerController.cpp
  src/presentation/DiscordPresence.h src/presentation/DiscordPresence.cpp
  src/presentation/Updater.h src/presentation/Updater.cpp
  src/platform/ShareSources.h src/platform/ShareSources.cpp
  src/platform/ProcessAudio.h src/platform/ProcessAudio.cpp
  src/media/ShareAudioPlayer.h src/media/ShareAudioPlayer.cpp
)
if(LiveKit_FOUND)
  target_sources(katsodi_core PRIVATE
    src/media/livekit/LiveKitSdk.h src/media/livekit/LiveKitSdk.cpp
    src/media/livekit/LiveKitVoiceEngine.h src/media/livekit/LiveKitVoiceEngine.cpp
    src/media/livekit/LiveKitScreenEngine.h src/media/livekit/LiveKitScreenEngine.cpp)
  target_link_libraries(katsodi_core PUBLIC LiveKit::livekit)
  target_compile_definitions(katsodi_core PUBLIC KATSODI_WITH_LIVEKIT=1)
endif()
# The Discord application whose Rich Presence the app sets: Katsodi's own
# (an application id is public: every client sends it). The environment
# variable of the same name replaces it at configure time and, for
# development, again when the app starts; a value that is not digits
# turns the activity off in that build.
set(KATSODI_DISCORD_DEFAULT_ID "1573116517133058139")
if(DEFINED ENV{KATSODI_DISCORD_CLIENT_ID})
  set(KATSODI_DISCORD_DEFAULT_ID "$ENV{KATSODI_DISCORD_CLIENT_ID}")
endif()
set(KATSODI_DISCORD_CLIENT_ID "${KATSODI_DISCORD_DEFAULT_ID}" CACHE STRING "Discord application id for the activity" FORCE)
if(KATSODI_DISCORD_CLIENT_ID MATCHES "^[0-9]+$")
  target_compile_definitions(katsodi_core PRIVATE KATSODI_DISCORD_CLIENT_ID="${KATSODI_DISCORD_CLIENT_ID}")
endif()
target_include_directories(katsodi_core PUBLIC src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(katsodi_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Sql Qt6::Multimedia)
if(WIN32)
  target_link_libraries(katsodi_core PUBLIC advapi32 user32 gdi32 dwmapi ole32 mmdevapi)
endif()
qt_add_resources(katsodi_core "katsodi_data"
  PREFIX "/katsodi"
  BASE resources
  FILES
    resources/generated/strings.json
    resources/generated/palettes.json
    resources/generated/fandoms.json
    resources/stickers/cozy.png
    resources/stickers/cry.png
    resources/stickers/gg.png
    resources/stickers/hey.png
    resources/stickers/hype.png
    resources/stickers/laugh.png
    resources/stickers/love.png
    resources/stickers/wow.png
    resources/fonts/manrope-latin.ttf
    resources/fonts/manrope-cyrillic.ttf
    resources/fonts/manrope-latin-ext.ttf
    resources/fonts/manrope-cyrillic-ext.ttf
    resources/fonts/Oswald.ttf
    resources/icons/logo.svg
    resources/icons/phosphor/bookmark.svg
    resources/icons/phosphor/discord.svg
    resources/icons/phosphor/friends.svg
    resources/icons/phosphor/gear.svg
    resources/icons/phosphor/home.svg
    resources/icons/phosphor/music.svg
    resources/icons/phosphor/search.svg
    resources/icons/phosphor/sign-in.svg
    resources/icons/phosphor/sparkle.svg
    resources/icons/phosphor/users.svg
    resources/player/next.svg
    resources/player/note.svg
    resources/player/plus.svg
    resources/player/previous.svg
    resources/player/repeat.svg
    resources/player/shuffle.svg
    resources/player/volume.svg
)
katsodi_warnings(katsodi_core)

# --- Tests ----------------------------------------------------------------
enable_testing()
qt_add_executable(tst_core tests/unit/tst_core.cpp src/app/PosterImageProvider.cpp src/app/ChatImageProvider.cpp)
target_link_libraries(tst_core PRIVATE katsodi_core Qt6::Quick Qt6::Test)
katsodi_warnings(tst_core)
set_target_properties(tst_core PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME core COMMAND tst_core)
if(LiveKit_FOUND)
  # Live checks against a real LiveKit server: tools/voice-live-check.mjs and
  # tools/screen-live-check.mjs (LiveKit DLLs are copied next to tst_core).
  qt_add_executable(tst_voice_live tests/live/tst_voice_live.cpp)
  target_link_libraries(tst_voice_live PRIVATE katsodi_core Qt6::Test)
  set_target_properties(tst_voice_live PROPERTIES WIN32_EXECUTABLE FALSE)
  katsodi_warnings(tst_voice_live)
  qt_add_executable(tst_screen_live tests/live/tst_screen_live.cpp)
  target_link_libraries(tst_screen_live PRIVATE katsodi_core Qt6::Test)
  if(KATSODI_PLAYER)
    add_dependencies(tst_screen_live katsodi_player)
  endif()
  set_target_properties(tst_screen_live PROPERTIES WIN32_EXECUTABLE FALSE)
  katsodi_warnings(tst_screen_live)
endif()
set_tests_properties(core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The app's own Qt Quick Controls style: tooltips and menus in the theme;
# every other control falls back to Basic.
qt_add_library(katsodi_style STATIC)
qt_add_qml_module(katsodi_style
  URI Katsodi.Style
  VERSION 1.0
  IMPORTS QtQuick.Controls.Basic
  QML_FILES
    qml/style/ToolTip.qml
    qml/style/Menu.qml
    qml/style/MenuItem.qml
    qml/style/MenuSeparator.qml)

# --- Application ----------------------------------------------------------
qt_add_executable(katsodi WIN32 src/app/main.cpp src/app/katsodi.rc
  src/app/PosterImageProvider.h src/app/PosterImageProvider.cpp
  src/app/ChatImageProvider.h src/app/ChatImageProvider.cpp)
set_target_properties(katsodi PROPERTIES OUTPUT_NAME "Katsodi")
set_source_files_properties(qml/theme/K.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(katsodi
  URI Katsodi.Ui
  VERSION 1.0
  QML_FILES
    qml/Main.qml
    qml/theme/K.qml
    qml/controls/Glass.qml
    qml/controls/Icon.qml
    qml/controls/BrandMark.qml
    qml/controls/ServiceLogo.qml
    qml/controls/Kawarp.qml
    qml/controls/IconButton.qml
    qml/controls/KButton.qml
    qml/controls/KTextField.qml
    qml/controls/Segmented.qml
    qml/controls/Scrub.qml
    qml/controls/Avatar.qml
    qml/controls/PlayButton.qml
    qml/controls/PageHero.qml
    qml/controls/SectionTitle.qml
    qml/controls/Poster.qml
    qml/controls/Logo.qml
    qml/controls/Scroller.qml
    qml/controls/HRow.qml
    qml/controls/KSwitch.qml
    qml/controls/KCheckBox.qml
    qml/shell/Backdrop.qml
    qml/shell/Rail.qml
    qml/shell/NowBar.qml
    qml/shell/MiniPlayer.qml
    qml/screens/RoomNowPlaying.qml
    qml/screens/MixDialog.qml
    qml/screens/AddMusicDialog.qml
    qml/shell/MusicBar.qml
    qml/shell/NowPlaying.qml
    qml/shell/SearchOverlay.qml
    qml/shell/SettingsDialog.qml
    qml/shell/TitleBar.qml
    qml/shell/ResizeFrame.qml
    qml/screens/HomeScreen.qml
    qml/screens/RoomsScreen.qml
    qml/screens/RoomCard.qml
    qml/screens/FandomCard.qml
    qml/screens/RoomScreen.qml
    qml/screens/ConfirmDialog.qml
    qml/screens/InvitePanel.qml
    qml/screens/VoiceStrip.qml
    qml/screens/PlayerStage.qml
    qml/screens/DemoPanel.qml
    qml/screens/DrawOverlay.qml
    qml/screens/EditProfileDialog.qml
    qml/screens/MusicRoomHero.qml
    qml/screens/LinkServices.qml
    qml/screens/ServicesPanel.qml
    qml/screens/ServiceStrip.qml
    qml/screens/DiscordCard.qml
    qml/screens/SharePicker.qml
    qml/screens/BrowserDisclaimer.qml
    qml/screens/BrowserAccess.qml
    qml/screens/FandomScreen.qml
    qml/screens/FriendsScreen.qml
    qml/screens/ProfileScreen.qml
    qml/screens/MusicScreen.qml
    qml/screens/VoicePanel.qml
    qml/screens/FandomsScreen.qml
    qml/screens/LibraryScreen.qml
    qml/screens/CreateRoomDialog.qml
    qml/screens/SettingsScreen.qml
    qml/screens/SignInScreen.qml
)
target_link_libraries(katsodi PRIVATE katsodi_styleplugin katsodi_core Qt6::Quick Qt6::QuickControls2)
# The backdrop shader, compiled to .qsb for every graphics API at build time.
qt_add_shaders(katsodi "katsodi_shaders"
  PREFIX "/katsodi"
  FILES shaders/backdrop.frag shaders/kawarp.frag)
katsodi_warnings(katsodi)

# Fandom posters listed in the exported catalogue, copied next to the
# executable (not embedded, so they are decoded only when shown).
# A new export re-runs this list (new posters are copied).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS resources/generated/fandoms.json)
file(READ resources/generated/fandoms.json KATSODI_FANDOMS)
string(JSON KATSODI_FANDOM_COUNT LENGTH "${KATSODI_FANDOMS}")
math(EXPR KATSODI_FANDOM_LAST "${KATSODI_FANDOM_COUNT} - 1")
set(KATSODI_ARTWORK "")
foreach(index RANGE ${KATSODI_FANDOM_LAST})
  string(JSON art_type ERROR_VARIABLE art_error TYPE "${KATSODI_FANDOMS}" ${index} art)
  if(art_type STREQUAL "OBJECT")
    string(JSON art_file GET "${KATSODI_FANDOMS}" ${index} art file)
    list(APPEND KATSODI_ARTWORK "${CMAKE_CURRENT_SOURCE_DIR}/../public/images/fandoms/${art_file}")
  endif()
endforeach()
if(LiveKit_FOUND)
  # livekit.dll and livekit_ffi.dll next to the executable, plus the licence.
  get_target_property(KATSODI_LIVEKIT_DLL LiveKit::livekit IMPORTED_LOCATION_RELEASE)
  get_filename_component(KATSODI_LIVEKIT_BIN "${KATSODI_LIVEKIT_DLL}" DIRECTORY)
  get_filename_component(KATSODI_LIVEKIT_ROOT "${KATSODI_LIVEKIT_BIN}" DIRECTORY)
  set(KATSODI_LIVEKIT_DLLS "${KATSODI_LIVEKIT_BIN}/livekit.dll" "${KATSODI_LIVEKIT_BIN}/livekit_ffi.dll")
  add_custom_command(TARGET katsodi POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KATSODI_LIVEKIT_DLLS} $<TARGET_FILE_DIR:katsodi>
    VERBATIM)
  add_custom_command(TARGET tst_core POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KATSODI_LIVEKIT_DLLS} $<TARGET_FILE_DIR:tst_core>
    VERBATIM)
  install(FILES ${KATSODI_LIVEKIT_DLLS} DESTINATION bin)
  install(FILES "${KATSODI_LIVEKIT_ROOT}/LICENSE" DESTINATION licenses RENAME LiveKit-SDK-LICENSE.txt)
endif()

add_custom_command(TARGET katsodi POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:katsodi>/artwork/fandoms
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KATSODI_ARTWORK} $<TARGET_FILE_DIR:katsodi>/artwork/fandoms
  COMMAND_EXPAND_LISTS
  VERBATIM)

# The executable sits with the Qt libraries in bin/ (the deploy script puts
# them there and writes bin/qt.conf); artwork lives next to the executable.
install(TARGETS katsodi RUNTIME DESTINATION bin)
install(FILES ${KATSODI_ARTWORK} DESTINATION bin/artwork/fandoms)
install(FILES resources/fonts/OFL.txt DESTINATION licenses RENAME Manrope-OFL.txt)
install(FILES resources/fonts/Oswald-OFL.txt resources/artwork/CREDITS.txt DESTINATION licenses)
install(FILES resources/licenses/THIRD-PARTY-NOTICES.txt DESTINATION licenses)
# Qt Multimedia ships FFmpeg (LGPL-2.1-or-later); Qt carries the licence text.
install(FILES "${QT6_INSTALL_PREFIX}/share/qt6/wayland/protocols/appmenu/LGPL-2.1-or-later.txt"
  DESTINATION licenses RENAME FFmpeg-LGPL-2.1.txt)
qt_generate_deploy_qml_app_script(
  TARGET katsodi
  OUTPUT_SCRIPT KATSODI_DEPLOY_SCRIPT
  NO_UNSUPPORTED_PLATFORM_ERROR
  # No QML debugger/profiler plugins in a release.
  DEPLOY_TOOL_OPTIONS --no-translations --no-system-d3d-compiler --no-opengl-sw --skip-plugin-types qmltooling
)
install(SCRIPT ${KATSODI_DEPLOY_SCRIPT})

# --- Provider-player helper (optional) ------------------------------------
# A separate process hosting official provider embeds in Microsoft Edge
# WebView2 (tools/install-webview2.py); the client starts it on demand
# (src/presentation/PlayerController). Without the SDK the client builds
# and offers "open in browser" only.
file(TO_CMAKE_PATH "$ENV{KATSODI_WEBVIEW2_DIR}" KATSODI_WEBVIEW2_DIR)
if(WIN32 AND EXISTS "${KATSODI_WEBVIEW2_DIR}/build/native/include/WebView2.h")
  set(KATSODI_PLAYER TRUE)
else()
  set(KATSODI_PLAYER FALSE)
endif()
message(STATUS "Provider player helper (WebView2): ${KATSODI_PLAYER}")
if(KATSODI_PLAYER)
  qt_add_executable(katsodi_player WIN32 src/provider-helper/main.cpp)
  set_target_properties(katsodi_player PROPERTIES OUTPUT_NAME "katsodi-player")
  target_include_directories(katsodi_player PRIVATE "${KATSODI_WEBVIEW2_DIR}/build/native/include")
  # The static loader: no WebView2Loader.dll to ship.
  target_link_libraries(katsodi_player PRIVATE Qt6::Core Qt6::Network
    "${KATSODI_WEBVIEW2_DIR}/build/native/x64/WebView2LoaderStatic.lib"
    ole32 oleaut32 user32 gdi32 advapi32 shell32 version)
  katsodi_warnings(katsodi_player)
  add_dependencies(katsodi katsodi_player)
  target_compile_definitions(katsodi PRIVATE KATSODI_WITH_PLAYER=1)
  install(TARGETS katsodi_player RUNTIME DESTINATION bin)
  install(FILES "${KATSODI_WEBVIEW2_DIR}/LICENSE.txt" DESTINATION licenses RENAME WebView2-SDK-LICENSE.txt)
  # uBlock Origin Lite for the shared browser (GPL-3.0, unmodified; see
  # tools/install-ubolite.mjs), copied next to the helper and installed with it.
  file(TO_CMAKE_PATH "$ENV{KATSODI_UBOLITE_DIR}" KATSODI_UBOLITE_DIR)
  if(EXISTS "${KATSODI_UBOLITE_DIR}/manifest.json")
    add_custom_command(TARGET katsodi_player POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${KATSODI_UBOLITE_DIR}" $<TARGET_FILE_DIR:katsodi_player>/extensions/ubolite)
    install(DIRECTORY "${KATSODI_UBOLITE_DIR}/" DESTINATION bin/extensions/ubolite)
    install(FILES "${KATSODI_UBOLITE_DIR}/LICENSE.txt" DESTINATION licenses RENAME uBlock-Origin-Lite-LICENSE.txt)
  else()
    message(STATUS "uBlock Origin Lite not found: the shared browser uses its built-in list only")
  endif()
  # Live check against the real providers (needs npm run native:api).
  qt_add_executable(tst_player_live tests/live/tst_player_live.cpp)
  target_link_libraries(tst_player_live PRIVATE Qt6::Quick Qt6::Test user32 gdi32)
  set_target_properties(tst_player_live PROPERTIES WIN32_EXECUTABLE FALSE)
  add_dependencies(tst_player_live katsodi_player)
endif()
