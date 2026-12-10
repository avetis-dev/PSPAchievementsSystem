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
        "en": "First syncing offline play ({n} recording(s)), then loading the current game.",
        "pt": "Primeiro sincronizando o jogo offline ({n} gravação(ões)), depois carregando o jogo atual.",
        "es": "Primero sincronizo el juego sin conexión ({n} grabación(es)) y luego cargo el juego actual.",
        "ru": "Сначала синхронизирую офлайн-игру (записей: {n}), потом загружу текущую.",
    },
    "sync_game": {
        "en": "Syncing offline play: {title}",
        "pt": "Sincronizando o jogo offline: {title}",
        "es": "Sincronizando el juego sin conexión: {title}",
        "ru": "Синхронизирую офлайн-игру: {title}",
    },
    "sync_done": {
        "en": "{title}: offline play synced, {n} achievement(s).",
        "pt": "{title}: jogo offline sincronizado, {n} conquista(s).",
        "es": "{title}: juego sin conexión sincronizado, {n} logro(s).",
        "ru": "{title}: офлайн-игра синхронизирована, достижений {n}.",
    },
    # ---- the Windows app's window
    "win_running": {
        "en": "Running. Plug in the PSP with a USB cable and start a game.",
        "pt": "Funcionando. Conecte o PSP pelo cabo USB e inicie um jogo.",
        "es": "Funcionando. Conecta la PSP con el cable USB e inicia un juego.",
        "ru": "Работает. Подключи PSP кабелем USB и запусти игру.",
    },
    "win_waiting_psp": {
        "en": "Waiting for the PSP...",
        "pt": "Aguardando o PSP...",
        "es": "Esperando la PSP...",
        "ru": "Жду PSP...",
    },
    "btn_log": {"en": "Log", "pt": "Registro", "es": "Registro", "ru": "Журнал"},
    "btn_test": {"en": "Test notification", "pt": "Testar notificação", "es": "Probar notificación", "ru": "Тест уведомления"},
    "btn_client": {"en": "xeRAbora page", "pt": "Página do xeRAbora", "es": "Página de xeRAbora", "ru": "Страница xeRAbora"},
    "btn_stop": {"en": "Stop", "pt": "Parar", "es": "Detener", "ru": "Остановить"},
    "win_no_usb": {
        "en": "usbhostfs_pc.exe is missing next to this program. Unzip the whole archive again.",
        "pt": "O usbhostfs_pc.exe não está ao lado deste programa. Descompacte o arquivo inteiro de novo.",
        "es": "Falta usbhostfs_pc.exe junto a este programa. Descomprime el archivo completo otra vez.",
        "ru": "Рядом с программой нет usbhostfs_pc.exe. Распакуй архив целиком ещё раз.",
    },
    "win_no_client": {
        "en": "xerabora.exe was not found. Download it from the xeRAbora releases and put it next to this program or into Downloads, then start the program again.",
        "pt": "O xerabora.exe não foi encontrado. Baixe-o nas versões do xeRAbora e coloque-o ao lado deste programa ou em Downloads; depois abra o programa de novo.",
        "es": "No se encontró xerabora.exe. Descárgalo de las versiones de xeRAbora y ponlo junto a este programa o en Descargas; luego abre el programa otra vez.",
        "ru": "Не найден xerabora.exe. Скачай его из выпусков xeRAbora и положи рядом с программой или в Загрузки, потом запусти программу снова.",
    },
    "win_driver_hint": {
        "en": "PSP not found over USB? Install its driver once with Zadig: see \"Windows: the USB driver\" in the guide.",
        "pt": "O PSP não aparece pelo USB? Instale o driver uma vez com o Zadig: veja \"Windows: the USB driver\" no guia.",
        "es": "¿La PSP no aparece por USB? Instala su driver una vez con Zadig: mira \"Windows: the USB driver\" en la guía.",
        "ru": "PSP не видна по USB? Один раз установи драйвер через Zadig: раздел «Windows: the USB driver» в инструкции.",
    },
    "win_usb_stopped": {
        "en": "The USB link stopped. Details: logs\\usbhostfs.log",
        "pt": "A conexão USB parou. Detalhes: logs\\usbhostfs.log",
        "es": "La conexión USB se detuvo. Detalles: logs\\usbhostfs.log",
        "ru": "USB-связь остановилась. Подробности: logs\\usbhostfs.log",
    },
}

_LANG = "en"


def detect():
    """The computer's display language, if we speak it (else English)."""
    if os.name == "nt":
        try:
            import ctypes
            primary = ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3FF
            return {0x09: "en", 0x16: "pt", 0x0A: "es", 0x19: "ru"}.get(primary, "en")
        except Exception:  # noqa: BLE001
            return "en"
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
