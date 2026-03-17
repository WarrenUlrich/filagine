#pragma once

#include <filagine/ui/console.hpp>
#include <filagine/ui/editor_state.hpp>

#include <imgui.h>

namespace filagine::ui {

class Toolbar {
public:
	bool showDemo = false;

	void draw(EditorState &state) {
		if (!ImGui::BeginMenuBar())
			return;

		drawMenus();
		drawPlayControls(state);

		ImGui::EndMenuBar();
	}

private:
	void drawMenus() {
		if (ImGui::BeginMenu("File")) {
			if (ImGui::MenuItem("New Scene"))
				Console::instance().info("New Scene (not yet implemented)");
			if (ImGui::MenuItem("Open Scene"))
				Console::instance().info("Open Scene (not yet implemented)");
			ImGui::Separator();
			if (ImGui::MenuItem("Save"))
				Console::instance().info("Save (not yet implemented)");
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("View")) {
			ImGui::MenuItem("ImGui Demo", nullptr, &showDemo);
			ImGui::EndMenu();
		}
	}

	void drawPlayControls(EditorState &state) {
		float avail = ImGui::GetContentRegionAvail().x;
		float btn_w = 60.0f;
		float group_w = btn_w * 3.0f + ImGui::GetStyle().ItemSpacing.x * 2.0f;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - group_w) * 0.5f);

		bool playing = state.isPlaying();
		bool paused = state.isPaused();

		if (playing || paused)
			ImGui::PushStyleColor(ImGuiCol_Button, {0.2f, 0.6f, 0.2f, 1.0f});

		if (ImGui::SmallButton(playing ? "Playing" : "Play")) {
			if (state.isEditing()) {
				state.play();
				Console::instance().info("Play mode started");
			}
		}

		if (playing || paused)
			ImGui::PopStyleColor();

		ImGui::SameLine();

		if (paused)
			ImGui::PushStyleColor(ImGuiCol_Button, {0.7f, 0.6f, 0.1f, 1.0f});

		if (ImGui::SmallButton(paused ? "Paused" : "Pause")) {
			if (state.isPlaying()) {
				state.pause();
				Console::instance().info("Paused");
			} else if (state.isPaused()) {
				state.play();
				Console::instance().info("Resumed");
			}
		}

		if (paused)
			ImGui::PopStyleColor();

		ImGui::SameLine();

		if (ImGui::SmallButton("Stop")) {
			if (!state.isEditing()) {
				state.stop();
				Console::instance().info("Stopped");
			}
		}
	}
};

} // namespace filagine::ui
