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
endif(UNIX AND NOT APPLE)

if (UNIX AND NOT APPLE AND ${INSTALL_APPSTREAM_DATA})
  install(FILES ${PROJECT_SOURCE_DIR}/dist/de.darc.dm3mat.qdmr.metainfo.xml DESTINATION share/metainfo/)
endif(UNIX AND NOT APPLE AND ${INSTALL_APPSTREAM_DATA})
