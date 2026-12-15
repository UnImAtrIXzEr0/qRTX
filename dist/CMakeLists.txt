if (UNIX AND NOT APPLE)
  configure_file("qrtx.desktop.in" "qrtx.desktop")
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/qrtx.desktop DESTINATION share/applications/)
  # Application icon in the hicolor theme (also picked up by linuxdeploy for an AppImage).
  foreach(size 16 24 32 48 64 128 256 512)
    install(FILES ${PROJECT_SOURCE_DIR}/shared/branding/qrtx-${size}.png
            DESTINATION share/icons/hicolor/${size}x${size}/apps/ RENAME qrtx.png)
  endforeach()
  install(FILES ${PROJECT_SOURCE_DIR}/shared/branding/qrtx.svg
          DESTINATION share/icons/hicolor/scalable/apps/)
  # Refresh icon and desktop caches after "make install", otherwise a stale icon-theme.cache in
  # <prefix>/share/icons/hicolor hides the new icon and panels show a generic one. Skipped for
  # staged installs (DESTDIR, AppImage, packages), where the package manager does it.
  install(CODE "
    if (\"\$ENV{DESTDIR}\" STREQUAL \"\")
      find_program(GTK_ICON_CACHE NAMES gtk-update-icon-cache gtk4-update-icon-cache)
      if (GTK_ICON_CACHE)
        execute_process(COMMAND \${GTK_ICON_CACHE} -f -t \"${CMAKE_INSTALL_PREFIX}/share/icons/hicolor\"
                        OUTPUT_QUIET ERROR_QUIET)
      endif()
      find_program(UPDATE_DESKTOP_DB update-desktop-database)
      if (UPDATE_DESKTOP_DB)
        execute_process(COMMAND \${UPDATE_DESKTOP_DB} -q \"${CMAKE_INSTALL_PREFIX}/share/applications\"
                        OUTPUT_QUIET ERROR_QUIET)
      endif()
    endif()")
endif(UNIX AND NOT APPLE)

if (UNIX AND NOT APPLE AND ${INSTALL_APPSTREAM_DATA})
  install(FILES ${PROJECT_SOURCE_DIR}/dist/de.darc.dm3mat.qdmr.metainfo.xml DESTINATION share/metainfo/)
endif(UNIX AND NOT APPLE AND ${INSTALL_APPSTREAM_DATA})
