#include "I18n.h"

#include <cstring>
#include <unordered_map>

namespace {

UiLanguage g_language = UiLanguage::Spanish;

struct TranslationEntry {
	const char *english;
	const char *spanish;
};

// English strings are the keys used by Tr() all over the UI. Keep this table
// free of duplicate English keys (tests/library/check_i18n.py checks it).
const TranslationEntry kSpanishTranslations[] = {
    // BoardLibrary messages
    {"The folder does not exist or is not accessible.", "La carpeta no existe o no es accesible."},
    {"Invalid folder path.", "Ruta de carpeta no válida."},
    {"The folder is already associated.", "La carpeta ya está asociada."},
    {"Folder associated.", "Carpeta asociada."},
    {"The selected file does not exist or is not accessible.", "El archivo seleccionado no existe o no es accesible."},
    {"The entry no longer exists in the library.", "La entrada ya no existe en la biblioteca."},
    {"The file extension does not match a supported board format.", "La extensión del archivo no corresponde a un formato de esquema compatible."},
    {"The selected file could not be read.", "No se pudo leer el archivo seleccionado."},
    {"The selected file is not a supported board format.", "El archivo seleccionado no es un formato de esquema compatible."},
    {"The file was already in the library; the old entry was removed.", "El archivo ya estaba en la biblioteca; se eliminó la entrada antigua."},
    {"Board relocated successfully.", "Esquema reubicado correctamente."},
    {"No other file with the same name was found in the associated folders.", "No se encontró otro archivo con el mismo nombre en las carpetas asociadas."},

    // Tabs / comparison
    {"Untitled", "Sin título"},
    {"Close tab", "Cerrar pestaña"},
    {"Open in a new tab", "Abrir en pestaña nueva"},
    {"Compare: ON", "Comparar: ON"},
    {"Compare", "Comparar"},
    {"Show two tabs side by side (the active tab on the left)", "Mostrar dos pestañas lado a lado (la pestaña activa a la izquierda)"},
    {"Open at least two tabs to compare", "Abre al menos dos pestañas para comparar"},
    {"Reference: %s", "Referencia: %s"},
    {"Next tab", "Siguiente pestaña"},
    {"Previous tab", "Pestaña anterior"},
    {"Compare views (side by side)", "Comparar vistas (lado a lado)"},
    {"Lock tab", "Bloquear pestaña"},
    {"Unlock tab", "Desbloquear pestaña"},
    {"Unlock the tab to close it", "Desbloquea la pestaña para cerrarla"},
    {"Error restoring locked tabs", "Error al restaurar pestañas bloqueadas"},
    {"The following locked tabs could not be loaded and were removed:", "No se pudieron cargar las siguientes pestañas bloqueadas y se eliminaron:"},

    // BoardView / menus / toolbar / info panel / dialogs
    {"Unrecognized file format.", "Formato de archivo no reconocido."},
    {"Pins: %zu", "Pines: %zu"},
    {"Parts: %zu", "Partes: %zu"},
    {"Nets: %zu", "Nets: %zu"},
    {"Size: %0.2f x %0.2f\"", "Tamaño: %0.2f x %0.2f\""},
    {"Zoom on selected net", "Zoom en la net seleccionada"},
    {"Select all parts on net", "Seleccionar todas las partes de la net"},
    {"No board currently loaded.", "No hay ningún tablero cargado."},
    {"%zu parts selected", "%zu partes seleccionadas"},
    {"%zu Pin(s)", "%zu pin(es)"},
    {"Copy", "Copiar"},
    {"PDF Search", "Buscar en PDF"},
    {"Whole words only", "Solo palabras completas"},
    {"Case sensitive", "Distinguir mayúsculas"},
    {"Annotations", "Anotaciones"},
    {"Update##1", "Actualizar##1"},
    {"Cancel##1", "Cancelar##1"},
    {"Add New##1", "Añadir nueva##1"},
    {"Create new annotation for: %c(%0.0f,%0.0f) %s %s%c%s%c", "Crear nueva anotación para: %c(%0.0f,%0.0f) %s %s%c%s%c"},
    {"Apply##1", "Aplicar##1"},
    {"Remove", "Quitar"},
    {"Cancel##2", "Cancelar##2"},
    {"Did you mean...", "¿Quisiste decir...?"},
    {"Search for Component / Network", "Buscar componente / net"},
    {"Search", "Buscar"},
    {"Reset", "Restablecer"},
    {"Exit", "Salir"},
    {"ENTER: Search, ESC: Exit, TAB: next field", "ENTER: buscar, ESC: salir, TAB: siguiente campo"},
    {"Components", "Componentes"},
    {"Nets", "Nets"},
    {"Including details", "Incluir detalles"},
    {" Search mode: ", " Modo de búsqueda: "},
    {"Substring", "Subcadena"},
    {"Prefix", "Prefijo"},
    {"Whole", "Palabra completa"},
    {"Item #", "Campo #"},
    {"File", "Archivo"},
    {"Open", "Abrir"},
    {"Open in new tab...", "Abrir en pestaña nueva..."},
    {"Board Library...", "Biblioteca de esquemas..."},
    {"Part/Net Search", "Buscar parte/net"},
    {"Quit", "Salir"},
    {"View", "Ver"},
    {"Flip board", "Voltear tablero"},
    {"Rotate CW", "Rotar horario"},
    {"Rotate CCW", "Rotar antihorario"},
    {"Reset View", "Restablecer vista"},
    {"Mirror Board", "Espejar tablero"},
    {"Help", "Ayuda"},
    {"Netweb", "Netweb"},
    {"Pins", "Pines"},
    {"Image", "Imagen"},
    {"CLEAR", "LIMPIAR"},
    {"Error opening file", "Error al abrir el archivo"},
    {"There was an error opening the file: %s", "Hubo un error al abrir el archivo: %s"},
    {"OK", "Aceptar"},
    {"Part: %s   Pin: %s   Net: %s   Probe: %d   (%s.)", "Parte: %s   Pin: %s   Net: %s   Sonda: %d   (%s.)"},
    {"FPS: %0.0f ", "FPS: %0.0f "},
    {"Position: %0.3f\", %0.3f\" (%0.2f, %0.2fmm)", "Posición: %0.3f\", %0.3f\" (%0.2f, %0.2fmm)"},
    {"Net List", "Lista de nets"},
    {"Part List", "Lista de partes"},
    {"Show FPS", "Mostrar FPS"},
    {"Show position", "Mostrar posición"},
    {"Show pins", "Mostrar pines"},
    {"Show net web", "Mostrar netweb"},
    {"Show annotations", "Mostrar anotaciones"},
    {"Show parts name", "Mostrar nombre de partes"},
    {"Show pins name", "Mostrar nombre de pines"},
    {"Clear AI highlights", "Limpiar resaltados de IA"},
    {"AI", "IA"},
    {"Shared footprint", "Huellas compartidas"},
    {"Show background image", "Mostrar imagen de fondo"},
    {"Fill board", "Rellenar tablero"},
    {"Fill parts", "Rellenar partes"},
    {"Info Panel", "Panel de información"},
    {"Board Library", "Biblioteca de esquemas"},

    // Library panel
    {"Entry removed from cache.", "Entrada eliminada del caché."},
    {"Could not remove the cache entry.", "No se pudo eliminar la entrada del caché."},
    {"Schemes: %zu | Folders: %zu", "Esquemas: %zu | Carpetas: %zu"},
    {"Not found: %zu", "No encontrados: %zu"},
    {"Associated folders", "Carpetas asociadas"},
    {"Folder removed. Updating library...", "Carpeta eliminada. Actualizando la biblioteca..."},
    {"\n(not found)", "\n(no encontrada)"},
    {"(not found)", "(no encontrada)"},
    {"(%zu scheme%s)", "(%zu esquema%s)"},
    {"No associated folders yet. Add a folder to discover schemes automatically.", "Aún no hay carpetas asociadas. Añade una carpeta para descubrir esquemas automáticamente."},
    {"Add folder...", "Añadir carpeta..."},
    {"Rescan", "Reescanear"},
    {"Stop", "Detener"},
    {"Scan stopped.", "Escaneo detenido."},
    {"Watch for changes", "Vigilar cambios"},
    {"Automatically checks for new, modified or deleted files every %d s.\nUnchanged files are not read again (incremental scan).\nDisabled by default: use Rescan to update manually.", "Comprueba automáticamente si hay archivos nuevos, modificados o eliminados cada %d s.\nLos archivos sin cambios no se vuelven a leer (escaneo incremental).\nDesactivado por defecto: usa Reescanear para actualizar manualmente."},
    {"%c Scanning for changes... %llu files checked, %llu schemes found (%llu unchanged)", "%c Analizando cambios... %llu archivos revisados, %llu esquemas encontrados (%llu sin cambios)"},
    {"Cache: %s (no write permission in the executable folder; using user data folder)", "Caché: %s (sin permisos en la carpeta del ejecutable; usando carpeta de datos)"},
    {"Cache: %s", "Caché: %s"},
    {"Cache file:\n%s\nCreated automatically if missing.", "Archivo de caché:\n%s\nSe crea automáticamente si no existe."},
    {"Cache: unavailable (could not create the cache folder)", "Caché: no disponible (no se pudo crear la carpeta de caché)"},
    {"Available schemes", "Esquemas disponibles"},
    {"Clear", "Limpiar"},
    {"Search by name, folder or format...", "Buscar por nombre, carpeta o formato..."},
    {"Name", "Nombre"},
    {"Folder", "Carpeta"},
    {"Format", "Formato"},
    {"Modified", "Modificado"},
    {"Size", "Tamaño"},
    {"ASC", "ASC"},
    {"DESC", "DESC"},
    {"Change sort direction", "Cambiar dirección de orden"},
    {"%zu schemes", "%zu esquemas"},
    {"%zu of %zu schemes match", "%zu de %zu esquemas coinciden"},
    {"- Enter opens the first result (Ctrl+Enter: new tab), double click opens the selected one", "- Enter abre el primer resultado (Ctrl+Enter: pestaña nueva), doble clic abre el seleccionado"},
    {"Scanning associated folders for schemes...", "Analizando las carpetas asociadas en busca de esquemas..."},
    {"No associated folders yet. Use \"Add folder...\" or drag a folder onto the window to discover schemes automatically.", "Aún no hay carpetas asociadas. Usa \"Añadir carpeta...\" o arrastra una carpeta a la ventana para descubrir esquemas automáticamente."},
    {"No compatible schemes were found in the associated folders.", "No se encontraron esquemas compatibles en las carpetas asociadas."},
    {"No scheme matches the search \"%s\".", "Ningún esquema coincide con la búsqueda \"%s\"."},
    {"Clear search", "Limpiar búsqueda"},
    {"Scheme", "Esquema"},
    {"[not found] ", "[no encontrado] "},
    {"[open] ", "[abierto] "},
    {"File not found at:\n%s\nUse Find/Relocate or Remove from cache.", "Archivo no encontrado en:\n%s\nUsa Buscar/Reubicar o Borrar del caché."},
    {"Currently open scheme\n%s", "Esquema abierto actualmente\n%s"},
    {"Find / Relocate...", "Buscar / Reubicar..."},
    {"Remove from cache", "Borrar del caché"},
    {"Not found:\n%s", "No encontrado:\n%s"},
    {"Select a scheme from the list or type a search and press Enter.", "Selecciona un esquema de la lista o escribe una búsqueda y pulsa Enter."},
    {"Scheme not found", "Esquema no encontrado"},
    {"The file is no longer at its original location:", "El archivo ya no se encuentra en la ubicación original:"},
    {"You can look for it in the associated folders or choose its new location. If you deleted it, remove the entry from the cache list.", "Puedes buscarlo en las carpetas asociadas o elegir su nueva ubicación. Si lo eliminaste, quita la entrada de la lista del caché."},
    {"Cancel", "Cancelar"},
    {"Relocate missing", "Reubicar faltantes"},
    {"Try to automatically locate all missing schemes by matching file names in the associated folders.", "Intenta localizar automáticamente todos los esquemas faltantes buscando coincidencias de nombre en las carpetas asociadas."},
    {"Remove missing", "Quitar faltantes"},
    {"Clear cache", "Limpiar caché"},
    {"Remove all cached entries. Associated folders are kept and no files are deleted.", "Elimina todas las entradas del caché. Las carpetas asociadas se conservan y no se borra ningún archivo."},
    {"Confirm cache action", "Confirmar acción del caché"},
    {"Remove all entries marked as not found from the cache? No files will be deleted.", "¿Quitar del caché todas las entradas marcadas como no encontradas? No se borrará ningún archivo."},
    {"Remove all cached entries? Associated folders are kept and no files will be deleted.", "¿Eliminar todas las entradas del caché? Las carpetas asociadas se conservan y no se borrará ningún archivo."},
    {"Confirm", "Confirmar"},
    {"Relocated %zu of %zu missing scheme(s).", "Se reubicaron %zu de %zu esquema(s) faltante(s)."},
    {"%zu missing schemes removed from cache.", "%zu esquemas faltantes eliminados del caché."},
    {"%zu cached entries removed. Associated folders were kept.", "%zu entradas eliminadas del caché. Se conservaron las carpetas asociadas."},

    // Background image error popup
    {"Error while loading background image", "Error al cargar la imagen de fondo"},
    {"There was an error while opening background image file(s)", "Hubo un error al abrir el/los archivo(s) de imagen de fondo"},

    // Help
    {"About", "Acerca de"},
    {"Modified Fork", "Fork modificado"},
    {"Build %s %s", "Compilación %s %s"},
    {"This is a modified fork of the original OpenBoardView project, not the official upstream release.",
     "Este programa es un fork modificado del proyecto original OpenBoardView y no la versión oficial."},
    {"Key additions: board library with cache and watch, tabs with lock and side-by-side compare, Spanish/English UI, local MCP server, and visual/UX improvements.",
     "Cambios principales: biblioteca de esquemas con caché y vigilancia, pestañas con bloqueo y comparación lado a lado, interfaz en español/inglés, servidor MCP local y mejoras visuales/de uso."},
    {"Original project:", "Proyecto original:"},
    {"License info", "Información de licencia"},
    {"Close", "Cerrar"},
    {"Controls", "Controles"},
    {"Keyboard controls", "Controles de teclado"},
    {"Mouse controls", "Controles del ratón"},
    {"Highlight pins on network", "Resaltar pines de la red"},
    {"Click (on pin)", "Clic (sobre un pin)"},
    {"Move board", "Mover tablero"},
    {"Click and drag", "Clic y arrastrar"},
    {"Zoom (CTRL for finer steps)", "Zoom (CTRL para pasos más finos)"},
    {"Scroll", "Rueda del ratón"},
    {"Middle click", "Clic central"},
    {"Annotations menu", "Menú de anotaciones"},
    {"Right click", "Clic derecho"},

    // Board appearance preferences
    {"Annotation flag size", "Tamaño de bandera de anotación"},
    {"Annotation flag offset", "Desplazamiento de bandera de anotación"},
    {"Pin-1/A1 count threshold", "Umbral de recuento para pin 1/A1"},
    {"Pin select masks", "Máscaras de selección de pines"},
    {"Pin halo", "Halo de pin"},
    {"Halo diameter", "Diámetro del halo"},
    {"Halo thickness", "Grosor del halo"},
    {"Net web thickness", "Grosor del netweb"},
    {"Board fill spacing", "Espaciado de relleno del tablero"},

    // Colour preferences
    {"Colour Preferences", "Preferencias de color"},
    {"Light", "Claro"},
    {"Dark", "Oscuro"},
    {"Parts", "Partes"},
    {"Masks", "Máscaras"},
    {"Done", "Listo"},
    {"Base theme", "Tema base"},
    {"Background", "Fondo"},
    {"Board fill", "Relleno del tablero"},
    {"Board outline", "Contorno del tablero"},
    {"Outline", "Contorno"},
    {"Hull", "Envolvente"},
    {"Fill", "Relleno"},
    {"Text", "Texto"},
    {"Selected", "Seleccionado"},
    {"Fill (selected)", "Relleno (seleccionado)"},
    {"Text (selected)", "Texto (seleccionado)"},
    {"Text background (selected)", "Fondo de texto (seleccionado)"},
    {"Default", "Predeterminado"},
    {"Default text", "Texto predeterminado"},
    {"Text background", "Fondo de texto"},
    {"Ground", "Tierra (GND)"},
    {"NC", "NC"},
    {"Test pad", "Pad de prueba"},
    {"Test pad fill", "Relleno de pad de prueba"},
    {"A1/1 Pad", "Pad A1/1"},
    {"Selected fill", "Relleno seleccionado"},
    {"Selected text", "Texto seleccionado"},
    {"Same Net", "Misma net"},
    {"SameNet fill", "Relleno misma net"},
    {"SameNet text", "Texto misma net"},
    {"Halo", "Halo"},
    {"Net web strands", "Hebras del netweb"},
    {"Net web (otherside)", "Netweb (lado opuesto)"},
    {"Box", "Caja"},
    {"Stalk", "Tallo"},
    {"Popup text", "Texto de ventana"},
    {"Popup background", "Fondo de ventana"},
    {"Boost (Pins)", "Refuerzo (pines)"},
    {"Boost (Parts)", "Refuerzo (partes)"},
    {"Boost (Outline)", "Refuerzo (contorno)"},

    // Keyboard preferences
    {"Keyboard Preferences", "Preferencias de teclado"},
    {"<Press a key>", "<Pulsa una tecla>"},
    {"Add", "Añadir"},
    {"Save", "Guardar"},

    // Program preferences
    {"Program Preferences", "Preferencias del programa"},
    {"Browse##pdfSoftwarePath", "Examinar##pdfSoftwarePath"},
    {"Viewport", "Ventana gráfica"},
    {"Mouse", "Ratón"},
    {"FZ Key", "Clave FZ"},
    {"CAE Key", "Clave CAE"},
    {"XZZ PCB Key", "Clave XZZ PCB"},
    {"Language", "Idioma"},
    {"Window width", "Ancho de ventana"},
    {"Window height", "Alto de ventana"},
    {"Font name", "Nombre de fuente"},
    {"Font size", "Tamaño de fuente"},
    {"Screen DPI", "DPI de pantalla"},
    {"PDF software executable", "Ejecutable de PDF"},
    {"Zoom step", "Paso de zoom"},
    {"Zoom modifier", "Modificador de zoom"},
    {"Show info panel", "Mostrar panel de información"},
    {"Info panel zoom", "Zoom del panel de información"},
    {"Center/zoom search results", "Centrar/zoom en resultados de búsqueda"},
    {"Panning step", "Paso de desplazamiento"},
    {"Pan modifier", "Modificador de desplazamiento"},
    {"Flip mode", "Modo de volteo"},
    {"Slow CPU", "CPU lenta"},

    // Board settings
    {"There was an error while opening the selected image file(s)", "Hubo un error al abrir el/los archivo(s) de imagen seleccionados"},
    {"Top image settings", "Configuración de imagen superior"},
    {"Bottom image settings", "Configuración de imagen inferior"},
    {"Top file", "Archivo superior"},
    {"Bottom file", "Archivo inferior"},
    {"Browse", "Examinar"},
    {"X offset", "Desplazamiento X"},
    {"Y offset", "Desplazamiento Y"},
    {"X scaling", "Escala X"},
    {"Y scaling", "Escala Y"},
    {"Flip horizontal", "Voltear horizontalmente"},
    {"Flip vertical", "Voltear verticalmente"},
    {"Transparency", "Transparencia"},
    {"Board Settings", "Ajustes del tablero"},
    {"Note: board settings are stored in the .conf file associated with the boardview file.", "Nota: los ajustes del tablero se guardan en el archivo .conf asociado al archivo de tablero."},
    {"PDF file settings", "Ajustes del archivo PDF"},
    {"PDF File", "Archivo PDF"},

    // Key binding descriptions (Help -> Controls)
    {"Load file", "Cargar archivo"},
    {"Open file in a new tab", "Abrir archivo en pestaña nueva"},
    {"Close current tab", "Cerrar pestaña actual"},
    {"Switch to next tab", "Ir a la pestaña siguiente"},
    {"Switch to previous tab", "Ir a la pestaña anterior"},
    {"Show/hide board library", "Mostrar/ocultar biblioteca de esquemas"},
    {"Close dialog/popup", "Cerrar diálogo/ventana"},
    {"Accept dialog", "Aceptar diálogo"},
    {"Validate dialog", "Validar diálogo"},
    {"Pan up", "Desplazar arriba"},
    {"Pan down", "Desplazar abajo"},
    {"Pan left", "Desplazar izquierda"},
    {"Pan right", "Desplazar derecha"},
    {"Zoom in", "Acercar"},
    {"Zoom out", "Alejar"},
    {"Rotate clockwise", "Rotar horario"},
    {"Rotate anticlockwise", "Rotar antihorario"},
    {"Mirror board", "Espejar tablero"},
    {"Search for component or net", "Buscar componente o net"},
    {"Clear all highlighted items", "Quitar todos los resaltados"},
    {"Show/hide information panel", "Mostrar/ocultar panel de información"},
    {"Show/hide part list", "Mostrar/ocultar lista de partes"},
    {"Show/hide net list", "Mostrar/ocultar lista de nets"},
    {"Show/hide pins", "Mostrar/ocultar pines"},

    // Key binding names (Keyboard Preferences)
    {"NewTab", "Nueva pestaña"},
    {"CloseTab", "Cerrar pestaña"},
    {"NextTab", "Siguiente pestaña"},
    {"PrevTab", "Pestaña anterior"},
    {"BoardLibrary", "Biblioteca de esquemas"},
    {"CloseDialog", "Cerrar diálogo"},
    {"Validate", "Validar"},
    {"Accept", "Aceptar"},
    {"Flip", "Voltear"},
    {"Mirror", "Espejar"},
    {"RotateCW", "Rotar horario"},
    {"RotateCCW", "Rotar antihorario"},
    {"ZoomIn", "Acercar"},
    {"ZoomOut", "Alejar"},
    {"PanDown", "Desplazar abajo"},
    {"PanUp", "Desplazar arriba"},
    {"PanLeft", "Desplazar izquierda"},
    {"PanRight", "Desplazar derecha"},
    {"Center", "Centrar"},
    {"InfoPanel", "Panel de información"},
    {"NetList", "Lista de nets"},
    {"PartList", "Lista de partes"},
    {"TogglePins", "Mostrar/ocultar pines"},

    // MCP server (local)
    {"MCP server (local)", "Servidor MCP (local)"},
    {"Enable MCP server", "Activar servidor MCP"},
    {"MCP port", "Puerto MCP"},
    {"Listening at http://127.0.0.1:%d/mcp", "Escuchando en http://127.0.0.1:%d/mcp"},
    {"MCP server error: %s", "Error del servidor MCP: %s"},
    {"MCP server stopped", "Servidor MCP detenido"},
    {"Changes are applied live; Cancel restores the previous settings.", "Los cambios se aplican en vivo; Cancelar restaura los ajustes anteriores."},
};

const std::unordered_map<std::string, const char *> &SpanishTranslations() {
	static const std::unordered_map<std::string, const char *> translations = [] {
		std::unordered_map<std::string, const char *> map;
		const size_t count = sizeof(kSpanishTranslations) / sizeof(kSpanishTranslations[0]);
		map.reserve(count * 2 + 1);
		for (size_t i = 0; i < count; ++i) {
			map.emplace(kSpanishTranslations[i].english, kSpanishTranslations[i].spanish);
		}
		return map;
	}();
	return translations;
}

} // namespace

UiLanguage GetUiLanguage() {
	return g_language;
}

bool IsSpanishUi() {
	return g_language == UiLanguage::Spanish;
}

void SetUiLanguage(const std::string &code) {
	if (code == "en" || code.rfind("en-", 0) == 0 || code.rfind("en_", 0) == 0) {
		g_language = UiLanguage::English;
	} else {
		g_language = UiLanguage::Spanish;
	}
}

const char *UiLanguageCode(UiLanguage language) {
	return language == UiLanguage::English ? "en" : "es";
}

const char *Tr(const char *english_text) {
	if (!english_text) return "";
	if (g_language == UiLanguage::English) return english_text;
	const auto &map = SpanishTranslations();
	const auto it  = map.find(english_text);
	return it == map.end() ? english_text : it->second;
}
