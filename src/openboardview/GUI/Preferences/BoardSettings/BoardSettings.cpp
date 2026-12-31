#include "BoardSettings.h"

#include "imgui/imgui.h"
#include "imgui/misc/cpp/imgui_stdlib.h"

#include "I18n.h"
#include "platform.h"

namespace Preferences {

BoardSettings::BoardSettings(const KeyBindings &keybindings, ::BackgroundImage &backgroundImage, ::PDFFile &pdfFile) : keybindings(keybindings), backgroundImagePreferences(backgroundImage), pdfFilePreferences(pdfFile) {
}

void BoardSettings::menuItem() {
	if (ImGui::MenuItem(Tr("Board Settings"))) {
		shown = true;
	}
}

void BoardSettings::render() {
	if (shown) {
		const std::string board_settings_title = std::string(Tr("Board Settings")) + "###boardSettings";
		ImGui::Begin(board_settings_title.c_str(), &shown, ImGuiWindowFlags_AlwaysAutoResize);

		ImGui::Separator();
		pdfFilePreferences.render(true);

		ImGui::Separator();
		backgroundImagePreferences.render(true);

		ImGui::Separator();
		ImGui::Text("%s", Tr("Note: board settings are stored in the .conf file associated with the boardview file."));

		if (!shown) { // modal just closed after title bar close button clicked, Save/Cancel modify shown so this must stay above
			pdfFilePreferences.cancel();
			backgroundImagePreferences.cancel();
		}

		if (ImGui::Button(Tr("Save"))) {
			shown = false;
			pdfFilePreferences.save();
			backgroundImagePreferences.save();
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Cancel")) || (ImGui::IsWindowHovered() && this->keybindings.isPressed("CloseDialog"))) {
			shown = false;
			pdfFilePreferences.cancel();
			backgroundImagePreferences.cancel();
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Clear"))) {
			pdfFilePreferences.clear();
			backgroundImagePreferences.clear();
		}

		ImGui::End();
	} else {
		pdfFilePreferences.render(false);
		backgroundImagePreferences.render(false);
	}
}

} // namespace Preferences

