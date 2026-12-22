#pragma once
// Notification templates and their rendering (modules/notification/routes.ts, core/template-engine.ts).
#include <string>
#include <string_view>
#include "portus/json.hpp"
#include "session.hpp"

namespace actio::collab {
// Every template, oldest first.
portus::Json listTemplates(Session db);
// 404 "Template not found" when absent.
portus::Json readTemplate(Session db, std::string_view id);
portus::Json createTemplate(Session db, std::string_view user, const portus::Json& input);
// Change the submitted fields. Null keeps a stored value, except codeBlockLang, which it clears.
portus::Json updateTemplate(Session db, std::string_view id, const portus::Json& input);
// Delete a template and return its event. 404 when absent, 400 for a default one.
std::string deleteTemplate(Session db, std::string_view id);

// {title, body, useCodeBlock, codeBlockLang} for POST /templates/preview: a stored template, else a built-in one,
// else the event and its data.
portus::Json previewTemplate(Session db, const portus::Json& input);

// Replace each {key} by its value in the order of Object.entries, with JavaScript's replaceAll rules.
std::string substituteVars(std::string text, const portus::Json& vars);
// Wrap the body for the platform's code block.
std::string applyCodeBlock(const std::string& body, std::string_view language, std::string_view platform);
}
