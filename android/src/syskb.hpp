#pragma once
// Systemtastatur-Bruecke (nur Android, nur android/src).
// Java (ChessActivity) haelt ein unsichtbares EditText als IME-Ziel;
// die Engine bekommt den Volltext per JNI (Vollabgleich vertraegt
// Autokorrektur/Swipe). Aufruf aus dem Render-Thread, ein Aufruf pro Frame.
#include <string>

namespace syskb {
// Hält das Feld `field` mit der Systemtastatur synchron.
// tag: stabile Kennung des aktiven Eingabefelds ("" = keine Eingabe -> hide).
// Gibt true zurueck, wenn sich `field` durch Tastatureingabe geaendert hat.
bool sync(const std::string& tag, std::string& field, int maxLen, bool digits, const std::string& hint);
void hide();
// Enter/Done seit letztem sync gedrueckt? (konsumierend)
bool donePressed();
// Breadcrumb der letzten Sitzung (Absturzstelle ohne ADB sichtbar machen).
std::string startupNote();
}  // namespace syskb
