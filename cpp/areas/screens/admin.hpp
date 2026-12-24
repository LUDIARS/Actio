// Domain: web-frontend
#pragma once
// What the screens under /admin share.
#include "screen.hpp"

namespace actio::screens {
// Runs `handler` for administrators only. Everyone else reads that the screen is not for them; no API is asked.
ScreenHandler forAdmins(std::string title, std::string path, ScreenHandler handler);
// A refusal in its own element, empty without one.
Html refusal(std::string_view id, const std::string& error);
// "2026/12/31 18:00:05" in Japan time, or empty.
std::string japanStamp(std::string_view iso);

void addUserScreen(Screens& screens);
void addModuleScreen(Screens& screens);
void addSettingsScreen(Screens& screens);
void addActivityScreen(Screens& screens);
void addDatabaseScreen(Screens& screens);
void addSecretScreen(Screens& screens);
}
