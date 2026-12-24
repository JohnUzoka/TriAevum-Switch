"""es-ES translations and ``config/ui_language`` preference for Forge's GUI.

The preference lives in ``<data_root>/config/ui_language`` and contains exactly
``en`` or ``es-ES`` followed by a newline, matching ``oot3d_ui_language.h``.
Missing, unreadable or invalid content falls back to English without touching
the file. The language is applied once at start-up; a change saved from the
Interface language combo applies on the next Forge start.
"""

from __future__ import annotations

from pathlib import Path

try:
    from .common import atomic_write_bytes
except ImportError:
    from common import atomic_write_bytes

CONFIG_NAME = "ui_language"
ENGLISH = "en"
SPANISH_SPAIN = "es-ES"
LANGUAGE_CODES = (ENGLISH, SPANISH_SPAIN)
DISPLAY_NAMES = {
    ENGLISH: "English",
    SPANISH_SPAIN: "Español (España)",
}

# Exact English visible text -> es-ES. The keys match the English literals in
# forge_gui.py; unknown keys fall back to English. Dynamic strings use full
# ``str.format`` templates whose placeholders keep the same order in Spanish.
ES_ES = {
    '3DS image': 'Imagen 3DS',
    'Adapting this ROM for the existing title module (no compilation)...': 'Adaptando esta ROM al módulo de título existente (sin compilación)...',
    'An activation was interrupted; run Forge again before playing': 'Se interrumpió una activación; vuelve a ejecutar Forge antes de jugar',
    'Available after ROM preparation': 'Disponible tras preparar la ROM',
    'Browse...': 'Examinar...',
    'CCI image': 'Imagen CCI',
    'Cannot launch the installed title: ': 'No se puede iniciar el título instalado: ',
    'Cannot launch the installed title: {error}': 'No se puede iniciar el título instalado: {error}',
    'Cannot read game language settings: ': 'No se pueden leer los ajustes de idioma del juego: ',
    'Cannot read game language settings: {error}': 'No se pueden leer los ajustes de idioma del juego: {error}',
    'Checking the local installation...': 'Comprobando la instalación local...',
    'Checking the playable runtime and precompiled title catalog...': 'Comprobando el entorno de ejecución jugable y el catálogo de títulos precompilados...',
    'Decrypted ROM': 'ROM descifrada',
    'Extracting native title data from the decrypted ROM...': 'Extrayendo los datos nativos del título de la ROM descifrada...',
    'Forge installation worker exited without a result (': 'El proceso de instalación de Forge terminó sin un resultado (',
    'Forge installation worker exited without a result ({code})': 'El proceso de instalación de Forge terminó sin un resultado ({code})',
    'Forge installation worker failed after reporting success (': 'El proceso de instalación de Forge falló tras informar de un éxito (',
    'Forge installation worker failed after reporting success ({code})': 'El proceso de instalación de Forge falló tras informar de un éxito ({code})',
    'Game language': 'Idioma del juego',
    'Game language saved. Applies on the next full game start.': 'Idioma del juego guardado. Se aplicará en el próximo inicio completo del juego.',
    'Identifying and verifying the supported game revision...': 'Identificando y verificando la revisión del juego compatible...',
    'Installing the verified precompiled title...': 'Instalando el título precompilado verificado...',
    'Interface language': 'Idioma de la interfaz',
    'Interface language saved. Applies on the next Forge start.': 'Idioma de la interfaz guardado. Se aplicará en el próximo inicio de Forge.',
    'Launch game': 'Iniciar juego',
    'Minimal guided desktop frontend for TriAevum Forge.': 'Interfaz de escritorio mínima y guiada para TriAevum Forge.',
    'Nintendo 3DS ROM': 'ROM de Nintendo 3DS',
    'No active title is installed. Select a decrypted ROM.': 'No hay ningún título activo instalado. Selecciona una ROM descifrada.',
    'No valid active title in the selected data folder; run Forge first': 'No hay ningún título activo válido en la carpeta de datos seleccionada; ejecuta Forge primero',
    'Prepare and install': 'Preparar e instalar',
    'Preparing the private local title index...': 'Preparando el índice local privado de títulos...',
    'Private generated data: ': 'Datos privados generados: ',
    'Private generated data: {path}': 'Datos privados generados: {path}',
    'Ready to play: ': 'Listo para jugar: ',
    'Ready to play: {recipe_id}\n{directory}': 'Listo para jugar: {recipe_id}\n{directory}',
    'Select a decrypted .3ds or .cci ROM': 'Selecciona una ROM .3ds o .cci descifrada',
    'Select extracted title data': 'Selecciona los datos del título extraídos',
    'Select your own decrypted Nintendo 3DS cartridge image. Forge accepts .3ds and .cci ROMs, extracts the required native data, and does not handle encryption keys. You can also select a folder containing decompressed code.bin, exheader.bin and romfs.bin.\n\nForge will download the official TopScreen package and install its modified HUD and menu textures for correct single-screen functionality. Internet access is needed unless a verified local copy is already available.': 'Selecciona tu propia imagen de cartucho de Nintendo 3DS descifrada. Forge acepta ROM .3ds y .cci, extrae los datos nativos necesarios y no gestiona claves de cifrado. También puedes seleccionar una carpeta que contenga code.bin, exheader.bin y romfs.bin descomprimidos.\n\nForge descargará el paquete oficial TopScreen e instalará sus texturas de HUD y de menú modificadas para que la funcionalidad de pantalla única sea correcta. Se necesita acceso a internet a menos que ya haya una copia local verificada disponible.',
    'Starting title preparation...': 'Iniciando la preparación del título...',
    'The active title has no playable runtime receipt': 'El título activo no tiene comprobante de ejecución jugable',
    'The title is ready to play.': 'El título está listo para jugar.',
    'The title is ready. You can launch TriAevum — Echoes of Time now.': 'El título está listo. Ya puedes iniciar TriAevum — Echoes of Time.',
    'Title preparation failed.': 'La preparación del título ha fallado.',
    'Title preparation is still running. Close Forge?': 'La preparación del título sigue en curso. ¿Cerrar Forge?',
    'TriAevum Forge': 'TriAevum Forge',
    'TriAevum Forge GUI failed: ': 'La interfaz gráfica de TriAevum Forge ha fallado: ',
    'TriAevum Forge GUI failed: {error}': 'La interfaz gráfica de TriAevum Forge ha fallado: {error}',
    'TriAevum Forge GUI is unavailable: ': 'La interfaz gráfica de TriAevum Forge no está disponible: ',
    'TriAevum Forge GUI is unavailable: {error}': 'La interfaz gráfica de TriAevum Forge no está disponible: {error}',
    'TriAevum Forge — Echoes of Time': 'TriAevum Forge — Echoes of Time',
    'TriAevum runtime is missing: ': 'Falta el entorno de ejecución de TriAevum: ',
    'TriAevum runtime is missing: {executable}': 'Falta el entorno de ejecución de TriAevum: {executable}',
    'Use extracted data...': 'Usar datos extraídos...',
    'no supported title revisions are available': 'no hay revisiones de título compatibles disponibles',
    'supported-revision recipe list is malformed': 'la lista de recetas de revisiones compatibles tiene un formato incorrecto',
    'the decrypted ROM does not match any supported game revision (program ID ': 'la ROM descifrada no coincide con ninguna revisión de juego compatible (ID de programa ',
    'the decrypted ROM does not match any supported game revision (program ID {program_id:016X})': 'la ROM descifrada no coincide con ninguna revisión de juego compatible (ID de programa {program_id:016X})',
    'the decrypted ROM matches multiple revision recipes': 'la ROM descifrada coincide con varias recetas de revisión',
    'unsupported supported-revision recipe format': 'formato de receta de revisiones compatibles no admitido',
}

_language = ENGLISH


def display_name(code: str) -> str:
    """Autonym displayed in the Interface language combo."""
    return DISPLAY_NAMES.get(code, DISPLAY_NAMES[ENGLISH])


def tr(text: str) -> str:
    """Translate visible English text; English/default returns it unchanged."""
    if _language == SPANISH_SPAIN:
        return ES_ES.get(text, text)
    return text


def set_language(code: str) -> None:
    global _language
    _language = code if code in LANGUAGE_CODES else ENGLISH


def current_language() -> str:
    return _language


def config_path(data_root: Path) -> Path:
    return data_root / "config" / CONFIG_NAME


def parse_language(text: str) -> str:
    """Parse ``en``/``es-ES`` with surrounding whitespace; anything else is English."""
    code = text.strip(" \t\r\n")
    return code if code in LANGUAGE_CODES else ENGLISH


def read_preference(data_root: Path) -> str:
    """Read the persisted code; missing, unreadable or invalid -> English (file untouched)."""
    try:
        return parse_language(config_path(data_root).read_text(encoding="utf-8"))
    except (OSError, UnicodeError):
        return ENGLISH


def write_preference(data_root: Path, code: str) -> None:
    """Atomically write exactly ``en\\n`` or ``es-ES\\n``."""
    if code not in LANGUAGE_CODES:
        raise ValueError(f"unsupported UI language code: {code}")
    atomic_write_bytes(config_path(data_root), (code + "\n").encode("utf-8"))


def apply_preference(data_root: Path) -> str:
    """Read the preference and apply it to this process; returns the code."""
    code = read_preference(data_root)
    set_language(code)
    return code
