#pragma once

#include <string>

class McpBridge;

struct McpToolResult {
	bool is_error = false;
	std::string text;
};

const char *McpServerInstructions();
const char *McpToolsListJson();
McpToolResult McpCallTool(const std::string &name, const std::string &arguments_json, McpBridge &bridge);