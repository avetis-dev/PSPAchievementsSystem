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
    "btn_install": {"en": "Install on PSP", "pt": "Instalar no PSP", "es": "Instalar en la PSP", "ru": "Установить на PSP"},
    "inst_connect": {
        "en": "No PSP found.\n\nConnect the PSP with the USB cable and open Settings → USB Connection on it, wait until its memory stick shows up on the computer, then press the button again.",
        "pt": "Nenhum PSP encontrado.\n\nConecte o PSP pelo cabo USB e abra Configurações → Conexão USB nele, espere o cartão de memória aparecer no computador e aperte o botão de novo.",
        "es": "No se encontró ninguna PSP.\n\nConecta la PSP con el cable USB y abre Ajustes → Conexión USB en ella, espera a que su tarjeta de memoria aparezca en el ordenador y pulsa el botón otra vez.",
        "ru": "PSP не найдена.\n\nПодключи PSP кабелем USB и открой на ней «Настройки → USB-соединение», дождись, пока карта памяти появится на компьютере, и нажми кнопку ещё раз.",
    },
    "inst_pick": {
        "en": "Put the PSP in USB mode (Settings → USB Connection), choose your PSP below and press Install. It copies the plugin to SEPLUGINS/pspforxerabora and adds its lines to SEPLUGINS/PLUGINS.TXT (a backup is kept).",
        "pt": "Coloque o PSP no modo USB (Configurações → Conexão USB), escolha o seu PSP abaixo e aperte Instalar. O plugin é copiado para SEPLUGINS/pspforxerabora e as linhas são adicionadas em SEPLUGINS/PLUGINS.TXT (uma cópia de segurança é guardada).",
        "es": "Pon la PSP en modo USB (Ajustes → Conexión USB), elige tu PSP abajo y pulsa Instalar. Copia el plugin en SEPLUGINS/pspforxerabora y añade sus líneas a SEPLUGINS/PLUGINS.TXT (se guarda una copia de seguridad).",
        "ru": "Включи на PSP USB-режим («Настройки → USB-соединение»), выбери свою PSP в списке и нажми «Установить». Плагин будет скопирован в SEPLUGINS/pspforxerabora, а его строки добавлены в SEPLUGINS/PLUGINS.TXT (резервная копия сохранится).",
    },
    "inst_none": {
        "en": "No PSP found yet: put it in USB mode, wait a few seconds and press Refresh.",
        "pt": "Nenhum PSP encontrado ainda: coloque-o no modo USB, espere alguns segundos e aperte Atualizar.",
        "es": "Aún no se encontró ninguna PSP: ponla en modo USB, espera unos segundos y pulsa Actualizar.",
        "ru": "PSP пока не найдена: включи USB-режим, подожди несколько секунд и нажми «Обновить».",
    },
    "inst_refresh": {"en": "Refresh", "pt": "Atualizar", "es": "Actualizar", "ru": "Обновить"},
    "inst_confirm": {
        "en": "Install the plugin on the PSP memory stick {drive}?\n\nIt copies the plugin to SEPLUGINS/pspforxerabora and adds its lines to SEPLUGINS/PLUGINS.TXT (a backup is kept).",
        "pt": "Instalar o plugin no cartão de memória do PSP {drive}?\n\nEle copia o plugin para SEPLUGINS/pspforxerabora e adiciona as linhas em SEPLUGINS/PLUGINS.TXT (uma cópia de segurança é guardada).",
        "es": "¿Instalar el plugin en la tarjeta de memoria de la PSP {drive}?\n\nCopia el plugin en SEPLUGINS/pspforxerabora y añade sus líneas a SEPLUGINS/PLUGINS.TXT (se guarda una copia de seguridad).",
        "ru": "Установить плагин на карту памяти PSP {drive}?\n\nПлагин будет скопирован в SEPLUGINS/pspforxerabora, а его строки добавлены в SEPLUGINS/PLUGINS.TXT (резервная копия сохранится).",
    },
    "inst_xmb": {
        "en": "Also add your achievements to the PSP's menu (XMB)?\n\nA new Achievements item in the Game column shows all your games and achievements.\n\nIt needs ARK firmware and is new: so far it was tested on a PSP-3000 with ARK-5. If the PSP does not start normally afterwards, hold START while turning it on, then install again and answer No.",
        "pt": "Adicionar também as conquistas ao menu do PSP (XMB)?\n\nUm novo item Achievements na coluna Jogo mostra todos os seus jogos e conquistas.\n\nPrecisa do firmware ARK e é novidade: até agora foi testado em um PSP-3000 com ARK-5. Se depois o PSP não iniciar normalmente, segure START ao ligá-lo, instale de novo e responda Não.",
        "es": "¿Añadir también tus logros al menú de la PSP (XMB)?\n\nUn nuevo elemento Achievements en la columna Juego muestra todos tus juegos y logros.\n\nNecesita el firmware ARK y es nuevo: hasta ahora se probó en una PSP-3000 con ARK-5. Si después la PSP no arranca bien, mantén START al encenderla, instala otra vez y responde No.",
        "ru": "Добавить достижения и в меню PSP (XMB)?\n\nВ колонке «Игра» появится пункт Achievements: все твои игры и достижения.\n\nНужна прошивка ARK. Это новинка: пока она проверена на PSP-3000 с ARK-5. Если после этого PSP не включится как обычно, держи START при включении, потом установи ещё раз и ответь «Нет».",
    },
    "inst_ok": {
        "en": "Installed! Now eject the PSP safely, leave USB mode and restart the PSP. Then start a game.",
        "pt": "Instalado! Agora ejete o PSP com segurança, saia do modo USB e reinicie o PSP. Depois inicie um jogo.",
        "es": "¡Instalado! Ahora expulsa la PSP de forma segura, sal del modo USB y reinicia la PSP. Después inicia un juego.",
        "ru": "Установлено! Теперь безопасно извлеки PSP, выйди из USB-режима и перезапусти PSP. Потом запусти игру.",
    },
    "inst_fail": {
        "en": "The installation did not finish:",
        "pt": "A instalação não terminou:",
        "es": "La instalación no terminó:",
        "ru": "Установка не завершилась:",
    },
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
        "en": "PSP not found over USB? Windows sets up its driver by itself the first time; if it does not, see \"The app runs but the PSP is never found\" in Troubleshooting.",
        "pt": "O PSP não aparece pelo USB? O Windows instala o driver sozinho na primeira vez; se não instalar, veja \"The app runs but the PSP is never found\" no Troubleshooting.",
        "es": "¿La PSP no aparece por USB? Windows instala su driver solo la primera vez; si no, mira \"The app runs but the PSP is never found\" en Troubleshooting.",
        "ru": "PSP не видна по USB? Windows сама ставит драйвер при первом подключении; если нет, смотри «The app runs but the PSP is never found» в Troubleshooting.",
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
