#pragma once

#include <filagine/nodes/Node.hpp>

namespace filagine::ui {

enum class PlayMode { editing, playing, paused };

struct EditorState {
	Node *selected = nullptr;
	PlayMode mode = PlayMode::editing;

	bool isPlaying() const { return mode == PlayMode::playing; }
	bool isPaused() const { return mode == PlayMode::paused; }
	bool isEditing() const { return mode == PlayMode::editing; }

	void play() { mode = PlayMode::playing; }
	void pause() { mode = PlayMode::paused; }
	void stop() {
		mode = PlayMode::editing;
		selected = nullptr;
	}

	void select(Node *n) { selected = n; }
	void deselect() { selected = nullptr; }
};

} // namespace filagine::ui
