.pragma library

// Login screen translations. I18n.tr("English text") returns the text in the
// language chosen in Settings -> Login Manager, or the English text.

var dicts = {
    ru: {
        "Enter Password": "Введите пароль",
        "Enter your password to unlock": "Введите пароль для разблокировки",
        "Incorrect password": "Неверный пароль",
        "Sleep": "Спящий режим",
        "Restart": "Перезагрузка",
        "Shut Down": "Выключение",
        "Caps Lock is on": "Включён Caps Lock"
    },
    de: {
        "Enter Password": "Passwort eingeben",
        "Enter your password to unlock": "Gib dein Passwort ein, um zu entsperren",
        "Incorrect password": "Falsches Passwort",
        "Sleep": "Ruhezustand",
        "Restart": "Neu starten",
        "Shut Down": "Ausschalten",
        "Caps Lock is on": "Caps Lock ist aktiv"
    },
    es: {
        "Enter Password": "Introduce la contraseña",
        "Enter your password to unlock": "Introduce tu contraseña para desbloquear",
        "Incorrect password": "Contraseña incorrecta",
        "Sleep": "Suspender",
        "Restart": "Reiniciar",
        "Shut Down": "Apagar",
        "Caps Lock is on": "Bloq Mayús está activado"
    }
};

var chosen = "auto";

function setLanguage(lang) {
    chosen = (lang && lang !== "null" && lang !== "auto") ? String(lang) : "auto";
}

function code() {
    if (chosen !== "auto")
        return String(chosen).split("_")[0].split("-")[0];
    var sys = (typeof Qt.uiLanguage !== "undefined" && Qt.uiLanguage) ? Qt.uiLanguage : String(Qt.locale().name || "en");
    return String(sys).split("_")[0].split("-")[0];
}

function tr(text) {
    var d = dicts[code()];
    if (!d || typeof text !== "string")
        return text;
    var t = d[text];
    return t !== undefined ? t : text;
}

function locale() {
    if (chosen !== "auto")
        return Qt.locale(String(chosen));
    return Qt.locale();
}
