// AIHOT MCP interface. This playstyle exposes no self.news.* tools.
#pragma once

#include <cstddef>
#include <string>

struct cJSON;

namespace aihot {
size_t tool_count();
const char *tool_schema(size_t index);
// Returns an MCP result object, or empty for a tool owned by another module.
std::string call(const char *name, const cJSON *arguments);
}  // namespace aihot
