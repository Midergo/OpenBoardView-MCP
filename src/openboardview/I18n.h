#pragma once

#include <string>

enum class UiLanguage {
	English,
	Spanish,
};

// Current UI language shared by all modules (set from Config::readFromConfig /
// Program Preferences).
UiLanguage GetUiLanguage();
void SetUiLanguage(const std::string &code);
bool IsSpanishUi();

// Canonical language code: "en" or "es".
const char *UiLanguageCode(UiLanguage language);

// Translates an English UI string into the current UI language. Strings use
// the English text as key; missing translations fall back to the key itself.
// The returned pointer is valid for the lifetime of the program.
const char *Tr(const char *english_text);
