#include "Controls.h"

#include <string>

#include "imgui/imgui.h"

#include "GUI/DPI.h"
#include "I18n.h"
#include "version.h"

namespace Help {

Controls::Controls(KeyBindings &keybindings) : keybindings(keybindings) {
}

void Controls::menuItem() {
	if (ImGui::MenuItem(Tr("Controls"))) {
		shown = true;
	}
}

void Controls::render() {
	bool p_open = true;
	auto &io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), 0, ImVec2(0.5f, 0.5f));
	const std::string controls_title = std::string(Tr("Controls")) + "###controlsDialog";
	ImGui::SetNextWindowSize(ImVec2(DPI(540), 0.0f));
	if (ImGui::BeginPopupModal(controls_title.c_str(), &p_open)) {
		shown = false;

		ImGui::Text("%s", Tr("Keyboard controls"));
		ImGui::Separator();

		if (ImGui::BeginTable("KeyboardControls", 2, ImGuiTableFlags_BordersInnerV)) {
			ImGui::TableSetupColumn(nullptr, ImGuiTableColumnFlags_WidthFixed); // size according to content
			ImGui::TableSetupColumn(nullptr, ImGuiTableColumnFlags_WidthFixed); // size according to content

			for (auto &desc : keybindings.descriptions) {
				ImGui::TableNextRow();
				if (desc.second.empty()) {
					ImGui::TableSetColumnIndex(0);
					ImGui::Dummy(ImVec2(0.0f, DPI(5)));
					ImGui::TableSetColumnIndex(1);
					ImGui::Dummy(ImVec2(0.0f, DPI(5)));
				} else {
					ImGui::TableSetColumnIndex(0);
					ImGui::Text("%s", Tr(desc.second.c_str()));
					ImGui::TableSetColumnIndex(1);
					ImGui::Text("%s", keybindings.getKeyNames(desc.first).c_str());
				}
			}
			ImGui::EndTable();
		}
		ImGui::Separator();
		ImGui::Text("%s", Tr("Mouse controls"));
		ImGui::Separator();

		if (ImGui::BeginTable("MouseControls", 2, ImGuiTableFlags_BordersInnerV)) {
			ImGui::TableSetupColumn(nullptr, ImGuiTableColumnFlags_WidthFixed); // size according to content
			ImGui::TableSetupColumn(nullptr, ImGuiTableColumnFlags_WidthFixed); // size according to content

			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::Text("%s", Tr("Highlight pins on network"));
			ImGui::TableSetColumnIndex(1);
			ImGui::Text("%s", Tr("Click (on pin)"));

			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::Text("%s", Tr("Move board"));
			ImGui::TableSetColumnIndex(1);
			ImGui::Text("%s", Tr("Click and drag"));

			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::Text("%s", Tr("Zoom (CTRL for finer steps)"));
			ImGui::TableSetColumnIndex(1);
			ImGui::Text("%s", Tr("Scroll"));

			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::Text("%s", Tr("Flip board"));
			ImGui::TableSetColumnIndex(1);
			ImGui::Text("%s", Tr("Middle click"));

			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::Text("%s", Tr("Annotations menu"));
			ImGui::TableSetColumnIndex(1);
			ImGui::Text("%s", Tr("Right click"));

			ImGui::EndTable();
		}

		if (ImGui::Button(Tr("Close")) || keybindings.isPressed("CloseDialog")) {
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}

	if (shown) {
		ImGui::OpenPopup(controls_title.c_str());
	}
}

} // namespace Help
