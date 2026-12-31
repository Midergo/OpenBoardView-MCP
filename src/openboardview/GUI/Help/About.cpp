#include "About.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "imgui/imgui.h"

#include "GUI/DPI.h"
#include "I18n.h"
#include "version.h"

namespace {

const char kSpanishLicenseText[] = R"(OpenBoardView se distribuye bajo licencia MIT

Copyright (c) 2016 Chloridite y colaboradores de OpenBoardView


La licencia MIT (MIT)

Por la presente se concede permiso, de forma gratuita, a cualquier persona que obtenga una copia
de este software y de los archivos de documentación asociados (el "Software"), para utilizar el
Software sin restricción, incluyendo sin limitación los derechos de usar, copiar, modificar,
fusionar, publicar, distribuir, sublicenciar y/o vender copias del Software, y para permitir a las
personas a las que se les proporcione el Software que lo hagan, con sujeción a las siguientes
condiciones:

El aviso de copyright anterior y este aviso de permiso deberán incluirse en todas las copias o
partes sustanciales del Software.

EL SOFTWARE SE PROPORCIONA "TAL CUAL", SIN GARANTÍA DE NINGÚN TIPO, EXPRESA O IMPLÍCITA,
INCLUYENDO PERO NO LIMITADO A GARANTÍAS DE COMERCIABILIDAD, IDONEIDAD PARA UN FIN PARTICULAR Y NO
INFRACCIÓN. EN NINGÚN CASO LOS AUTORES O TITULARES DE DERECHOS DE AUTOR SERÁN RESPONSABLES DE
NINGUNA RECLAMACIÓN, DAÑOS U OTROS PERJUICIOS, YA SEA EN UNA ACCIÓN CONTRACTUAL, EXTRACONTRACTUAL O
DE OTRO TIPO, DERIVADOS DE O EN RELACIÓN CON EL SOFTWARE O EL USO U OTRAS OPERACIONES CON EL
SOFTWARE.
)";

std::string localizedBuildDate() {
	const char *date = __DATE__; // "Mmm dd yyyy"
	if (!IsSpanishUi()) return std::string(date);

	static const char *const kMonthsEn[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
	                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
	static const char *const kMonthsEs[12] = {"ene", "feb", "mar", "abr", "may", "jun",
	                                          "jul", "ago", "sep", "oct", "nov", "dic"};
	int month = -1;
	for (int i = 0; i < 12; ++i) {
		if (std::strncmp(date, kMonthsEn[i], 3) == 0) {
			month = i;
			break;
		}
	}
	if (month < 0) return std::string(date);

	const int day  = std::atoi(date + 4);
	const int year = std::atoi(date + 7);
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "%d %s %d", day, kMonthsEs[month], year);
	return std::string(buffer);
}

} // namespace

namespace Help {

const std::string About::OBV_LICENSE_TEXT_NONWRAPPED{removeSingleLineFeed(OBV_LICENSE_TEXT)};

std::string About::removeSingleLineFeed(std::string str) {
	for (auto it = str.begin(); it != str.end(); it++) {
		if (*it == '\n') {
			if (*(it + 1) == '\n') { // Two consecutive line feeds encountered
				while (*++it == '\n'); // Skip all subsequent line feeds
			} else {
				*it = ' '; // Single consecutive line feed replaced with whitespace
			}
		}
	}
	return str;
}

About::About(KeyBindings &keybindings) : keybindings(keybindings) {
}

void About::menuItem() {
	if (ImGui::MenuItem(Tr("About"))) {
		shown = true;
	}
}

void About::render() {
	bool p_open = true;
	auto &io = ImGui::GetIO();
	const std::string about_title = std::string(Tr("About")) + "###aboutDialog";
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), 0, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal(about_title.c_str(), &p_open, ImGuiWindowFlags_AlwaysAutoResize)) {
		shown = false;

		ImGui::Text("%s %s (%s)", OBV_NAME, OBV_VERSION, Tr("Modified Fork"));
		const std::string build_date = localizedBuildDate() + " " + __TIME__;
		ImGui::Text(Tr("Build %s %s"), OBV_BUILD, build_date.c_str());
		ImGui::Dummy(ImVec2(1, DPI(6)));
		ImGui::TextWrapped("%s", Tr("This is a modified fork of the original OpenBoardView project, not the official upstream release."));
		ImGui::TextWrapped("%s", Tr("Key additions: board library with cache and watch, tabs with lock and side-by-side compare, Spanish/English UI, local MCP server, and visual/UX improvements."));
		ImGui::Dummy(ImVec2(1, DPI(4)));
		ImGui::Text("%s", Tr("Original project:"));
		ImGui::SameLine();
		ImGui::TextLinkOpenURL(OBV_URL);
		ImGui::Dummy(ImVec2(1, DPI(10)));
		ImGui::Text("%s", Tr("License info"));
		ImGui::Separator();
		const std::string license_text = removeSingleLineFeed(IsSpanishUi() ? std::string(kSpanishLicenseText) : std::string(OBV_LICENSE_TEXT));
		ImGui::TextWrapped("%s", license_text.c_str());

		if (ImGui::Button(Tr("Close")) || keybindings.isPressed("CloseDialog")) {
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}

	if (shown) {
		ImGui::OpenPopup(about_title.c_str());
	}
}

} // namespace Help
