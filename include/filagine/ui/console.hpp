#pragma once

#include <imgui.h>

#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace filagine::ui {

class Console {
public:
	enum class Level { info, warn, error };

	struct Entry {
		Level severity;
		std::string text;
	};

	static Console &instance() {
		static Console s;
		return s;
	}

	void clear() { _entries.clear(); }

	void log(Level sev, const char *fmt, ...) {
		char buf[1024];
		va_list args;
		va_start(args, fmt);
		std::vsnprintf(buf, sizeof(buf), fmt, args);
		va_end(args);
		_entries.push_back({sev, buf});
		_scrollToBottom = true;
	}

	void info(const char *fmt, ...) {
		char buf[1024];
		va_list args;
		va_start(args, fmt);
		std::vsnprintf(buf, sizeof(buf), fmt, args);
		va_end(args);
		log(Level::info, "%s", buf);
	}

	void warn(const char *fmt, ...) {
		char buf[1024];
		va_list args;
		va_start(args, fmt);
		std::vsnprintf(buf, sizeof(buf), fmt, args);
		va_end(args);
		log(Level::warn, "%s", buf);
	}

	void error(const char *fmt, ...) {
		char buf[1024];
		va_list args;
		va_start(args, fmt);
		std::vsnprintf(buf, sizeof(buf), fmt, args);
		va_end(args);
		log(Level::error, "%s", buf);
	}

	void draw() {
		ImGui::Begin("Console");

		if (ImGui::SmallButton("Clear"))
			clear();
		ImGui::SameLine();
		ImGui::Checkbox("Info", &_showInfo);
		ImGui::SameLine();
		ImGui::Checkbox("Warn", &_showWarn);
		ImGui::SameLine();
		ImGui::Checkbox("Error", &_showError);
		ImGui::Separator();

		ImGui::BeginChild("ScrollRegion", {0, 0}, false, ImGuiWindowFlags_HorizontalScrollbar);
		for (auto &e : _entries) {
			if (e.severity == Level::info && !_showInfo)
				continue;
			if (e.severity == Level::warn && !_showWarn)
				continue;
			if (e.severity == Level::error && !_showError)
				continue;

			ImVec4 col;
			switch (e.severity) {
			case Level::info:
				col = {0.8f, 0.8f, 0.8f, 1.0f};
				break;
			case Level::warn:
				col = {1.0f, 0.85f, 0.3f, 1.0f};
				break;
			case Level::error:
				col = {1.0f, 0.3f, 0.3f, 1.0f};
				break;
			}
			ImGui::PushStyleColor(ImGuiCol_Text, col);
			ImGui::TextUnformatted(e.text.c_str());
			ImGui::PopStyleColor();
		}

		if (_scrollToBottom) {
			ImGui::SetScrollHereY(1.0f);
			_scrollToBottom = false;
		}
		ImGui::EndChild();

		ImGui::End();
	}

	const std::vector<Entry> &entries() const { return _entries; }

private:
	Console() = default;
	std::vector<Entry> _entries;
	bool _scrollToBottom = false;
	bool _showInfo = true;
	bool _showWarn = true;
	bool _showError = true;
};

} // namespace filagine::ui
