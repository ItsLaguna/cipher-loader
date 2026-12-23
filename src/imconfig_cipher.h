// ImGui config: a failed ImGui check is logged instead of aborting the game.
#pragma once
void imgui_failed(const char *expr, const char *file, int line);
#define IM_ASSERT(_EXPR) ((_EXPR) ? (void)0 : imgui_failed(#_EXPR, __FILE__, __LINE__))
