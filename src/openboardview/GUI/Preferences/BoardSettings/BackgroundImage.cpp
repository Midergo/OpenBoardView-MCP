#include "BackgroundImage.h"

#include "imgui/imgui.h"
#include "imgui/misc/cpp/imgui_stdlib.h"

#include "I18n.h"
#include "platform.h"

namespace Preferences {

BackgroundImage::BackgroundImage(::BackgroundImage &backgroundImage) : backgroundImage(backgroundImage) {
}

void BackgroundImage::errorPopup() {
	if (ImGui::BeginPopupModal("Error##PreferencesBackgroundImage")) {

		ImGui::Text("%s", Tr("There was an error while opening the selected image file(s)"));
		for (const auto &filename : erroredFiles) {
			ImGui::Text("%s", filename.c_str());
		}
		if (ImGui::Button(Tr("OK"))) {
			ImGui::CloseCurrentPopup();
			erroredFiles.clear(); // clear error flag once popup is closed;
		}

		ImGui::EndPopup();
	}
}

void BackgroundImage::imageSettings(const std::string &name, Image &image) {
	const bool is_top      = name == "Top";
	const std::string heading = is_top ? Tr("Top image settings") : Tr("Bottom image settings");
	ImGui::TextUnformatted(heading.c_str());
	const std::string file_label = is_top ? Tr("Top file") : Tr("Bottom file");
	std::string filename         = image.file.string();
	if (ImGui::InputText((file_label + "##" + name + "File").c_str(), &filename)) {
		image.file = filename;
	}
	ImGui::SameLine();
	if (ImGui::Button((std::string(Tr("Browse")) + "##" + name).c_str())) {
		auto path = show_file_picker();
		if (!path.empty()) {
			image.file = path;
			filename = path.string();
			std::string error = image.reload();
			if (!error.empty()) {
				erroredFiles.push_back(error);
			}
		}
	}

	ImGui::InputInt((std::string(Tr("X offset")) + "##" + name).c_str(), &image.offsetX);
	ImGui::SameLine();
	ImGui::InputInt((std::string(Tr("Y offset")) + "##" + name).c_str(), &image.offsetY);

	ImGui::InputFloat((std::string(Tr("X scaling")) + "##" + name).c_str(), &image.scalingX);
	ImGui::SameLine();
	ImGui::InputFloat((std::string(Tr("Y scaling")) + "##" + name).c_str(), &image.scalingY);

	ImGui::Checkbox((std::string(Tr("Flip horizontal")) + "##" + name).c_str(), &image.mirrorX);
	ImGui::SameLine();
	ImGui::Checkbox((std::string(Tr("Flip vertical")) + "##" + name).c_str(), &image.mirrorY);

	ImGui::SliderFloat((std::string(Tr("Transparency")) + "##" + name).c_str(), &image.transparency, 0.0f, 1.0f);
}

void BackgroundImage::save() {
	backgroundImage.writeToConfig(backgroundImage.configFilepath);
	std::string error = backgroundImage.topImage.reload();
	if (!error.empty()) {
		erroredFiles.push_back(error);
	}
	error = backgroundImage.bottomImage.reload();
	if (!error.empty()) {
		erroredFiles.push_back(error);
	}
}

void BackgroundImage::cancel() {
	backgroundImage = backgroundImageCopy;
	backgroundImage.reload(); // don't care if there is an error here since the user cancelled
}

void BackgroundImage::clear() {
	backgroundImage.topImage = {};
	backgroundImage.bottomImage = {};
	backgroundImage.reload();
}

void BackgroundImage::render(bool shown) {
	static bool wasShown = false;

	if (shown) {
		if (!wasShown) { // Panel just got opened
			erroredFiles.clear(); // make sure to clean the errors
			backgroundImageCopy = backgroundImage; // Make a copy to be able to restore if cancelled
		}

		imageSettings("Top", backgroundImage.topImage);

		ImGui::Separator();
		imageSettings("Bottom", backgroundImage.bottomImage);
	}


	if (!erroredFiles.empty()) {
		ImGui::OpenPopup("Error##PreferencesBackgroundImage"); // Open error popup if there was an error
	}
	errorPopup(); // Render error popup if opened

	wasShown = shown;
}

} // namespace Preferences

