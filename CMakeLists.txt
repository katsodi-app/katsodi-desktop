cmake_minimum_required(VERSION 3.27)
project(KatsodiNative VERSION 0.2.6 LANGUAGES CXX)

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
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Linux (LINUX_APP_SPEC): the provider player runs in-process on Qt
  # WebEngine; desktop settings, power profile and portals come over D-Bus.
  set(KATSODI_LINUX TRUE)
  find_package(Qt6 6.11 REQUIRED COMPONENTS WebEngineCore WebEngineQuick DBus GuiPrivate OpenGL)
else()
  set(KATSODI_LINUX FALSE)
endif()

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
  src/domain/ScreenPicture.h src/domain/ScreenPicture.cpp
  src/domain/DeepLink.h src/domain/DeepLink.cpp
  src/infrastructure/api/ApiClient.h src/infrastructure/api/ApiClient.cpp
  src/infrastructure/credentials/CredentialStore.h src/infrastructure/credentials/CredentialStore.cpp
  src/application/Session.h src/application/Session.cpp
  src/presentation/Preferences.h src/presentation/Preferences.cpp
  src/presentation/ThemeController.h src/presentation/ThemeController.cpp
  src/presentation/Strings.h src/presentation/Strings.cpp
  src/presentation/EmojiText.h src/presentation/EmojiText.cpp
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
  src/presentation/HelperChannel.h src/presentation/HelperChannel.cpp
  src/platform/SystemInfo.h src/platform/SystemInfo.cpp
  src/platform/DiscordSockets.h src/platform/DiscordSockets.cpp
  src/platform/Platform.h src/platform/Platform.cpp
  src/provider-helper/HelperPolicy.h src/provider-helper/HelperPolicy.cpp
)
# Platform implementations (LINUX_APP_SPEC 5.2): one file per OS behind the
# same headers.
if(WIN32)
  target_sources(katsodi_core PRIVATE
    src/platform/win/CredentialStoreWin.cpp
    src/platform/win/SystemInfoWin.cpp)
elseif(KATSODI_LINUX)
  target_sources(katsodi_core PRIVATE
    src/platform/linux/CredentialStoreSecret.cpp
    src/platform/linux/SystemInfoLinux.cpp
    src/platform/linux/ShareSourcesX11.cpp
    src/platform/linux/WebPlayerChannel.h src/platform/linux/WebPlayerChannel.cpp)
  find_library(KATSODI_XCB xcb REQUIRED)
  target_link_libraries(katsodi_core PUBLIC Qt6::Quick Qt6::WebEngineCore Qt6::WebEngineQuick Qt6::DBus ${KATSODI_XCB} ${CMAKE_DL_LIBS})
  target_compile_definitions(katsodi_core PUBLIC KATSODI_LINUX=1)
endif()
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
    resources/player/next.svg
    resources/player/note.svg
    resources/player/plus.svg
    resources/player/previous.svg
    resources/player/repeat.svg
    resources/player/shuffle.svg
    resources/player/volume.svg
    resources/platform/services-linux.json
)
katsodi_warnings(katsodi_core)
# The AppImage release key (decision B-5): the owner's public OpenPGP key,
# given at configure time. Without it an AppImage never replaces itself.
set(KATSODI_RELEASE_KEY "" CACHE FILEPATH "ASCII-armoured public key that signs AppImage releases")
if(KATSODI_LINUX AND KATSODI_RELEASE_KEY)
  configure_file("${KATSODI_RELEASE_KEY}" "${CMAKE_CURRENT_BINARY_DIR}/release-key/platform/release-key.asc" COPYONLY)
  qt_add_resources(katsodi_core "katsodi_release_key"
    PREFIX "/katsodi"
    BASE "${CMAKE_CURRENT_BINARY_DIR}/release-key"
    FILES "${CMAKE_CURRENT_BINARY_DIR}/release-key/platform/release-key.asc")
endif()

# --- Tests ----------------------------------------------------------------
enable_testing()
qt_add_executable(tst_core tests/unit/tst_core.cpp src/app/PosterImageProvider.cpp src/app/ChatImageProvider.cpp)
target_link_libraries(tst_core PRIVATE katsodi_core Qt6::Quick Qt6::Test)
katsodi_warnings(tst_core)
set_target_properties(tst_core PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME core COMMAND tst_core)
qt_add_executable(tst_picture tests/unit/tst_picture.cpp)
target_link_libraries(tst_picture PRIVATE katsodi_core Qt6::Test)
katsodi_warnings(tst_picture)
set_target_properties(tst_picture PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME picture COMMAND tst_picture)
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
qt_add_executable(katsodi WIN32 src/app/main.cpp
  src/app/PosterImageProvider.h src/app/PosterImageProvider.cpp
  src/app/ChatImageProvider.h src/app/ChatImageProvider.cpp)
if(WIN32)
  target_sources(katsodi PRIVATE src/app/katsodi.rc)
  set_target_properties(katsodi PROPERTIES OUTPUT_NAME "Katsodi")
else()
  # Linux: lower-case binary, libraries in ../lib (FHS layout, AppImage, Flatpak).
  set_target_properties(katsodi PROPERTIES OUTPUT_NAME "katsodi" INSTALL_RPATH "$ORIGIN/../lib")
endif()
# The provider player's web view is a QML file only Linux needs.
set(KATSODI_PLATFORM_QML "")
if(KATSODI_LINUX)
  set(KATSODI_PLATFORM_QML qml/linux/WebPlayerView.qml)
endif()
set_source_files_properties(qml/theme/K.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(katsodi
  URI Katsodi.Ui
  VERSION 1.0
  QML_FILES
    qml/Main.qml
    qml/theme/K.qml
    qml/controls/Glass.qml
    qml/controls/Icon.qml
    qml/controls/phosphor.js
    qml/controls/BrandMark.qml
    qml/controls/ServiceLogo.qml
    qml/controls/Kawarp.qml
    qml/controls/IconButton.qml
    qml/controls/KButton.qml
    qml/controls/KTextField.qml
    qml/controls/Segmented.qml
    qml/controls/LanguagePicker.qml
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
    qml/screens/FeedCard.qml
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
    qml/screens/RoomSearchPanel.qml
    qml/screens/LinkCheckView.qml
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
    ${KATSODI_PLATFORM_QML}
)
target_link_libraries(katsodi PRIVATE katsodi_styleplugin katsodi_core Qt6::Quick Qt6::QuickControls2)
if(KATSODI_LINUX)
  # QRhi driver info (software-rendering check).
  target_link_libraries(katsodi PRIVATE Qt6::GuiPrivate)
endif()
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
# Fandom posters: the website's files in the monorepo, a copy in the
# standalone repository.
set(KATSODI_ARTWORK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../web/public/images/fandoms")
if(NOT IS_DIRECTORY "${KATSODI_ARTWORK_DIR}")
  set(KATSODI_ARTWORK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/artwork")
endif()
set(KATSODI_ARTWORK "")
foreach(index RANGE ${KATSODI_FANDOM_LAST})
  string(JSON art_type ERROR_VARIABLE art_error TYPE "${KATSODI_FANDOMS}" ${index} art)
  if(art_type STREQUAL "OBJECT")
    string(JSON art_file GET "${KATSODI_FANDOMS}" ${index} art file)
    list(APPEND KATSODI_ARTWORK "${KATSODI_ARTWORK_DIR}/${art_file}")
  endif()
endforeach()
if(LiveKit_FOUND AND WIN32)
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
elseif(LiveKit_FOUND)
  # Linux: liblivekit.so and liblivekit_ffi.so go to lib/ (RPATH $ORIGIN/../lib);
  # the build tree finds them through the build RPATH.
  get_target_property(KATSODI_LIVEKIT_SO LiveKit::livekit IMPORTED_LOCATION_RELEASE)
  get_filename_component(KATSODI_LIVEKIT_LIB "${KATSODI_LIVEKIT_SO}" DIRECTORY)
  get_filename_component(KATSODI_LIVEKIT_ROOT "${KATSODI_LIVEKIT_LIB}" DIRECTORY)
  file(GLOB KATSODI_LIVEKIT_SOS "${KATSODI_LIVEKIT_LIB}/liblivekit*.so*")
  install(FILES ${KATSODI_LIVEKIT_SOS} DESTINATION lib)
  install(FILES "${KATSODI_LIVEKIT_ROOT}/LICENSE" DESTINATION share/licenses/katsodi RENAME LiveKit-SDK-LICENSE.txt)
endif()

# Apple emoji images (web/scripts/prepare-apple-emoji.mjs): the website's
# files in the monorepo, a copy in the standalone repository. Drawn by
# src/presentation/EmojiText from artwork/emoji.
set(KATSODI_EMOJI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../web/public/emoji/apple")
if(NOT IS_DIRECTORY "${KATSODI_EMOJI_DIR}")
  set(KATSODI_EMOJI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/emoji")
endif()

add_custom_command(TARGET katsodi POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:katsodi>/artwork/fandoms
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KATSODI_ARTWORK} $<TARGET_FILE_DIR:katsodi>/artwork/fandoms
  COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${KATSODI_EMOJI_DIR}" $<TARGET_FILE_DIR:katsodi>/artwork/emoji
  COMMAND_EXPAND_LISTS
  VERBATIM)

if(WIN32)
  # The executable sits with the Qt libraries in bin/ (the deploy script puts
  # them there and writes bin/qt.conf); artwork lives next to the executable.
  set(KATSODI_LICENSES licenses)
  install(TARGETS katsodi RUNTIME DESTINATION bin)
  install(FILES ${KATSODI_ARTWORK} DESTINATION bin/artwork/fandoms)
  install(DIRECTORY "${KATSODI_EMOJI_DIR}/" DESTINATION bin/artwork/emoji FILES_MATCHING PATTERN "*.webp")
else()
  # Linux: the FHS layout every package uses (prefix/bin, lib, share);
  # Qt itself is deployed by the AppImage tooling or comes from the Flatpak
  # runtime (packaging/).
  set(KATSODI_LICENSES share/licenses/katsodi)
  install(TARGETS katsodi RUNTIME DESTINATION bin)
  install(FILES ${KATSODI_ARTWORK} DESTINATION share/katsodi/artwork/fandoms)
  install(DIRECTORY "${KATSODI_EMOJI_DIR}/" DESTINATION share/katsodi/artwork/emoji FILES_MATCHING PATTERN "*.webp")
  install(FILES packaging/linux/watch.katsodi.Katsodi.desktop DESTINATION share/applications)
  install(FILES packaging/linux/watch.katsodi.Katsodi.metainfo.xml DESTINATION share/metainfo)
  install(FILES resources/icons/logo.svg DESTINATION share/icons/hicolor/scalable/apps
    RENAME watch.katsodi.Katsodi.svg)
  install(FILES packaging/linux/apparmor/katsodi DESTINATION share/katsodi/apparmor)
endif()
# Katsodi's own licence (AGPL-3.0 with attribution terms): LICENSE sits next to
# this file in the published repository and one level up in the monorepo.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
  set(KATSODI_OWN_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
else()
  set(KATSODI_OWN_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE")
endif()
install(FILES "${KATSODI_OWN_LICENSE}" DESTINATION ${KATSODI_LICENSES} RENAME Katsodi-LICENSE.txt)
get_filename_component(KATSODI_OWN_LICENSE_DIR "${KATSODI_OWN_LICENSE}" DIRECTORY)
install(FILES "${KATSODI_OWN_LICENSE_DIR}/NOTICE" DESTINATION ${KATSODI_LICENSES} RENAME Katsodi-NOTICE.txt)
install(FILES resources/fonts/OFL.txt DESTINATION ${KATSODI_LICENSES} RENAME Manrope-OFL.txt)
install(FILES resources/fonts/Oswald-OFL.txt resources/artwork/CREDITS.txt DESTINATION ${KATSODI_LICENSES})
install(FILES resources/licenses/THIRD-PARTY-NOTICES.txt DESTINATION ${KATSODI_LICENSES})
install(FILES "${KATSODI_EMOJI_DIR}/NOTICE.txt" DESTINATION ${KATSODI_LICENSES} RENAME Apple-Emoji-NOTICE.txt)
# Qt Multimedia ships FFmpeg (LGPL-2.1-or-later); Qt carries the licence text.
install(FILES "${QT6_INSTALL_PREFIX}/share/qt6/wayland/protocols/appmenu/LGPL-2.1-or-later.txt"
  DESTINATION ${KATSODI_LICENSES} RENAME FFmpeg-LGPL-2.1.txt)
qt_generate_deploy_qml_app_script(
  TARGET katsodi
  OUTPUT_SCRIPT KATSODI_DEPLOY_SCRIPT
  NO_UNSUPPORTED_PLATFORM_ERROR
  # No QML debugger/profiler plugins in a release.
  DEPLOY_TOOL_OPTIONS --no-translations --no-system-d3d-compiler --no-opengl-sw --skip-plugin-types qmltooling
)
if(WIN32)
  install(SCRIPT ${KATSODI_DEPLOY_SCRIPT})
endif()

# --- Shared browser host (Linux) -------------------------------------------
# katsodi-browser renders Qt WebEngine off screen and speaks the Windows
# helper's browser protocol (LINUX_APP_SPEC 9.9).
if(KATSODI_LINUX)
  qt_add_executable(katsodi_browser src/browser-helper-linux/main.cpp
    src/provider-helper/HelperPolicy.h src/provider-helper/HelperPolicy.cpp)
  set_target_properties(katsodi_browser PROPERTIES OUTPUT_NAME "katsodi-browser" INSTALL_RPATH "$ORIGIN/../lib")
  target_include_directories(katsodi_browser PRIVATE src)
  target_link_libraries(katsodi_browser PRIVATE Qt6::Gui Qt6::OpenGL Qt6::Qml Qt6::Quick
    Qt6::WebEngineCore Qt6::WebEngineQuick)
  katsodi_warnings(katsodi_browser)
  add_dependencies(katsodi katsodi_browser)
  install(TARGETS katsodi_browser RUNTIME DESTINATION bin)
  # uBlock Origin Lite beside it, as on Windows (decision D-5).
  file(TO_CMAKE_PATH "$ENV{KATSODI_UBOLITE_DIR}" KATSODI_UBOLITE_DIR)
  if(EXISTS "${KATSODI_UBOLITE_DIR}/manifest.json")
    add_custom_command(TARGET katsodi_browser POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${KATSODI_UBOLITE_DIR}" $<TARGET_FILE_DIR:katsodi_browser>/extensions/ubolite)
    install(DIRECTORY "${KATSODI_UBOLITE_DIR}/" DESTINATION bin/extensions/ubolite)
    install(FILES "${KATSODI_UBOLITE_DIR}/LICENSE.txt" DESTINATION share/licenses/katsodi RENAME uBlock-Origin-Lite-LICENSE.txt)
  endif()
endif()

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
  qt_add_executable(katsodi_player WIN32 src/provider-helper/main.cpp
    src/provider-helper/HelperPolicy.h src/provider-helper/HelperPolicy.cpp)
  target_include_directories(katsodi_player PRIVATE src)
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
