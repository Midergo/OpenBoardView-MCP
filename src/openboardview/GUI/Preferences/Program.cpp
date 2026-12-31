#include "BoardView.h"

#include <string>
#include <vector>

#include "Program.h"

#include "imgui/imgui.h"

#include "GUI/DPI.h"
#include "GUI/Fonts.h"
#include "GUI/widgets.h"
#include "I18n.h"

namespace Preferences {

Program::Program(KeyBindings &keybindings, Confparse &obvconfig, Config &config, BoardView &boardView)
	: keybindings(keybindings), obvconfig(obvconfig), config(config), boardView(boardView) {
}

void Program::menuItem() {
	if (ImGui::MenuItem(Tr("Program Preferences"))) {
		// Make a copy to be able to restore if cancelled
		configCopy = config;
		shown = true;
	}
}

void Program::render() {
	bool p_open = true;
	auto &io = ImGui::GetIO();
	ImGuiStyle &style = ImGui::GetStyle();

	// "###" resets the ImGui ID hash at that point: the visible title can change
	// language while the popup keeps the same stable ID (programPreferences).
	const std::string program_prefs_title = std::string(Tr("Program Preferences")) + "###programPreferences";
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), 0, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal(program_prefs_title.c_str(), &p_open, ImGuiWindowFlags_AlwaysAutoResize)) {
		shown = false;
		wasOpen = true;

		int t;

		static const char *const kLanguageLabels[] = {"English", "Español"};
		int languageIndex = (config.language.rfind("en", 0) == 0) ? 0 : 1;
		RightAlignedText("Language", DPI(250));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(DPI(160));
		if (ImGui::Combo("##language", &languageIndex, kLanguageLabels, 2)) {
			config.language = languageIndex == 0 ? "en" : "es";
			SetUiLanguage(config.language); // preview immediately; Cancel restores it
		}

		ImGui::Separator();
		ImGui::Text("%s", Tr("MCP server (local)"));
		RightAlignedText("Enable MCP server", DPI(250));
		ImGui::SameLine();
		ImGui::Checkbox("##mcpEnabled", &config.mcpEnabled);
		RightAlignedText("MCP port", DPI(250));
		ImGui::SameLine();
		int mcp_port = config.mcpPort;
		if (ImGui::InputInt("##mcpPort", &mcp_port)) {
			if (mcp_port >= 1024 && mcp_port <= 65535) config.mcpPort = mcp_port;
		}
		if (boardView.mcpServer.IsRunning()) {
			ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 1.0f), Tr("Listening at http://127.0.0.1:%d/mcp"), boardView.mcpServer.Port());
		} else if (!boardView.mcpServer.LastError().empty()) {
			ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), Tr("MCP server error: %s"), boardView.mcpServer.LastError().c_str());
		} else {
			ImGui::TextDisabled("%s", Tr("MCP server stopped"));
		}
		ImGui::TextDisabled("%s", Tr("Changes are applied live; Cancel restores the previous settings."));
		ImGui::Separator();

		t = config.windowX;
		RightAlignedText("Window width", DPI(250));
		ImGui::SameLine();
		if (ImGui::InputInt("##windowX", &t)) {
			if (t > 400) config.windowX = t;
		}

		t = config.windowY;
		RightAlignedText("Window height", DPI(250));
		ImGui::SameLine();
		if (ImGui::InputInt("##windowY", &t)) {
			if (t > 320) config.windowY = t;
		}

		std::vector<char> newFont(config.fontName.c_str(), config.fontName.c_str() + config.fontName.size() + 1); // Copy string data + '\0' char
		if (newFont.size() < 256)                                          // reserve space for new font name
			newFont.resize(256, '\0');                                     // Max font name length is 255 characters
		RightAlignedText("Font name", DPI(250));
		ImGui::SameLine();
		if (ImGui::InputText("##fontName", newFont.data(), newFont.size())) {
			config.fontName = newFont.data();
			boardView.reloadFonts = true;
		}

		t = config.fontSize;
		RightAlignedText("Font size", DPI(250));
		ImGui::SameLine();
		if (ImGui::InputInt("##fontSize", &t)) {
			if (t < 8) {
				t = 8;
			} else if (t > Fonts::MAX_FONT_SIZE) { // 50 is a value that hopefully should not break with too many fonts and 1024x1024 texture limits
				t = Fonts::MAX_FONT_SIZE;
			}
			config.fontSize = t;
		}

		t = config.dpi;
		RightAlignedText("Screen DPI", DPI(250));
		ImGui::SameLine();
		if (ImGui::InputInt("##dpi", &t)) {
			if ((t > 25) && (t < 600)) {
				config.dpi = t;
				setDPI(t);
			}
		}

#ifdef _WIN32
		ImGui::Separator();

		RightAlignedText("PDF software executable", DPI(250));
		ImGui::SameLine();

		std::vector<char> newpdfSoftwarePath(config.pdfSoftwarePath.c_str(), config.pdfSoftwarePath.c_str() + config.pdfSoftwarePath.size() + 1); // Copy string data + '\0' char
		if (newpdfSoftwarePath.size() < 32768) // reserve space for new path
			newpdfSoftwarePath.resize(32768, '\0'); // Max path length is 32768 characters
		if (ImGui::InputText("##pdfSoftwarePath", newpdfSoftwarePath.data(), newpdfSoftwarePath.size())) {
			config.pdfSoftwarePath = newpdfSoftwarePath.data();
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Browse##pdfSoftwarePath"))) {
			auto path = show_file_picker();
			if (!path.empty()) {
				config.pdfSoftwarePath = path.string();
			}
		}
#endif

		ImGui::Separator();


		t = config.zoomFactor * 10;
		RightAlignedText("Zoom step", DPI(250));
		ImGui::SameLine();
		if (ImGui::InputInt("##zoomStep", &t)) {
			config.zoomFactor = t / 10.0f;
		}

		RightAlignedText("Zoom modifier", DPI(250));
		ImGui::SameLine();
		ImGui::InputInt("##zoomModifier", &config.zoomModifier);

		RightAlignedText("Show info panel", DPI(250));
		ImGui::SameLine();
		ImGui::Checkbox("##showInfoPanel", &config.showInfoPanel);

		RightAlignedText("Info panel zoom", DPI(250));
		ImGui::SameLine();
		if (ImGui::InputFloat("##partZoomScaleOutFactor", &config.partZoomScaleOutFactor)) {
			if (config.partZoomScaleOutFactor < 1.1) config.partZoomScaleOutFactor = 1.1;
		}

		RightAlignedText("Center/zoom search results", DPI(250));
		ImGui::SameLine();
		ImGui::Checkbox("##centerZoomSearchResults", &config.centerZoomSearchResults);

		RightAlignedText("Panning step", DPI(250));
		ImGui::SameLine();
		ImGui::InputInt("##panningStep", &config.panFactor);

		RightAlignedText("Pan modifier", DPI(250));
		ImGui::SameLine();
		ImGui::InputInt("##panModifier", &config.panModifier);

		RightAlignedText("Flip mode", DPI(250));
		ImGui::SameLine();
		ImGui::RadioButton(Tr("Viewport"), &config.flipMode, 0);
		ImGui::SameLine();
		ImGui::RadioButton(Tr("Mouse"), &config.flipMode, 1);

		RightAlignedText("Show FPS", DPI(250));
		ImGui::SameLine();
		ImGui::Checkbox("##showFPS", &config.showFPS);

		ImGui::SameLine();
		RightAlignedText("Slow CPU", DPI(150));
		ImGui::SameLine();
		if (ImGui::Checkbox("##slowCPU", &config.slowCPU)) {
			style.AntiAliasedLines = !config.slowCPU;
			style.AntiAliasedFill  = !config.slowCPU;
		}

		ImGui::Separator();

		boardAppearance.render();

		ImGui::Separator();
		{
			char keybuf[1024];
			int i;
			ImGui::Text("%s", Tr("FZ Key"));
			ImGui::SameLine();
			for (i = 0; i < 44; i++) {
				sprintf(keybuf + (i * 12),
				        "0x%08lx%s",
				        (long unsigned int)config.FZKey[i],
				        (i != 43) ? ((i + 1) % 4 ? "  " : "\r\n")
				                  : ""); // yes, a nested inline-if-else. add \r\n after every 4 values, except if the last
			}
			if (ImGui::InputTextMultiline(
			        "##fzkey", keybuf, sizeof(keybuf), ImVec2(DPI(450), ImGui::GetTextLineHeight() * 12.5), 0, NULL, keybuf)) {

				// Strip the line breaks out.
				char *c = keybuf;
				while (*c) {
					if ((*c == '\r') || (*c == '\n')) *c = ' ';
					c++;
				}
				config.SetFZKey(keybuf);
			}
		}

		ImGui::Separator();
		{
			char caekeybuf[1024];
			int i;
			ImGui::Text("%s", Tr("CAE Key"));
			ImGui::SameLine();
			for (i = 0; i < 44; i++) {
				sprintf(caekeybuf + (i * 12),
				        "0x%08lx%s",
				        (long unsigned int)config.CAEKey[i],
				        (i != 43) ? ((i + 1) % 4 ? "  " : "\r\n")
				                  : ""); // yes, a nested inline-if-else. add \r\n after every 4 values, except if the last
			}
			if (ImGui::InputTextMultiline(
			        "##caekey", caekeybuf, sizeof(caekeybuf), ImVec2(DPI(450), ImGui::GetTextLineHeight() * 12.5), 0, NULL, caekeybuf)) {

				// Strip the line breaks out.
				char *c = caekeybuf;
				while (*c) {
					if ((*c == '\r') || (*c == '\n')) *c = ' ';
					c++;
				}
				config.SetCAEKey(caekeybuf);
			}
		}

		ImGui::Separator();
		ImGui::Text("%s", Tr("XZZ PCB Key"));
		ImGui::SameLine();

		std::vector<char> newXZZPCBKey(config.XZZPCBKeyStr.c_str(), config.XZZPCBKeyStr.c_str() + config.XZZPCBKeyStr.size() + 1); // Copy string data + '\0' char
		if (newXZZPCBKey.size() < 19) // reserve space for new key
			newXZZPCBKey.resize(19, '\0'); // Max string length is 18 (2 chars fo 0x prefix, 16 hex chars) + 1 nul char
		if (ImGui::InputText("##XZZPCBKey", newXZZPCBKey.data(), newXZZPCBKey.size())) {
			config.SetXZZPCBKey(newXZZPCBKey.data());
		}

		ImGui::Separator();

		if (ImGui::Button(Tr("Save"))) {
			config.writeToConfig(obvconfig);
			SetUiLanguage(config.language);
			ImGui::CloseCurrentPopup();
			wasOpen = false;
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Cancel")) || this->keybindings.isPressed("CloseDialog")) {
			config = configCopy;
			setDPI(config.dpi);
			SetUiLanguage(config.language);
			boardView.reloadFonts = true;
			ImGui::CloseCurrentPopup();
			wasOpen = false;
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Reset"))) {
			config = Config{};
			SetUiLanguage(config.language);
		}

		ImGui::EndPopup();
	}

	if (!p_open) { // ImGui tells us the popup is closed
		if (wasOpen) {
			// We need to run this only once when the popup is closed with the popup title bar close button
			// If it was closed with our Save or Cancel button, we already did what we had to do and was_open is already false
			config = configCopy;
			setDPI(config.dpi);
			SetUiLanguage(config.language);
			boardView.reloadFonts = true;
			wasOpen = false;
		}
	}

	if (shown) {
		ImGui::OpenPopup(program_prefs_title.c_str());
	}
}

} // namespace Preferences
