# raylib-5.5-Android: Zurueck-Taste als ESC einreihen statt schlucken.
#
# Problem: rcore_android.c frisst AKEYCODE_BACK/AKEYCODE_MENU kommentarlos
# ("just do nothing"), d.h. IsKeyPressed(KEY_ESCAPE) feuert auf dem Geraet
# nie und das Pause-Menue ist waehrend der Partie nicht erreichbar
# (Desktop: Esc). OS-Default (return 0) wuerde die Activity beenden.
#
# Fix: BACK als KEY_ESCAPE in die normale Tastatur-Queue einreihen
# (DOWN -> pressed+queue, UP -> release). MENU bleibt geschluckt
# (gibt es auf moderner Gestennavigation praktisch nicht mehr).
# Idempotent (Marker-Guard). Betrifft nur rcore_android.c.
set(_rcore_android "${raylib_SOURCE_DIR}/src/platforms/rcore_android.c")
file(READ "${_rcore_android}" _chess3d_kb)
string(FIND "${_chess3d_kb}" "chess3dBackAsEscape" _chess3d_patched)

if(_chess3d_patched EQUAL -1)
  set(_a1 "        else if ((keycode == AKEYCODE_BACK) || (keycode == AKEYCODE_MENU))\n        {\n            // Eat BACK_BUTTON and AKEYCODE_MENU, just do nothing... and don't let to be handled by OS!\n            return 1;\n        }")
  string(FIND "${_chess3d_kb}" "${_a1}" _p)
  if(_p EQUAL -1)
    message(FATAL_ERROR "chess3d raylib-Fix: Back-Anker fehlt (unerwartete raylib-Version?)")
  endif()
  string(REPLACE "${_a1}"
    "        else if (keycode == AKEYCODE_BACK)\n        {\n            // chess3dBackAsEscape: Zurueck-Taste oeffnet das Pause-Menue\n            // (als ESC), statt die App zu verlassen.\n            if (AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_DOWN)\n            {\n                CORE.Input.Keyboard.currentKeyState[KEY_ESCAPE] = 1;\n                if (CORE.Input.Keyboard.keyPressedQueueCount < MAX_KEY_PRESSED_QUEUE)\n                {\n                    CORE.Input.Keyboard.keyPressedQueue[CORE.Input.Keyboard.keyPressedQueueCount] = KEY_ESCAPE;\n                    CORE.Input.Keyboard.keyPressedQueueCount++;\n                }\n            }\n            else if (AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_UP) CORE.Input.Keyboard.currentKeyState[KEY_ESCAPE] = 0;\n            return 1;\n        }\n        else if (keycode == AKEYCODE_MENU)\n        {\n            // Eat AKEYCODE_MENU, just do nothing... and don't let to be handled by OS!\n            return 1;\n        }"
    _chess3d_kb "${_chess3d_kb}")

  string(FIND "${_chess3d_kb}" "chess3dBackAsEscape" _ok)
  if(_ok EQUAL -1)
    message(FATAL_ERROR "chess3d raylib-Fix: Back-Einsetzen fehlgeschlagen")
  endif()
  file(WRITE "${_rcore_android}" "${_chess3d_kb}")
  message(STATUS "chess3d: raylib-Android-Back-als-ESC-Fix eingespielt")
endif()
