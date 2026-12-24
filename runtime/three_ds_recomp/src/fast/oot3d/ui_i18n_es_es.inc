// es-ES translations for the port's own UI, keyed by the visible English text.
// Sorted by English key (byte order) for std::lower_bound in ui_i18n.cpp.
// The syntax (##/###id suffix, printf placeholders and their order) must
// match the English key. This is the small example table for the
// infrastructure commit; the full inventory table is added with the UI
// translation commits.
constexpr Entry kEntries[] = {
    {"Cancel", "Cancelar"},
    {"Could not write config/%s.", "No se pudo escribir config/%s."},
    {"Enabled##freecam", "Activado##freecam"},
    {"Interface language", "Idioma de la interfaz"},
    {"Restart required.", "Es necesario reiniciar."},
};
