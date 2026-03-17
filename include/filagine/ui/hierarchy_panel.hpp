#pragma once

#include <filagine/nodes/SceneTree.hpp>
#include <filagine/ui/editor_state.hpp>

#include <imgui.h>

#include <cstring>
#include <memory>
#include <string>

namespace filagine::ui {

class HierarchyPanel {
public:
	void draw(SceneTree &tree, EditorState &state) {
		ImGui::Begin("Hierarchy");

		ImGui::TextDisabled("%s", tree.name().c_str());
		ImGui::Separator();

		// Reset per-frame deferred state
		_pendingReparentChild = nullptr;
		_pendingReparentNewParent = nullptr;

		for (auto &child : tree.root()->getChildren())
			drawNode(child, state, tree);

		// ── Drop zone at bottom: reparent to root ──────────────────────
		ImGui::Dummy(ImVec2(-1, ImGui::GetContentRegionAvail().y));
		if (ImGui::BeginDragDropTarget()) {
			if (auto *payload = ImGui::AcceptDragDropPayload("HIERARCHY_NODE")) {
				auto *dragged = *static_cast<Node **>(payload->Data);
				if (dragged && dragged->getParent() != tree.root().get()) {
					_pendingReparentChild = dragged;
					_pendingReparentNewParent = tree.root().get();
				}
			}
			ImGui::EndDragDropTarget();
		}

		// ── Apply deferred reparent (safe – tree iteration is done) ────
		if (_pendingReparentChild && _pendingReparentNewParent) {
				auto *old_parent = _pendingReparentChild->getParent();
			if (old_parent) {
				auto shared = old_parent->getChildShared(_pendingReparentChild);
				if (shared)
					_pendingReparentNewParent->addChild(std::move(shared));
			}
		}

		// ── Deselect on empty-space click ──────────────────────────────
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() &&
		    !ImGui::IsAnyItemHovered())
			state.deselect();

		// ── Right-click on empty space → add to root ───────────────────
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && ImGui::IsWindowHovered() &&
		    !ImGui::IsAnyItemHovered()) {
			_contextTarget = tree.root().get();
			_wantsContextMenu = true;
		}

		if (_wantsContextMenu) {
			ImGui::OpenPopup("hierarchy_ctx");
			_wantsContextMenu = false;
		}

		drawContextMenu(tree, state);
		drawRenamePopup();

		// ── Delete key ─────────────────────────────────────────────────
		if (state.selected && state.selected != tree.root().get() &&
		    ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete))
			deleteNode(state.selected, tree, state);

		// ── F2 to rename ───────────────────────────────────────────────
		if (state.selected && state.selected != tree.root().get() &&
		    ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_F2))
			beginRename(state.selected);

		ImGui::End();
	}

private:
	// ── Draw a single tree node (recursive) ────────────────────────────
	void drawNode(const std::shared_ptr<Node> &n, EditorState &state, SceneTree &tree) {
		ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
		                           ImGuiTreeNodeFlags_SpanAvailWidth |
		                           ImGuiTreeNodeFlags_DefaultOpen;

		if (n->getChildren().empty())
			flags |= ImGuiTreeNodeFlags_Leaf;
		if (state.selected == n.get())
			flags |= ImGuiTreeNodeFlags_Selected;

		bool open = ImGui::TreeNodeEx(n.get(), flags, "%s", n->getName().c_str());

		// Selection
		if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
			state.select(n.get());

		// Right-click → context menu
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
			_contextTarget = n.get();
			state.select(n.get());
			_wantsContextMenu = true;
		}

		// ── Drag source ────────────────────────────────────────────────
		if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
			Node *raw = n.get();
			ImGui::SetDragDropPayload("HIERARCHY_NODE", &raw, sizeof(Node *));
			ImGui::Text("%s", n->getName().c_str());
			ImGui::EndDragDropSource();
		}

		// ── Drop target ────────────────────────────────────────────────
		if (ImGui::BeginDragDropTarget()) {
			if (auto *payload = ImGui::AcceptDragDropPayload("HIERARCHY_NODE")) {
				auto *dragged = *static_cast<Node **>(payload->Data);
				if (dragged && dragged != n.get() && !isAncestor(dragged, n.get())) {
					_pendingReparentChild = dragged;
					_pendingReparentNewParent = n.get();
				}
			}
			ImGui::EndDragDropTarget();
		}

		if (open) {
			for (auto &child : n->getChildren())
				drawNode(child, state, tree);
			ImGui::TreePop();
		}
	}

	// ── Context menu ───────────────────────────────────────────────────
	void drawContextMenu(SceneTree &tree, EditorState &state) {
		if (!ImGui::BeginPopup("hierarchy_ctx"))
			return;

		filament::Engine *engine = tree.root()->getEngine();
		Node *target = _contextTarget;

		if (ImGui::BeginMenu("Add Child")) {
			if (ImGui::MenuItem("Node"))
				addChildOfType<Node>(target, engine, state);
			if (ImGui::MenuItem("Mesh"))
				addChildOfType<MeshNode>(target, engine, state);
			if (ImGui::MenuItem("Camera"))
				addChildOfType<CameraNode>(target, engine, state);
			if (ImGui::MenuItem("Directional Light"))
				addChildOfType<DirectionalLightNode>(target, engine, state);
			if (ImGui::MenuItem("Point Light"))
				addChildOfType<PointLightNode>(target, engine, state);
			if (ImGui::MenuItem("Environment"))
				addChildOfType<EnvironmentNode>(target, engine, state);
			ImGui::EndMenu();
		}

		// Don't allow rename/duplicate/delete on root
		if (target != tree.root().get()) {
			ImGui::Separator();

			if (ImGui::MenuItem("Rename", "F2"))
				beginRename(target);

			if (ImGui::MenuItem("Duplicate"))
				duplicateNode(target, tree, state);

			ImGui::Separator();

			if (ImGui::MenuItem("Delete", "Del"))
				deleteNode(target, tree, state);
		}

		ImGui::EndPopup();
	}

	// ── Rename modal ───────────────────────────────────────────────────
	void drawRenamePopup() {
		if (_openRenamePopup) {
			ImGui::OpenPopup("Rename Node");
			_openRenamePopup = false;
		}

		if (ImGui::BeginPopupModal("Rename Node", nullptr,
		                            ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("New name:");
			if (_focusRename) {
				ImGui::SetKeyboardFocusHere();
				_focusRename = false;
			}
			bool enter = ImGui::InputText("##rename", _renameBuf, sizeof(_renameBuf),
			                              ImGuiInputTextFlags_EnterReturnsTrue);

			if (enter || ImGui::Button("OK")) {
				if (_renameTarget && _renameBuf[0] != '\0')
					_renameTarget->setName(_renameBuf);
				_renameTarget = nullptr;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel")) {
				_renameTarget = nullptr;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	// ── Helpers ────────────────────────────────────────────────────────
	template <typename T>
	void addChildOfType(Node *parent, filament::Engine *engine, EditorState &state) {
		auto child = std::make_shared<T>(engine);
		state.select(child.get());
		parent->addChild(std::move(child));
	}

	void beginRename(Node *target) {
		_renameTarget = target;
		std::strncpy(_renameBuf, target->getName().c_str(), sizeof(_renameBuf) - 1);
		_renameBuf[sizeof(_renameBuf) - 1] = '\0';
		_openRenamePopup = true;
		_focusRename = true;
	}

	void deleteNode(Node *target, SceneTree &tree, EditorState &state) {
		if (!target || target == tree.root().get())
			return;
		Node *parent = target->getParent();
		if (!parent)
			return;

		if (state.selected == target)
			state.deselect();

		auto shared = parent->getChildShared(target);
		if (shared)
			parent->removeChild(shared);
	}

	void duplicateNode(Node *target, SceneTree &tree, EditorState &state) {
		if (!target || target == tree.root().get())
			return;
		Node *parent = target->getParent();
		if (!parent)
			parent = tree.root().get();

		filament::Engine *engine = tree.root()->getEngine();
		auto copy = std::make_shared<Node>(engine, target->getName() + " (Copy)");
		copy->setTransform(target->getPosition(), target->getRotation(), target->getScale());
		state.select(copy.get());
		parent->addChild(std::move(copy));
	}

	/// Returns true if `potential_ancestor` is an ancestor of `target`.
	static bool isAncestor(Node *potential_ancestor, Node *target) {
		for (Node *p = target; p; p = p->getParent())
			if (p == potential_ancestor)
				return true;
		return false;
	}

	// ── State ──────────────────────────────────────────────────────────
	Node *_contextTarget              = nullptr;
	bool  _wantsContextMenu           = false;

	Node *_renameTarget               = nullptr;
	bool  _openRenamePopup            = false;
	bool  _focusRename                = false;
	char  _renameBuf[256]             = {};

	Node *_pendingReparentChild       = nullptr;
	Node *_pendingReparentNewParent   = nullptr;
};

} // namespace filagine::ui
