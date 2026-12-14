// AIHOT MCP tools are not part of this playstyle.
//
// The news fetch/format modules stay compiled for the historical app, but none
// of the self.news.* tools are advertised or dispatched by Xiaozhi any more.
#include "apps/aihot/aihot_mcp.h"

namespace aihot {

size_t tool_count() { return 0; }

const char *tool_schema(size_t) { return nullptr; }

std::string call(const char *, const cJSON *) { return {}; }

}  // namespace aihot
