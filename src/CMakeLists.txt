# Build identification for the About dialog: git revision of the source tree (if available).
set(QRTX_BUILD_STRING "unknown")
set(QRTX_BUILD_COMMIT "")
find_package(Git QUIET)
if (GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${PROJECT_SOURCE_DIR}"
                          describe --always --dirty --abbrev=7
                  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                  OUTPUT_VARIABLE QRTX_BUILD_STRING OUTPUT_STRIP_TRAILING_WHITESPACE
                  ERROR_QUIET)
  if (NOT QRTX_BUILD_STRING)
    set(QRTX_BUILD_STRING "unknown")
  endif()
  # Full commit for the link to the exact source in the About dialog (not for a modified tree).
  if (NOT QRTX_BUILD_STRING MATCHES "dirty")
    execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${PROJECT_SOURCE_DIR}"
                            rev-parse HEAD
                    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                    OUTPUT_VARIABLE QRTX_BUILD_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
  endif()
endif()
# qRTX version, shared with the OpenRTX fork (DB2OE edition, e.g. 1.0.0-beta.1): taken from the
# newest git tag "v<version>", "+N" N commits later. Only tags from v1 on count, so qdmr tags
# (v0.x) are never taken for a qRTX version. Empty without such a tag (test builds): the program
# then calls itself a test build. The project version (0.15.1) is the qdmr base and stays the
# format version of YAML codeplug files; it is not shown as the qRTX version.
set(QRTX_VERSION "")
set(QRTX_VERSION_MAJOR 0)
set(QRTX_VERSION_MINOR 0)
set(QRTX_VERSION_PATCH 0)
if (GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${PROJECT_SOURCE_DIR}"
                          describe --tags --abbrev=0 --match "v[1-9]*"
                  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                  OUTPUT_VARIABLE QRTX_VERSION_TAG OUTPUT_STRIP_TRAILING_WHITESPACE
                  ERROR_QUIET RESULT_VARIABLE QRTX_TAG_RESULT)
  if ((QRTX_TAG_RESULT EQUAL 0) AND (QRTX_VERSION_TAG MATCHES "^v(([0-9]+)\\.([0-9]+)\\.([0-9]+).*)$"))
    set(QRTX_VERSION "${CMAKE_MATCH_1}")
    set(QRTX_VERSION_MAJOR "${CMAKE_MATCH_2}")
    set(QRTX_VERSION_MINOR "${CMAKE_MATCH_3}")
    set(QRTX_VERSION_PATCH "${CMAKE_MATCH_4}")
    execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${PROJECT_SOURCE_DIR}"
                            rev-list --count "${QRTX_VERSION_TAG}..HEAD"
                    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                    OUTPUT_VARIABLE QRTX_VERSION_AHEAD OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
    if ((QRTX_VERSION_AHEAD MATCHES "^[0-9]+$") AND (NOT QRTX_VERSION_AHEAD EQUAL 0))
      string(APPEND QRTX_VERSION "+${QRTX_VERSION_AHEAD}")
    endif()
  endif()
endif()
if (QRTX_VERSION)
  set(QRTX_VERSION_TEXT "${QRTX_VERSION}")
else()
  set(QRTX_VERSION_TEXT "test build")
endif()
message(STATUS "qRTX version: ${QRTX_VERSION_TEXT} (build ${QRTX_BUILD_STRING})")

string(TIMESTAMP QRTX_BUILD_DATE "%Y-%m-%d")
# Time of the source commit (Unix seconds): orders builds for the update check. Falls back to
# the configure time without git.
string(TIMESTAMP QRTX_BUILD_TIME "%s" UTC)
if (GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${PROJECT_SOURCE_DIR}"
                          log -1 --format=%ct
                  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                  OUTPUT_VARIABLE QRTX_COMMIT_TIME OUTPUT_STRIP_TRAILING_WHITESPACE
                  ERROR_QUIET)
  if (QRTX_COMMIT_TIME MATCHES "^[0-9]+$")
    set(QRTX_BUILD_TIME "${QRTX_COMMIT_TIME}")
  endif()
endif()
configure_file(build_info.h.in "${CMAKE_CURRENT_BINARY_DIR}/build_info.h")

qt6_add_resources(qdmr_RCC_SOURCES ../shared/resources.qrc)

qt6_add_executable(qdmr WIN32
  main.cc
  configitemwrapper.cc configitemwrapper.hh
  application.cc application.hh
  firmwarelibrary.cc firmwarelibrary.hh firmwaredialog.cc firmwaredialog.hh
  firmwaredownload.cc firmwaredownload.hh jobrunner.cc jobrunner.hh
  usbaccess.cc usbaccess.hh
  shortcuts.cc shortcuts.hh
  logwindow.cc logwindow.hh
  selfupdate.cc selfupdate.hh
  legacycleanupdialog.cc legacycleanupdialog.hh
  batterygate.cc batterygate.hh confirmdialog.cc confirmdialog.hh
  qrtxui.cc qrtxui.hh devicesettingsview.cc devicesettingsview.hh frequencytrimdialog.cc frequencytrimdialog.hh messagetemplatesview.cc messagetemplatesview.hh
  testreportdialog.cc testreportdialog.hh livevaluesdialog.cc livevaluesdialog.hh
  lastheardview.cc lastheardview.hh m17chatview.cc m17chatview.hh
  radiotransferdialog.cc radiotransferdialog.hh
  reflectordirectory.cc reflectordirectory.hh channelgeneratordialog.cc channelgeneratordialog.hh
  settings.cc settings.hh settingsdialog.ui
  dmrcontactdialog.cc dmrcontactdialog.hh dmrcontactdialog.ui
  dtmfcontactdialog.cc dtmfcontactdialog.hh dtmfcontactdialog.ui
  m17contactdialog.cc m17contactdialog.hh m17contactdialog.ui
  rxgrouplistdialog.cc rxgrouplistdialog.hh rxgrouplistdialog.ui
  channeldialog.hh channeldialog.cc channeldialog.ui
  squelchedit.hh squelchedit.cc squelchedit.ui
  fmchanneldialog.cc fmchanneldialog.hh
  amchanneldialog.hh amchanneldialog.cc
  dmrchanneldialog.cc dmrchanneldialog.hh
  m17channeldialog.cc m17channeldialog.hh
  channelvalidator.cc channelvalidator.hh
  channelcombobox.cc channelcombobox.hh
  channelselectiondialog.cc channelselectiondialog.hh
  zonedialog.cc zonedialog.hh zonedialog.ui
  scanlistdialog.cc scanlistdialog.hh scanlistdialog.ui
  verifydialog.cc verifydialog.hh verifydialog.ui
  gpssystemdialog.cc gpssystemdialog.hh gpssystemdialog.ui
  contactselectiondialog.cc contactselectiondialog.hh
  searchpopup.cc searchpopup.hh
  aprssystemdialog.cc aprssystemdialog.hh aprssystemdialog.ui
  roamingzonedialog.cc roamingzonedialog.hh roamingzonedialog.ui
  roamingchannellistview.cc roamingchannellistview.hh roamingchannellistview.ui
  roamingchanneldialog.cc roamingchanneldialog.hh roamingchanneldialog.ui
  roamingchannelselectiondialog.cc roamingchannelselectiondialog.hh
  configobjectlistview.cc configobjectlistview.hh configobjectlistview.ui
  configobjecttableview.cc configobjecttableview.hh configobjecttableview.ui
  generalsettingsview.cc generalsettingsview.hh generalsettingsview.ui
  radioidlistview.cc radioidlistview.hh radioidlistview.ui
  contactlistview.cc contactlistview.hh contactlistview.ui
  grouplistsview.cc grouplistsview.hh grouplistsview.ui
  channellistview.cc channellistview.hh channellistview.ui
  zonelistview.cc zonelistview.hh zonelistview.ui
  scanlistsview.cc scanlistsview.hh scanlistsview.ui
  positioningsystemlistview.cc positioningsystemlistview.hh positioningsystemlistview.ui
  roamingzonelistview.cc roamingzonelistview.hh roamingzonelistview.ui
  collapsablewidget.cc collapsablewidget.hh
  extensionview.cc extensionview.hh extensionview.ui
  extensionwrapper.cc extensionwrapper.hh
  propertydelegate.cc propertydelegate.hh
  errormessageview.cc errormessageview.hh errormessageview.ui
  deviceselectiondialog.cc deviceselectiondialog.hh deviceselectiondialog.ui
  radioselectiondialog.cc radioselectiondialog.hh radioselectiondialog.ui
  dmriddialog.cc dmriddialog.hh dmriddialog.ui
  configobjecttypeselectiondialog.cc configobjecttypeselectiondialog.hh configobjecttypeselectiondialog.ui
  configmergedialog.cc configmergedialog.hh configmergedialog.ui
  satellitedatabasedialog.cc satellitedatabasedialog.hh satellitedatabasedialog.ui
  satelliteselectiondialog.cc satelliteselectiondialog.hh satelliteselectiondialog.ui
  repeaterdatabase.cc repeaterdatabase.hh
  repeatercompleter.cc repeatercompleter.hh
  repeaterbooksource.cc repeaterbooksource.hh
  repeatermapsource.cc repeatermapsource.hh
  hearhamrepeatersource.cc hearhamrepeatersource.hh
  radioidrepeatersource.cc radioidrepeatersource.hh
  selectivecallbox.cc selectivecallbox.hh
  transponderfrequencydelegate.cc transponderfrequencydelegate.hh
  mainwindow.cc mainwindow.hh mainwindow.ui
  flageditdialog.hh flageditdialog.cc flageditdialog.ui
  ${qdmr_RCC_SOURCES}
  satellitetransponderdialog.hh satellitetransponderdialog.cc satellitetransponderdialog.ui
  admitselect.hh admitselect.cc
  bandwidthselect.hh bandwidthselect.cc
  aprsselect.hh aprsselect.cc
  idselect.hh idselect.cc
  timeslotselect.hh timeslotselect.cc
  melody_edit.hh melody_edit.cc
  channel_type_edit.cc channel_type_edit.hh
  melody_player.cc melody_player.hh
  task_progress_view.cc task_progress_view.hh
)

#
# Translations
#
qt6_add_translations(qdmr TS_FILES
  ${PROJECT_SOURCE_DIR}/i18n/de.ts ${PROJECT_SOURCE_DIR}/i18n/en_US.ts
  ${PROJECT_SOURCE_DIR}/i18n/sv.ts ${PROJECT_SOURCE_DIR}/i18n/it.ts
  ${PROJECT_SOURCE_DIR}/i18n/nl.ts ${PROJECT_SOURCE_DIR}/i18n/pl.ts
  ${PROJECT_SOURCE_DIR}/i18n/fr.ts ${PROJECT_SOURCE_DIR}/i18n/pt_BR.ts
  ${PROJECT_SOURCE_DIR}/i18n/ru.ts ${PROJECT_SOURCE_DIR}/i18n/zh_Hans.ts)

#
# Icon generation
#
generate_icons(
  DIRECTORY ${CMAKE_SOURCE_DIR}/shared/icons
  ICONS application-qdmr
  THEMES light dark
  CONTEXT apps
  SIZES 16 32 48 64)

generate_icons(
  DIRECTORY ${CMAKE_SOURCE_DIR}/shared/icons
  ICONS application-exit application-settings
        device-read device-write-callsign device-write device-search device-write-satellites
        document-new document-open document-verify document-save-as document-download
        document-import document-export
        edit-move-10-down edit-move-10-up edit-move-down edit-move-up edit-move-bottom edit-move-top
        edit-satellites edit-clear item-filter edit-edit
		media-play
        help-contents help-about
        symbol-minus symbol-plus symbol-none
  THEMES light dark
  CONTEXT actions
  SIZES 16 32)

generate_icons(
  DIRECTORY ${CMAKE_SOURCE_DIR}/shared/icons
  ICONS symbol-info symbol-warning symbol-error
  THEMES light dark
  CONTEXT emblems
  SIZES 16 32)

qt_add_resources(qdmr "icons"
  PREFIX "icons"
  BASE "${CMAKE_CURRENT_BINARY_DIR}/icons"
  FILES ${GENERATE_ICONS_OUTPUT_FILES})

qt_add_resources(qdmr "icons-themes"
  PREFIX "icons"
  BASE "${CMAKE_SOURCE_DIR}/shared/icons"
  FILES "${CMAKE_SOURCE_DIR}/shared/icons/light/index.theme"
        "${CMAKE_SOURCE_DIR}/shared/icons/dark/index.theme")


if (UNIX AND APPLE AND INSTALL_BUNDLE)
	set_target_properties(qdmr PROPERTIES
		MACOSX_BUNDLE ON
		MACOSX_BUNDLE_BUNDLE_NAME ${CMAKE_PROJECT_NAME}
		MACOSX_BUNDLE_BUNDLE_VERSION ${CMAKE_PROJECT_VERSION}
		MACOSX_BUNDLE_GUI_IDENTIFIER "de.darc.dm3mat.qdmr"
		MACOSX_BUNDLE_ICON_FILE "Resources/qdmr.icns"
		MACOSX_BUNDLE_LONG_VERSION_STRING ${CMAKE_PROJECT_VERSION}
		MACOSX_BUNDLE_SHORT_VERSION_STRING "${CMAKE_PROJECT_VERSION_MAJOR}.${CMAKE_PROJECT_VERSION_MINOR}"
    RESOURCE "${CMAKE_SOURCE_DIR}/dist/macosx/qdmr.icns" ${qdmr_QM_FILES})
endif(UNIX AND APPLE AND INSTALL_BUNDLE)

if (WIN32)
  # Icon and version information of qrtx.exe
  set(QRTX_ICO_FILE "${PROJECT_SOURCE_DIR}/shared/branding/qrtx.ico")
  configure_file(qrtx.rc.in "${CMAKE_CURRENT_BINARY_DIR}/qrtx.rc")
  target_sources(qdmr PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/qrtx.rc")
endif()

target_link_libraries(qdmr PRIVATE Qt6::Core Qt6::Widgets Qt6::Network Qt6::Positioning Qt6::UiTools
  Qt6::Concurrent Qt6::Multimedia Qt6::SerialPort ${LIBUSB_1_LIBS} libdmrconf)
if (WIN32)
  # ShellExecuteEx for the WinUSB driver installation (usbaccess.cc), IShellLink for the
  # start menu and desktop shortcuts (shortcuts.cc).
  target_link_libraries(qdmr PRIVATE shell32 ole32 uuid)
endif()
target_include_directories(qdmr PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
# The GUI is installed as "qrtx" (qRTX, qdmr for OpenRTX), so it can live next to qdmr.
set_target_properties(qdmr PROPERTIES OUTPUT_NAME qrtx)

# Install binary only if not a bundle under MacOS X
if (UNIX AND APPLE AND INSTALL_BUNDLE)
  install(TARGETS qdmr
    BUNDLE DESTINATION ${BUNDLE_PATH}/
    RESOURCE DESTINATION "${BUNDLE_PATH}/${CMAKE_PROJECT_NAME}.app/Contents/Resources")
else()
  install(TARGETS qdmr DESTINATION ${CMAKE_INSTALL_FULL_BINDIR})
endif(UNIX AND APPLE AND INSTALL_BUNDLE)
