# raylib-5.5-Android-Bugfix: Fenstergröße nach Rotation/Resize nachführen.
#
# Problem: raylib setzt ANativeWindow-Größe, Viewport und alle
# CORE.Window-Größen nur bei APP_CMD_INIT_WINDOW. Dreht man das Gerät oder
# ändert sich die Fenstergröße sonst (freies Fenster, Waydroid), bleiben
# Buffer-Geometrie und Viewport auf alten Werten: gestrecktes Bild,
# falsches Layout und Touch-Mapping. Upstream (5.5): CONFIG_CHANGED ist ein
# No-op, WINDOW_RESIZED unbehandelt.
#
# Fix: Am Ende von PollInputEvents() (läuft jeden Frame) die echte
# Fenstergröße prüfen und bei Änderung alles wie bei INIT_WINDOW nachziehen.
# Betrifft nur rcore_android.c (Desktop unberührt).
#
# Mechanik: exakte String-Ersetzung mit Ankern. Stimmt ein Anker nicht
# (falsche raylib-Version), bricht Configure laut ab statt still falsch zu
# bauen. Idempotent (Marker-Guard) für wiederholtes Konfigurieren.
# Benötigt: raylib_SOURCE_DIR (FetchContent), nur bei CHESS3D_ANDROID_LIB.

set(_rcore_android "${raylib_SOURCE_DIR}/src/platforms/rcore_android.c")
file(READ "${_rcore_android}" _chess3d_rc)
string(FIND "${_chess3d_rc}" "chess3dWindowFormat" _chess3d_patched)

if(_chess3d_patched EQUAL -1)
  # --- Anker 1: Format-Variable neben den Platform-Daten ablegen
  set(_a1 "static PlatformData platform = { 0 };   // Platform specific data")
  string(FIND "${_chess3d_rc}" "${_a1}" _p)
  if(_p EQUAL -1)
    message(FATAL_ERROR "chess3d raylib-Fix: Anker 1 fehlt (unerwartete raylib-Version?)")
  endif()
  string(REPLACE "${_a1}"
    "${_a1}\n// chess3d: Fensterformat merken, um die Buffer-Geometrie bei\n// Groessenaenderungen (Rotation/Resize) nachfuehren zu koennen.\nstatic EGLint chess3dWindowFormat = 0;"
    _chess3d_rc "${_chess3d_rc}")

  # --- Anker 2: Format bei (Wieder-)Anlage merken (Init- und Rebind-Pfad)
  set(_a2 "    eglGetConfigAttrib(platform.device, platform.config, EGL_NATIVE_VISUAL_ID, &displayFormat);")
  string(FIND "${_chess3d_rc}" "${_a2}" _p)
  if(_p EQUAL -1)
    message(FATAL_ERROR "chess3d raylib-Fix: Anker 2 fehlt (unerwartete raylib-Version?)")
  endif()
  string(REPLACE "${_a2}" "${_a2}\n    chess3dWindowFormat = displayFormat;" _chess3d_rc "${_chess3d_rc}")

  # --- Anker 3: Resize-Check ans Ende von PollInputEvents() hängen
  set(_a3 "        // NOTE: Allow closing the window in case a configuration change happened.\n        // The android_main function should be allowed to return to its caller in order for the\n        // Android OS to relaunch the activity.\n        if (platform.app->destroyRequested != 0)\n        {\n            CORE.Window.shouldClose = true;\n        }\n    }\n}")
  string(FIND "${_chess3d_rc}" "${_a3}" _p)
  if(_p EQUAL -1)
    message(FATAL_ERROR "chess3d raylib-Fix: Anker 3 fehlt (unerwartete raylib-Version?)")
  endif()
  string(REPLACE "${_a3}"
    "        // NOTE: Allow closing the window in case a configuration change happened.\n        // The android_main function should be allowed to return to its caller in order for the\n        // Android OS to relaunch the activity.\n        if (platform.app->destroyRequested != 0)\n        {\n            CORE.Window.shouldClose = true;\n        }\n    }\n\n    // chess3d: Fenstergroesse ohne Recreate geaendert oder logische Groesse\n    // passt nicht zum Fenster (z.B. Portrait-Kaltstart mit 1280x800-Default)?\n    // Alles wie bei INIT_WINDOW nachziehen, sonst bleibt das Bild gestreckt\n    // oder das Format ungenutzt (Letterbox) und das Layout falsch.\n    if ((platform.app->window != NULL) && isGpuReady)\n    {\n        int winW = ANativeWindow_getWidth(platform.app->window);\n        int winH = ANativeWindow_getHeight(platform.app->window);\n        if ((winW > 0) && (winH > 0) &&\n            ((winW != CORE.Window.screen.width) || (winH != CORE.Window.screen.height) ||\n             (winW != CORE.Window.display.width) || (winH != CORE.Window.display.height)))\n        {\n            CORE.Window.display.width = winW;\n            CORE.Window.display.height = winH;\n            CORE.Window.screen.width = winW;\n            CORE.Window.screen.height = winH;\n            CORE.Window.render.width = winW;\n            CORE.Window.render.height = winH;\n            CORE.Window.renderOffset.x = 0;\n            CORE.Window.renderOffset.y = 0;\n            CORE.Window.currentFbo.width = winW;\n            CORE.Window.currentFbo.height = winH;\n            CORE.Window.screenScale = MatrixIdentity();\n            ANativeWindow_setBuffersGeometry(platform.app->window, winW, winH, chess3dWindowFormat);\n            SetupViewport(winW, winH);\n            TRACELOG(LOG_INFO, \"DISPLAY: Window resized by OS to %ix%i, sizes and viewport updated\", winW, winH);\n        }\n    }\n}"
    _chess3d_rc "${_chess3d_rc}")

  string(FIND "${_chess3d_rc}" "SetupViewport(winW, winH);" _ok)
  if(_ok EQUAL -1)
    message(FATAL_ERROR "chess3d raylib-Fix: Einsetzen fehlgeschlagen")
  endif()
  file(WRITE "${_rcore_android}" "${_chess3d_rc}")
  message(STATUS "chess3d: raylib-Android-Resize-Fix eingespielt")
endif()
