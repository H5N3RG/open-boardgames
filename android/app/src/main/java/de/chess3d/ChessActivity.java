package de.chess3d;

import android.app.NativeActivity;
import android.content.Intent;
import android.os.Bundle;
import android.view.WindowManager;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;

/**
 * NativeActivity mit Systemtastatur-Anbindung.
 *
 * Die C++-Engine (raylib) bekommt Tastatureingaben nicht mit, weil
 * NativeActivity keine InputConnection anbietet. Daher hält diese Activity
 * ein unsichtbares EditText als IME-Ziel vor: Die Systemtastatur schreibt
 * dorthin, ein TextWatcher meldet den kompletten Inhalt per JNI an die
 * Engine (Vollabgleich verträgt auch Autokorrektur/Swipe).
 *
 * Protokoll Richtung Engine: nativeOnText(String) bei jeder Änderung,
 * nativeOnDone() bei IME_ACTION_DONE. Richtung Engine->hier: show/hide.
 */
public class ChessActivity extends NativeActivity {
    // WICHTIG: NativeActivity lädt libchess3d nur per dlopen für den
    // glue-Entrypoint. Java-`native`-Methoden (nativeOnText/nativeOnDone)
    // brauchen zusätzlich loadLibrary in der Activity, sonst wirft jeder
    // Tastatur-Event UnsatisfiedLinkError (Text kommt nie an, Enter tot).
    static {
        System.loadLibrary("chess3d");
    }

    private EditText imeField;
    private boolean updating = false;
    private String lastSent = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // Display während der Partie anlassen: kein Sleep -> keine
        // Hintergrundpause mitten im Zug (Netzwerk-Uhr läuft weiter).
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        imeField = new EditText(this);
        imeField.setBackgroundColor(0x00000000);
        imeField.setCursorVisible(false);
        imeField.setSingleLine(true);
        imeField.setImeOptions(EditorInfo.IME_ACTION_DONE);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(2, 2);
        addContentView(imeField, lp);
        imeField.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override
            public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override
            public void afterTextChanged(Editable s) {
                if (updating) return;
                String t = s.toString();
                if (!t.equals(lastSent)) {
                    lastSent = t;
                    try {
                        nativeOnText(t);
                    } catch (UnsatisfiedLinkError e) {
                        // Native-Lib ohne JNI-Gegenstueck: Eingabe verwerfen statt crashen.
                    }
                }
            }
        });
        imeField.setOnEditorActionListener((v, actionId, event) -> {
            if (actionId == EditorInfo.IME_ACTION_DONE) {
                try {
                    nativeOnDone();
                } catch (UnsatisfiedLinkError e) {
                    // s.o.
                }
                return true;
            }
            return false;
        });
    }

    /** Tastatur für ein Textfeld öffnen (UI-Thread-sicher). */
    public void showKeyboard(final String current, final boolean digits, final String hint) {
        runOnUiThread(() -> {
            updating = true;
            imeField.setInputType(digits
                    ? InputType.TYPE_CLASS_NUMBER
                    : InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_NORMAL);
            imeField.setHint(hint);
            imeField.setText(current);
            imeField.setSelection(current.length());
            lastSent = current;
            updating = false;
            imeField.requestFocus();
            InputMethodManager imm = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
            if (imm != null) {
                imm.restartInput(imeField);
                imm.showSoftInput(imeField, 0);
            }
        });
    }

    /** Tastatur schließen (UI-Thread-sicher). */
    public void hideKeyboard() {
        runOnUiThread(() -> {
            InputMethodManager imm = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
            if (imm != null) imm.hideSoftInputFromWindow(imeField.getWindowToken(), 0);
            imeField.clearFocus();
        });
    }

    /** Netzwerkpartie im Hintergrund am Leben halten (Foreground-Service). */
    public void startGameService() {
        runOnUiThread(() -> {
            try {
                startForegroundService(new Intent(this, GameService.class));
            } catch (Exception e) {
                // Start aus dem Hintergrund geblockt -> Engine-Karenz greift.
            }
        });
    }

    /** Hintergrund-Halten beenden. */
    public void stopGameService() {
        runOnUiThread(() -> {
            try {
                stopService(new Intent(this, GameService.class));
            } catch (Exception e) {
                // Nichts zu stoppen.
            }
        });
    }

    public native void nativeOnText(String text);
    public native void nativeOnDone();
}
