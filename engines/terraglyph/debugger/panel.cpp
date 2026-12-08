/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

// The ImGui debug panel (WP-131): windows over the game's state. Each reads
// through the engine's getters and writes nothing itself: a control queues a
// debug command, in the test_script verbs' form, which the run loop runs
// through the debug tools (debug_tools.cpp) before its next tick. So the
// panel changes state only as the console and the script do.

#include "backends/imgui/imgui.h"
#include "common/debug.h"
#include "common/system.h"
#include "common/str.h"
#include "common/ustr.h"
#include "common/util.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/debugger/panel.h"
#include "terraglyph/debugger/tools.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/audio/sound.h"
#include "terraglyph/formats/sound_archive.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {

struct PanelState {
	bool showRoom = true;
	bool showGame = true;
	bool showClues = false;
	bool showInventory = false;
	bool showHits = true;
	bool showSound = false;
	bool showProfile = false;

	char roomFilter[64] = { 0 };
	char newKey[64] = { 0 };
	char newValue[64] = { 0 };
	char itemFilter[64] = { 0 };
	char soundFilter[64] = { 0 };
	Common::Array<Common::String> rooms; // the art file's rooms, by name
	Common::Array<Common::String> items; // object.ini's inventory objects
	Common::String profile;              // the profile text at the last refresh
};

// The ImGui callbacks are free functions with no engine object to hang the
// panel state on. Created in onImGuiInit() and freed in onImGuiCleanup(),
// which TerraglyphEngine::run() registers with setImGuiCallbacks() and
// unregisters on exit, so every engine start gets a fresh state.
PanelState *g_state = nullptr;

void queue(const Common::String &command) {
	g_engine->queueDebugCommand(command);
}

bool matches(const Common::String &name, const char *filter) {
	return !*filter || name.contains(filter) || name.hasPrefixIgnoreCase(filter);
}

/** A [Game] value that reads as a number: digits, with a leading minus. */
bool isNumber(const Common::String &value) {
	if (value.empty() || value == "-")
		return false;
	for (uint i = 0; i < value.size(); i++) {
		if (!Common::isDigit(value[i]) && !(i == 0 && value[i] == '-'))
			return false;
	}
	return true;
}

void showRoomWindow() {
	if (!ImGui::Begin("Room", &g_state->showRoom)) {
		ImGui::End();
		return;
	}
	Room *room = g_engine->getCurrentRoom();
	ImGui::Text("Current: %s", room ? room->getName().c_str() : "-");
	ImGui::Text("Own class: %s", g_engine->hasRoomClass() ? "yes" : "no");
	ImGui::Text("StartRoom: %s", g_engine->getStartRoom().empty() ? "-" : g_engine->getStartRoom().c_str());
	ImGui::Separator();

	if (g_state->rooms.empty() && g_engine->getArt()) {
		const ArtArchive *art = g_engine->getArt();
		for (uint i = 0; i < art->getRoomCount(); i++)
			g_state->rooms.push_back(art->getRoomName(i));
	}
	ImGui::InputText("Filter##room", g_state->roomFilter, sizeof(g_state->roomFilter));
	ImGui::TextDisabled("Double-click a room to go there");
	if (ImGui::BeginChild("rooms", ImVec2(0, 0), ImGuiChildFlags_Borders)) {
		for (uint i = 0; i < g_state->rooms.size(); i++) {
			const Common::String &name = g_state->rooms[i];
			if (!matches(name, g_state->roomFilter))
				continue;
			const bool current = room && room->getName() == name;
			if (ImGui::Selectable(name.c_str(), current, ImGuiSelectableFlags_AllowDoubleClick) && ImGui::IsMouseDoubleClicked(0))
				queue("room " + name);
		}
	}
	ImGui::EndChild();
	ImGui::End();
}

void showGameWindow() {
	if (!ImGui::Begin("Game values", &g_state->showGame)) {
		ImGui::End();
		return;
	}
	const Common::INIFile::SectionKeyList keys = g_engine->getGameValues();
	if (ImGui::BeginTable("game", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY,
	                      ImVec2(0, ImGui::GetContentRegionAvail().y - 3 * ImGui::GetFrameHeightWithSpacing()))) {
		ImGui::TableSetupColumn("Key");
		ImGui::TableSetupColumn("Value");
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableHeadersRow();
		for (Common::INIFile::SectionKeyList::const_iterator it = keys.begin(); it != keys.end(); ++it) {
			ImGui::PushID(it->key.c_str());
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(it->key.c_str());
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-1);
			if (it->value == "Yes" || it->value == "No") {
				// A flag reads true only for "Yes" (0x40A170).
				bool flag = it->value == "Yes";
				if (ImGui::Checkbox("##flag", &flag))
					queue(Common::String::format("game %s %s", it->key.c_str(), flag ? "Yes" : "No"));
			} else if (isNumber(it->value)) {
				int number = atoi(it->value.c_str());
				if (ImGui::InputInt("##int", &number, 1, 10, ImGuiInputTextFlags_EnterReturnsTrue))
					queue(Common::String::format("game %s %d", it->key.c_str(), number));
			} else {
				char text[128];
				Common::strlcpy(text, it->value.c_str(), sizeof(text));
				if (ImGui::InputText("##text", text, sizeof(text), ImGuiInputTextFlags_EnterReturnsTrue))
					queue(Common::String::format("game %s %s", it->key.c_str(), text));
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	ImGui::Text("%u values", keys.size());
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.4f);
	ImGui::InputText("##newkey", g_state->newKey, sizeof(g_state->newKey));
	ImGui::SameLine();
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.6f);
	ImGui::InputText("##newvalue", g_state->newValue, sizeof(g_state->newValue));
	ImGui::SameLine();
	if (ImGui::Button("Set") && g_state->newKey[0]) {
		queue(Common::String::format("game %s %s", g_state->newKey, g_state->newValue));
		g_state->newKey[0] = g_state->newValue[0] = 0;
	}
	ImGui::End();
}

void showCluesWindow() {
	if (!ImGui::Begin("Clues", &g_state->showClues)) {
		ImGui::End();
		return;
	}
	ImGui::Text("Villain: %s", g_engine->getGameString("Whodunit").empty() ? "-" : g_engine->getGameString("Whodunit").c_str());
	// CluesFound0-4 and ClueOwners0-4 (game +0xB0, +0xD8).
	for (uint i = 0; i < 5; i++) {
		const Common::String clue = g_engine->getGameString(Common::String::format("CluesFound%u", i));
		const Common::String owner = g_engine->getGameString(Common::String::format("ClueOwners%u", i));
		ImGui::Text("%u: %s from %s", i, clue.empty() ? "-" : clue.c_str(), owner.empty() ? "-" : owner.c_str());
	}
	ImGui::Separator();
	ImGui::TextDisabled("Give the clue a suspect gives, once");
	const Common::Array<Common::String> suspects = g_engine->getSuspects();
	for (uint i = 0; i < suspects.size(); i++) {
		if (i)
			ImGui::SameLine();
		ImGui::BeginDisabled(g_engine->isClueOwner(suspects[i]));
		if (ImGui::Button(suspects[i].c_str()))
			queue("clue " + suspects[i]);
		ImGui::EndDisabled();
	}
	ImGui::End();
}

void showInventoryWindow() {
	if (!ImGui::Begin("Inventory", &g_state->showInventory)) {
		ImGui::End();
		return;
	}
	const Inventory *inv = g_engine->getInventory();
	if (!inv) {
		ImGui::TextUnformatted("No inventory yet");
		ImGui::End();
		return;
	}
	for (uint i = 0; i < Inventory::kSlotCount; i++) {
		const Common::String &slot = inv->getSlot(i);
		ImGui::PushID(i);
		ImGui::Text("Slot %u: %s", i, slot.empty() ? "-" : slot.c_str());
		if (!slot.empty()) {
			ImGui::SameLine();
			if (ImGui::SmallButton("Take"))
				queue("take " + slot);
		}
		ImGui::PopID();
	}
	ImGui::Text("Cursor: %s", inv->getCursor().empty() ? "-" : inv->getCursor().c_str());
	ImGui::Separator();

	if (g_state->items.empty())
		g_state->items = g_engine->getInventoryObjectNames();
	ImGui::InputText("Filter##item", g_state->itemFilter, sizeof(g_state->itemFilter));
	if (ImGui::BeginChild("items", ImVec2(0, 0), ImGuiChildFlags_Borders)) {
		for (uint i = 0; i < g_state->items.size(); i++) {
			if (!matches(g_state->items[i], g_state->itemFilter))
				continue;
			ImGui::PushID(i);
			if (ImGui::SmallButton("Give"))
				queue("give " + g_state->items[i]);
			ImGui::SameLine();
			ImGui::TextUnformatted(g_state->items[i].c_str());
			ImGui::PopID();
		}
	}
	ImGui::EndChild();
	ImGui::End();
}

void showHitsWindow() {
	if (!ImGui::Begin("Hits", &g_state->showHits)) {
		ImGui::End();
		return;
	}
	bool overlay = g_engine->getHitOverlay();
	if (ImGui::Checkbox("Hit overlay", &overlay))
		queue(overlay ? "hits on" : "hits off");
	ImGui::TextDisabled("exit green, clickable yellow, inventory cyan, requires magenta,");
	ImGui::TextDisabled("character orange, ghost white, toolbar blue; layers untinted");
	ImGui::Separator();

	// The sprite a click at the game's mouse reaches now.
	Room *room = g_engine->getCurrentRoom();
	const Common::Point mouse = g_engine->getMousePos();
	ImGui::Text("Mouse: %d, %d", mouse.x, mouse.y);
	const int s = room ? room->hitTest(mouse.x, mouse.y) : -1;
	if (s < 0) {
		ImGui::TextUnformatted("Nothing under the mouse");
	} else {
		ImGui::Text("Sprite %d: %s", s, getHitKindName(room->getKind(s)));
		ImGui::Text("Object: %s", room->getObjectName(s).empty() ? "-" : room->getObjectName(s).c_str());
		ImGui::Text("Label: %s", room->getLabel(s).empty() ? "-" : room->getLabel(s).c_str());
		ImGui::Text("Destination: %s", room->getDestination(s).empty() ? "-" : room->getDestination(s).c_str());
		ImGui::Text("Rollover: %s", room->getRollover(s).empty() ? "-" : room->getRollover(s).c_str());
		ImGui::Text("Hit type: %d", room->getHitType(s));
	}
	ImGui::End();
}

void showSoundWindow() {
	if (!ImGui::Begin("Sound and movies", &g_state->showSound)) {
		ImGui::End();
		return;
	}
	if (ImGui::BeginTabBar("media")) {
		if (ImGui::BeginTabItem("Sounds")) {
			if (ImGui::Button("Stop"))
				queue("sound_stop");
			ImGui::SameLine();
			ImGui::InputText("Filter##sound", g_state->soundFilter, sizeof(g_state->soundFilter));
			const Sound *sound = g_engine->getSound();
			if (sound && ImGui::BeginChild("clips", ImVec2(0, 0), ImGuiChildFlags_Borders)) {
				static const char *const kFiles[] = { "sfx", "voice", "music" };
				for (uint f = 0; f < Sound::kFileCount; f++) {
					const Common::Array<SoundArchive::Clip> &clips = sound->getArchive((Sound::File)f).getClips();
					for (uint i = 0; i < clips.size(); i++) {
						if (!matches(clips[i].name, g_state->soundFilter))
							continue;
						ImGui::PushID((int)(f * 100000 + i));
						if (ImGui::SmallButton("Play"))
							queue("sound " + clips[i].name);
						ImGui::SameLine();
						ImGui::Text("%-5s %s", kFiles[f], clips[i].name.c_str());
						ImGui::PopID();
					}
				}
			}
			if (sound)
				ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Movies")) {
			ImGui::TextDisabled("BK.<id>; the room comes back after it");
			// 0x42DE10: ids 0-74.
			for (int id = 0; id <= 74; id++) {
				if (id % 10)
					ImGui::SameLine();
				if (ImGui::Button(Common::String::format("%02d", id).c_str()))
					queue(Common::String::format("movie %d", id));
			}
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::End();
}

void showProfileWindow() {
	if (!ImGui::Begin("Profile", &g_state->showProfile)) {
		ImGui::End();
		return;
	}
	// Read on request, not every frame: building it walks the whole game.
	if (ImGui::Button("Refresh") || g_state->profile.empty())
		g_state->profile = g_engine->getProfileText();
	ImGui::SameLine();
	if (ImGui::Button("Copy"))
		g_system->setTextInClipboard(Common::U32String(g_state->profile));
	ImGui::SameLine();
	ImGui::TextDisabled("as a save holds it (the original's <name>.sav)");
	if (ImGui::BeginChild("profile", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
		ImGui::TextUnformatted(g_state->profile.c_str());
	ImGui::EndChild();
	ImGui::End();
}

} // End of anonymous namespace

void onImGuiInit() {
	ImGui::GetIO().Fonts->AddFontDefault();
	g_state = new PanelState();
}

void onImGuiRender() {
	if (!debugChannelSet(-1, kDebugImGui)) {
		ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse;
		return;
	}
	if (!g_state)
		return;
	ImGui::GetIO().ConfigFlags &= ~(ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse);

	if (ImGui::BeginMainMenuBar()) {
		if (ImGui::BeginMenu("View")) {
			ImGui::MenuItem("Room", nullptr, &g_state->showRoom);
			ImGui::MenuItem("Game values", nullptr, &g_state->showGame);
			ImGui::MenuItem("Clues", nullptr, &g_state->showClues);
			ImGui::MenuItem("Inventory", nullptr, &g_state->showInventory);
			ImGui::MenuItem("Hits", nullptr, &g_state->showHits);
			ImGui::MenuItem("Sound and movies", nullptr, &g_state->showSound);
			ImGui::MenuItem("Profile", nullptr, &g_state->showProfile);
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}

	if (g_state->showRoom)
		showRoomWindow();
	if (g_state->showGame)
		showGameWindow();
	if (g_state->showClues)
		showCluesWindow();
	if (g_state->showInventory)
		showInventoryWindow();
	if (g_state->showHits)
		showHitsWindow();
	if (g_state->showSound)
		showSoundWindow();
	if (g_state->showProfile)
		showProfileWindow();
}

void onImGuiCleanup() {
	delete g_state;
	g_state = nullptr;
}

} // End of namespace Terraglyph
