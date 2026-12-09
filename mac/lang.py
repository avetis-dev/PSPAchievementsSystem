"""
Texts the player sees in macOS notifications, in English, Brazilian
Portuguese, Spanish and Russian (the languages of xeRAbora, plus Russian).
The log (bridge.log) stays in English: it goes into bug reports.

    tr("unlocked_title")
    tr("game_found", title="Silent Hill")
"""
import os
import subprocess

LANGS = ("en", "pt", "es", "ru")

STRINGS = {
    "unlocked_title": {
        "en": "🏆 Achievement unlocked!",
        "pt": "🏆 Conquista desbloqueada!",
        "es": "🏆 ¡Logro desbloqueado!",
        "ru": "🏆 Достижение открыто!",
    },
    "client_silent": {
        "en": "The xeRAbora client does not answer. Is it running?",
        "pt": "O cliente xeRAbora não responde. Ele está aberto?",
        "es": "El cliente xeRAbora no responde. ¿Está abierto?",
        "ru": "Клиент xeRAbora не отвечает. Он запущен?",
    },
    "game_unknown": {
        "en": "{title}: RetroAchievements does not know this version of the game.",
        "pt": "{title}: o RetroAchievements não conhece esta versão do jogo.",
        "es": "{title}: RetroAchievements no conoce esta versión del juego.",
        "ru": "{title}: RetroAchievements не знает эту версию игры.",
    },
    "psp_connected": {
        "en": "PSP connected: {title}",
        "pt": "PSP conectado: {title}",
        "es": "PSP conectada: {title}",
        "ru": "PSP подключена: {title}",
    },
    "game_ready": {
        "en": "{title}: achievements are on. Have fun!",
        "pt": "{title}: conquistas ativas. Bom jogo!",
        "es": "{title}: logros activos. ¡A jugar!",
        "ru": "{title}: достижения работают. Играй!",
    },
    "outside_ram": {
        "en": "Warning: {n} addresses lie outside the PSP's main memory; some achievements may not work.",
        "pt": "Atenção: {n} endereços ficam fora da memória principal do PSP; algumas conquistas podem não funcionar.",
        "es": "Atención: {n} direcciones están fuera de la memoria principal de la PSP; algunos logros pueden no funcionar.",
        "ru": "Внимание: {n} адресов вне основной памяти PSP, часть достижений может не работать.",
    },
    "sync_start": {
        "en": "Syncing offline play: {n} recording(s)...",
        "pt": "Sincronizando o jogo offline: {n} gravação(ões)...",
        "es": "Sincronizando el juego sin conexión: {n} grabación(es)...",
        "ru": "Синхронизирую офлайн-игру: записей {n}...",
    },
    "sync_done": {
        "en": "Offline play synced: {n} achievement(s).",
        "pt": "Jogo offline sincronizado: {n} conquista(s).",
        "es": "Juego sin conexión sincronizado: {n} logro(s).",
        "ru": "Офлайн-игра синхронизирована: достижений {n}.",
    },
}

_LANG = "en"


def detect():
    """The Mac's first preferred language, if we speak it."""
    try:
        out = subprocess.run(["defaults", "read", "-g", "AppleLanguages"],
                             capture_output=True, text=True, timeout=3).stdout
        for line in out.splitlines():
            code = line.strip().strip('",()').lower()[:2]
            if code:
                return code if code in LANGS else "en"
    except (OSError, subprocess.SubprocessError):
        pass
    code = (os.environ.get("LANG") or "en")[:2].lower()
    return code if code in LANGS else "en"


def set_lang(code):
    global _LANG
    code = (code or "").lower()[:2]
    _LANG = code if code in LANGS else detect()


def tr(key, **kw):
    texts = STRINGS.get(key, {})
    text = texts.get(_LANG) or texts.get("en") or key
    return text.format(**kw) if kw else text
