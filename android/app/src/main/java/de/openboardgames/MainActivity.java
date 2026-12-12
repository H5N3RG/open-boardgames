package de.openboardgames;

import android.app.NativeActivity;
import android.content.Intent;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;

/**
 * Huelle um die native Anwendung (src/, raylib). Sie liefert, was eine
 * NativeActivity allein nicht kann: Texteingabe ueber die Bildschirmtastatur
 * und den Vordergrunddienst fuer Netzwerkpartien. Gegenstueck auf der nativen
 * Seite ist src/shell/platform_android.cpp.
 *
 * Tastatur: Ein unsichtbares EditText ist das Ziel der Tastatur; bei jeder
 * Aenderung geht dessen ganzer Inhalt an die native Seite (nativeOnText),
 * "Fertig" meldet nativeOnDone.
 */
public class MainActivity extends NativeActivity {
    public String systemLanguage() { return java.util.Locale.getDefault().getLanguage(); }
    // NativeActivity laedt die Bibliothek nur fuer ihren Einstiegspunkt; die
    // native-Methoden dieser Klasse brauchen zusaetzlich loadLibrary.
    static {
        System.loadLibrary("openboardgames");
    }

    private EditText imeField;
    private boolean updating = false;
    private String lastSent = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // Bildschirm anlassen: Beim Nachdenken ueber einen Zug wird nichts beruehrt.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        imeField = new EditText(this);
        imeField.setBackgroundColor(0x00000000);
        imeField.setCursorVisible(false);
        imeField.setSingleLine(true);
        imeField.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        addContentView(imeField, new FrameLayout.LayoutParams(2, 2));
        imeField.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override
            public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override
            public void afterTextChanged(Editable s) {
                if (updating) return;
                String text = s.toString();
                if (text.equals(lastSent)) return;
                lastSent = text;
                nativeOnText(text);
            }
        });
        imeField.setOnEditorActionListener((view, actionId, event) -> {
            if (actionId != EditorInfo.IME_ACTION_DONE) return false;
            nativeOnDone();
            return true;
        });
    }

    /** Tastatur fuer ein Textfeld oeffnen; Aufruf aus dem nativen Thread. */
    public void showKeyboard(final String current, final int maxLength, final boolean digitsOnly, final String hint) {
        runOnUiThread(() -> {
            updating = true;
            imeField.setInputType(digitsOnly
                    ? InputType.TYPE_CLASS_NUMBER
                    : InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
            imeField.setFilters(new InputFilter[] {new InputFilter.LengthFilter(maxLength)});
            imeField.setHint(hint);
            imeField.setText(current);
            imeField.setSelection(imeField.length());
            lastSent = imeField.getText().toString();
            updating = false;
            imeField.requestFocus();
            InputMethodManager imm = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
            if (imm != null) {
                imm.restartInput(imeField);
                imm.showSoftInput(imeField, 0);
            }
        });
    }

    /** Tastatur schliessen; Aufruf aus dem nativen Thread. */
    public void hideKeyboard() {
        runOnUiThread(() -> {
            InputMethodManager imm = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
            if (imm != null) imm.hideSoftInputFromWindow(imeField.getWindowToken(), 0);
            imeField.clearFocus();
        });
    }

    /** Netzwerkpartie im Hintergrund am Leben halten. */
    public void startGameService() {
        runOnUiThread(() -> {
            try {
                startForegroundService(new Intent(this, GameService.class));
            } catch (RuntimeException e) {
                // Start aus dem Hintergrund untersagt: dann ruht die Partie mit der App.
            }
        });
    }

    public void stopGameService() {
        runOnUiThread(() -> stopService(new Intent(this, GameService.class)));
    }

    private native void nativeOnText(String text);
    private native void nativeOnDone();
}
