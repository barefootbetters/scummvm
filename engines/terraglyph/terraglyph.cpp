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

#include "terraglyph/terraglyph.h"
#ifdef USE_IMGUI
#include "terraglyph/debugger/panel.h"
#endif
#include "terraglyph/audio/sound.h"
#include "terraglyph/console.h"
#include "terraglyph/formats/art_archive.h"
#include "terraglyph/formats/cel.h"
#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/metaengine.h"
#include "terraglyph/mmfw/anim.h"
#include "terraglyph/mmfw/film.h"
#include "terraglyph/mmfw/input.h"
#include "terraglyph/mmfw/picture.h"
#include "terraglyph/mmfw/room.h"
#include "terraglyph/mmfw/script.h"
#include "terraglyph/mmfw/sound.h"
#include "terraglyph/rooms/class.h"
#include "terraglyph/rooms/common/accusation.h"
#include "terraglyph/rooms/common/menu.h"
#include "terraglyph/rooms/common/options.h"
#include "terraglyph/rooms/common/setup/setup.h"
#include "terraglyph/rooms/common/signin.h"
#include "terraglyph/rooms/script.h"
#include "terraglyph/toolbar.h"
#include "audio/audiostream.h"
#include "common/algorithm.h"
#include "common/config-manager.h"
#include "common/file.h"
#include "image/bmp.h"
#include "common/debug-channels.h"
#include "common/endian.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/system.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "graphics/framelimiter.h"
#include "graphics/managed_surface.h"
#include "graphics/pixelformat.h"
#include "graphics/wincursor.h"

namespace Terraglyph {

TerraglyphEngine *g_engine;

TerraglyphEngine::TerraglyphEngine(OSystem *syst, const TerraglyphGameDescription *gameDesc) : Engine(syst),
	_gameDescription(gameDesc), _randomSource("Terraglyph"), _art(nullptr), _currentRoom(nullptr), _tickBase(0), _ticksDone(0), _hover(-1), _lastHover(-1), _sound(nullptr), _script(nullptr), _inventory(nullptr) {
	g_engine = this;

	// Gen 1 discs keep the game files in a "scooby" directory, and detection
	// accepts the disc root, so search that directory too.
	const Common::FSNode gameDataDir(ConfMan.getPath("path"));
	SearchMan.addSubDirectoryMatching(gameDataDir, "scooby");
}

TerraglyphEngine::~TerraglyphEngine() {
	for (Common::HashMap<Common::String, RoomClass *>::iterator it = _roomClasses.begin(); it != _roomClasses.end(); ++it)
		delete it->_value;
	delete _inventory;
	delete _script;
	delete _music;
	delete _sound;
	_room.free();
	_hitFrame.free();
	delete _currentRoom;
	delete _art;
	for (MmfwPictures *p : _pictures)
		delete p;
	for (MmfwSounds *s : _sounds)
		delete s;
	for (MmfwFilms *f : _films)
		delete f;
	delete _cursors;
	delete _scripts;
	delete _scriptsArchive;
	for (MmfwArchive *a : _mmfw)
		delete a;
}

uint32 TerraglyphEngine::getFeatures() const {
	return _gameDescription->desc.flags;
}

Common::String TerraglyphEngine::getGameId() const {
	return _gameDescription->desc.gameId;
}

TerraglyphGeneration TerraglyphEngine::getGeneration() const {
	return _gameDescription->generation;
}

MmfwArchive *TerraglyphEngine::getMmfw(const Common::String &fileName) const {
	for (MmfwArchive *a : _mmfw) {
		if (a->getFileName().equalsIgnoreCase(fileName))
			return a;
	}
	return nullptr;
}

const MmfwPictures *TerraglyphEngine::getPictures(const MmfwArchive *archive) const {
	for (const MmfwPictures *p : _pictures) {
		if (&p->getArchive() == archive)
			return p;
	}
	return nullptr;
}

bool TerraglyphEngine::showPicture(const MmfwPictures &pictures, uint index) {
	Graphics::ManagedSurface picture;
	if (!pictures.decode(index, picture))
		return false;

	Graphics::ManagedSurface frame(_system->getWidth(), _system->getHeight(), _system->getScreenFormat());
	frame.clear(frame.format.RGBToColor(0, 0, 0));
	frame.blitFrom(picture, Common::Point(0, 0));
	_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);

	if (debugChannelSet(1, kDebugGraphics)) {
		const Graphics::Surface *screen = _system->lockScreen();
		debugC(1, kDebugGraphics, "picture %s %s shown, screen md5 %s", pictures.getArchive().getFileName().c_str(),
		       pictures.getArchive().getMemberAt(index).name.c_str(), screen ? hashRgba(*screen).c_str() : "-");
		_system->unlockScreen();
	}
	return true;
}

const MmfwSounds *TerraglyphEngine::getSounds(const MmfwArchive *archive) const {
	for (const MmfwSounds *s : _sounds) {
		if (&s->getArchive() == archive)
			return s;
	}
	return nullptr;
}

bool TerraglyphEngine::playSound(const MmfwSounds &sounds, uint index) {
	return playSound(sounds, index, _soundHandle);
}

bool TerraglyphEngine::playSound(const MmfwSounds &sounds, uint index, Audio::SoundHandle &handle) {
	Audio::SeekableAudioStream *stream = sounds.createAudioStream(index);
	if (!stream)
		return false;

	const bool isSpeech = isSpeechSound(sounds, index);
	debugC(1, kDebugAudio, "sound %s %s playing, %s, %d ms", sounds.getArchive().getFileName().c_str(),
	       sounds.getArchive().getMemberAt(index).name.c_str(), isSpeech ? "speech" : "effect", stream->getLength().msecs());
	if (_mixer->isSoundHandleActive(handle))
		debugC(1, kDebugAudio, "sound stopped");
	_mixer->stopHandle(handle);
	_mixer->playStream(isSpeech ? Audio::Mixer::kSpeechSoundType : Audio::Mixer::kSFXSoundType, &handle, stream);
	return true;
}

bool TerraglyphEngine::isSpeechSound(const MmfwSounds &sounds, uint index) {
	// Which sounds are music is in the scripts, so a sound with lip sync has
	// the speech volume and any other the effects volume.
	return sounds.getInfo(index).lipSyncSize != 0;
}

// D1: music, dialog and effects, by MmfwSoundScene's sliders.
const char *const TerraglyphEngine::kSliderVolumeKeys[3] = { "music_volume", "speech_volume", "sfx_volume" };

void TerraglyphEngine::setSoundKnobs(MmfwSoundScene &scene) {
	for (uint k = 0; k < MmfwSoundScene::kSliders; k++) {
		if (scene.getSlider(k).isLoaded())
			scene.getSlider(k).setValue(ConfMan.getInt(kSliderVolumeKeys[k]) * 4);
	}
}

int TerraglyphEngine::setSliderVolume(const MmfwSoundScene &scene, uint which) {
	const int volume = scene.getSlider(which).getValue() / 4;
	ConfMan.setInt(kSliderVolumeKeys[which], volume);
	syncSoundSettings();
	return volume;
}

void TerraglyphEngine::stopSound() {
	if (_mixer->isSoundHandleActive(_soundHandle))
		debugC(1, kDebugAudio, "sound stopped");
	_mixer->stopHandle(_soundHandle);
}

Common::Array<const MmfwArchive *> TerraglyphEngine::getResourceArchives() const {
	Common::Array<const MmfwArchive *> archives;
	for (const MmfwPictures *p : _pictures)
		archives.push_back(&p->getArchive());
	for (const MmfwSounds *s : _sounds)
		archives.push_back(&s->getArchive());
	return archives;
}

Common::String TerraglyphEngine::describeResource(uint32 value, bool picture) const {
	MmfwScripts::Resource r;
	r.value = value;
	if (r.isNone())
		return "none";
	const MmfwArchive *a = MmfwScripts::findResource(getResourceArchives(), r, picture);
	if (!a)
		return Common::String::format("0x%08x, in no open %s archive", value, picture ? "pictures" : "sounds");
	return Common::String::format("%s %u %s", a->getFileName().c_str(), r.getMember(), a->getMemberAt(r.getMember()).name.c_str());
}

bool TerraglyphEngine::composeMainMenu(Graphics::ManagedSurface &frame, Common::String &summary) const {
	if (!_scripts) {
		warning("MMFW: no scripts, so no main menu");
		return false;
	}
	MmfwMainMenu menu;
	if (!menu.load(*_scripts, *this, summary))
		return false;
	menu.compose(frame);
	return true;
}

void TerraglyphEngine::showGameCursor(uint32 id) {
	if (id == _cursorShown)
		return;
	_cursorShown = id;
	_cursorFrame = 0;
	_cursorFrameAt = _system->getMillis();
	const MmfwCursors::Cursor *c = _cursors ? _cursors->find(id) : nullptr;
	const bool alpha = _system->hasFeature(OSystem::kFeatureCursorAlpha);
	if (c && alpha) {
		CursorMan.replaceCursor(c->frames[0]->rawSurface(), c->hotX, c->hotY, 0);
		debugC(2, kDebugGraphics, "cursor %u %s shown", id, c->name.c_str());
		return;
	}
	// ScummVM's own arrow, with a warning once for each cursor.
	if (Common::find(_cursorsWarned.begin(), _cursorsWarned.end(), id) == _cursorsWarned.end()) {
		_cursorsWarned.push_back(id);
		if (!alpha)
			warning("%s: this backend can't draw a cursor with alpha, so cursor %u is ScummVM's arrow", getGameId().c_str(), id);
		else
			warning("%s: there is no cursor %u, so ScummVM's arrow is shown", getGameId().c_str(), id);
	}
	// It is 8-bit; made 32-bit, as the game's are, every renderer draws it.
	Graphics::Cursor *arrow = Graphics::makeDefaultWinCursor();
	Graphics::ManagedSurface s(arrow->getWidth(), arrow->getHeight(), Graphics::PixelFormat::createFormatRGBA32());
	const byte *pixels = arrow->getSurface(), *palette = arrow->getPalette();
	const uint first = arrow->getPaletteStartIndex(), count = arrow->getPaletteCount();
	for (int y = 0; y < s.h; y++) {
		for (int x = 0; x < s.w; x++) {
			const byte index = pixels[y * s.w + x];
			uint32 v = 0;
			if (index != arrow->getKeyColor() && index >= first && index < first + count)
				v = s.format.ARGBToColor(255, palette[3 * (index - first)], palette[3 * (index - first) + 1], palette[3 * (index - first) + 2]);
			s.setPixel(x, y, v);
		}
	}
	CursorMan.replaceCursor(s.rawSurface(), arrow->getHotspotX(), arrow->getHotspotY(), 0);
	delete arrow;
}

void TerraglyphEngine::animateGameCursor() {
	const MmfwCursors::Cursor *c = _cursors ? _cursors->find(_cursorShown) : nullptr;
	if (!c || c->frames.size() < 2 || c->frameTime == 0 || !_system->hasFeature(OSystem::kFeatureCursorAlpha))
		return;
	const uint32 now = _system->getMillis();
	if (now - _cursorFrameAt < c->frameTime)
		return;
	_cursorFrameAt = now;
	_cursorFrame = (_cursorFrame + 1) % c->frames.size();
	CursorMan.replaceCursor(c->frames[_cursorFrame]->rawSurface(), c->hotX, c->hotY, 0);
}

void TerraglyphEngine::runMenuInputCheck() {
	// The main menu's input with no window or mouse: each button under the
	// mouse, pressed and released, as the game's region handles it.
	MmfwMainMenu menu;
	Common::String summary;
	if (!_scripts || !menu.load(*_scripts, *this, summary)) {
		debugC(3, kDebugGraphics, "menu input: FAIL, no menu");
		return;
	}
	const auto cursorName = [this](uint32 id) {
		const MmfwCursors::Cursor *c = _cursors ? _cursors->find(id) : nullptr;
		return Common::String::format("%u %s", id, c ? c->name.c_str() : "(missing)");
	};
	// Each cursor the menu asks for, as a launch would show it.
	Common::Array<uint32> wanted;
	const uint32 background = MmfwMainMenu::kBackgroundCursor;
	wanted.push_back(background);
	for (uint i = 0; i < menu.getButtonCount(); i++) {
		if (Common::find(wanted.begin(), wanted.end(), menu.getButton(i).record.cursor) == wanted.end())
			wanted.push_back(menu.getButton(i).record.cursor);
	}
	for (uint32 id : wanted) {
		if (!_cursors || !_cursors->find(id))
			warning("%s: there is no cursor %u, so a launch shows ScummVM's arrow for it", getGameId().c_str(), id);
	}
	const auto look = [this, &menu](uint index) {
		const MmfwMainMenu::Button &b = menu.getButton(index);
		Graphics::ManagedSurface frame;
		menu.compose(frame);
		return Common::String::format("state %u %s, menu md5 %s", b.state, describeResource(b.record.pictures[b.state].value, true).c_str(),
		                              hashRgba(frame.rawSurface()).c_str());
	};

	uint failed = 0, clicks = 0;
	Common::Point off;
	if (!menu.findOffPoint(off)) {
		debugC(3, kDebugGraphics, "menu input: FAIL, no point off the buttons");
		return;
	}
	menu.mouseMove(off, false);
	debugC(3, kDebugGraphics, "menu input: off the buttons at (%d, %d), cursor %s", off.x, off.y, cursorName(menu.getCursorId()).c_str());
	if (menu.getCursorId() != MmfwMainMenu::kBackgroundCursor)
		failed++;

	for (uint i = 0; i < menu.getButtonCount(); i++) {
		const MmfwMainMenu::Button &b = menu.getButton(i);
		const uint32 id = b.record.id;
		Common::Point p;
		if (!menu.findPoint(i, p)) {
			debugC(3, kDebugGraphics, "menu input: button %u FAIL, no opaque point", id);
			failed++;
			continue;
		}
		MmfwMainMenu::Changes c = menu.mouseMove(p, false);
		MmfwScripts::Resource sound;
		const Common::String voice = menu.getRolloverSound(id, sound) ? describeResource(sound.value, false) : Common::String("none");
		debugC(3, kDebugGraphics, "menu input: button %u at (%d, %d) under the mouse: %s, cursor %s, sound %s", id, p.x, p.y, look(i).c_str(),
		       cursorName(menu.getCursorId()).c_str(), voice.c_str());
		if (c.entered != (int)id || b.state != MmfwMainMenu::kUnderMouse || menu.getCursorId() != b.record.cursor)
			failed++;

		menu.mouseDown(p);
		debugC(3, kDebugGraphics, "menu input: button %u pressed: %s", id, look(i).c_str());
		if (b.state != MmfwMainMenu::kPressed)
			failed++;

		c = menu.mouseUp(p);
		debugC(3, kDebugGraphics, "menu input: button %u released: %s, click %d, to %s", id, look(i).c_str(), c.clicked,
		       menu.describeClick(*_scripts, id).c_str());
		if (c.clicked == (int)id)
			clicks++;
		else
			failed++;

		c = menu.mouseMove(off, false);
		debugC(3, kDebugGraphics, "menu input: button %u left: %s, cursor %s", id, look(i).c_str(), cursorName(menu.getCursorId()).c_str());
		if (c.left != (int)id || b.state != MmfwMainMenu::kAtRest || menu.getCursorId() != MmfwMainMenu::kBackgroundCursor)
			failed++;
	}

	// A press on a button, released off it, isn't a click.
	Common::Point p;
	if (menu.getButtonCount() && menu.findPoint(0, p)) {
		menu.mouseDown(p);
		menu.mouseMove(off, true);
		const MmfwMainMenu::Changes c = menu.mouseUp(off);
		debugC(3, kDebugGraphics, "menu input: button %u pressed and released off it: click %d", menu.getButton(0).record.id, c.clicked);
		if (c.clicked >= 0)
			failed++;
	}
	debugC(3, kDebugGraphics, "menu input: %u buttons, %u clicks, %u failed", menu.getButtonCount(), clicks, failed);
}

void TerraglyphEngine::changeScene(int scene) {
	// 0x43CA30: the scene before becomes the previous one.
	_previousScene = _scene;
	_scene = scene;
	_sceneChanged = true;
}

bool TerraglyphEngine::isSceneBuilt(int scene) {
	return scene == kSceneMainMenu || scene == kSceneLevel || scene == kSceneQuit || scene == kSceneSignIn || scene == kSceneSound ||
	       scene == kSceneSuspects || scene == kSceneDiary || scene == kSceneGameCenter || scene == kSceneExitGame || isGenericSceneBuilt(scene);
}

bool TerraglyphEngine::isGenericSceneBuilt(int scene) {
	return scene == kSceneSouvenirShop || scene == kScenePyramidCenter || scene == kScenePyramidEntrance || scene == kScenePyramidInterior ||
	       scene == kSceneServantsChamber || scene == kSceneTown || scene == kScenePizzeria;
}

bool TerraglyphEngine::playResource(uint32 resource, Audio::SoundHandle &handle) {
	MmfwScripts::Resource r;
	r.value = resource;
	if (r.isNone())
		return false;
	const MmfwArchive *a = MmfwScripts::findResource(getResourceArchives(), r, false);
	const MmfwSounds *sounds = a ? getSounds(a) : nullptr;
	return sounds && playSound(*sounds, r.getMember(), handle);
}

namespace {

/** Each player's name as letter IDs, as the Sign In scene lists them */
Common::Array<Common::Array<uint32> > playerNames(const Common::Array<Gen2Player> &players) {
	Common::Array<Common::Array<uint32> > names;
	for (const Gen2Player &p : players) {
		Common::Array<uint32> ids;
		for (uint16 id : p.state.name)
			ids.push_back(id);
		names.push_back(ids);
	}
	return names;
}

bool sameName(const Common::Array<uint16> &a, const Common::Array<uint32> &b) {
	if (a.size() != b.size())
		return false;
	for (uint k = 0; k < a.size(); k++) {
		if (a[k] != b[k])
			return false;
	}
	return true;
}

Common::String idList(const Common::Array<uint32> &ids) {
	Common::String s;
	for (uint k = 0; k < ids.size(); k++)
		s += Common::String::format("%s%u", k ? " " : "", ids[k]);
	return s.empty() ? Common::String("none") : s;
}

} // End of anonymous namespace

TerraglyphEngine::SignInPlay TerraglyphEngine::playSignIn(const MmfwSignInScene &scene, const Common::Array<Gen2Player> &players,
														  bool linePlaying) {
	// 0x44EE70: the signed-in player saved; then the selected row's name, or
	// the typed one, looked for among the players.
	SignInPlay r;
	saveGen2Player();
	const int selected = scene.getSelectedPlayer();
	const Common::Array<uint32> &ids = selected >= 0 ? scene.getPlayer(selected) : scene.getTyped();
	for (const Gen2Player &p : players) {
		if (!sameName(p.state.name, ids))
			continue;
		// Loaded (0x43CF80): their scene from slot 2. Slot 4's music volume
		// isn't set: ScummVM's volumes are the player's (WP-154 D1).
		signInGen2(p);
		r.loaded = true;
		r.next = (int)p.state.slots[MmfwGameState::kSlotScene];
		r.line = MmfwScripts::kLinePlay;
		return r;
	}
	if (ids.empty()) {
		if (!linePlaying)
			r.line = MmfwScripts::kLineNamePrompt;
		return r;
	}
	// A new player (0x43CC70), named in characters through the map (+0xA8).
	const Common::Error err = createGen2Player(scene.toCharacters(ids), ids);
	if (err.getCode() != Common::kNoError) {
		r.fault = err.getDesc();
		return r;
	}
	r.created = true;
	r.next = kSceneLevel;
	r.line = MmfwScripts::kLinePlay;
	return r;
}

uint TerraglyphEngine::getSignInIdleLine(const MmfwSignInScene &scene, int &draw) {
	// 0x44FD10: the done prompt with a name typed; else a draw of 0 or 1
	// (0x42B950), 0 the name prompt and 1 the opening line with no players
	// or the saved-game prompt.
	draw = -1;
	if (!scene.getTyped().empty())
		return MmfwScripts::kLineDonePrompt;
	draw = _randomSource.getRandomNumber(1);
	if (draw == 0)
		return MmfwScripts::kLineNamePrompt;
	return scene.getPlayerCount() == 0 ? MmfwScripts::kLineIntro : MmfwScripts::kLineSavedPrompt;
}

bool TerraglyphEngine::deleteSignInPlayer(MmfwSignInScene &scene, Common::Array<Gen2Player> &players) {
	// 0x44F120, Delete: the selected row's player, their save deleted
	// (0x43CE70), out of the list, and the list deselected.
	const int selected = scene.getSelectedPlayer();
	if (selected < 0)
		return false;
	for (uint i = 0; i < players.size(); i++) {
		if (!sameName(players[i].state.name, scene.getPlayer(selected)))
			continue;
		debugC(1, kDebugScript, "player %s deleted, slot %d", players[i].name.c_str(), players[i].slot);
		deletePlayer(players[i].slot);
		players.remove_at(i);
		break;
	}
	scene.removePlayer(selected);
	return true;
}

MmfwMystery::Result TerraglyphEngine::chooseLevel(MmfwLevelScene &scene, uint32 id) {
	// 0x44E270: slot 3, the blocker (+0x74, 0x4117D0), the state's +0xC
	// (0x4013E0), then the save (0x43CED0).
	_gameState.slots[MmfwMystery::kSlotLevel] = id;
	scene.lock();
	const MmfwMystery::Result r = drawMystery((int)id);
	saveGen2Player();
	return r;
}

MmfwMystery::Result TerraglyphEngine::drawMystery(int level) {
	Common::String summary;
	const Common::Array<MmfwClue> clues = MmfwMystery::loadClues(*_scripts, summary);
	MmfwSeeds seeds(_randomSource);
	// D2: the culprit setting, as Scooby.ini's [Preferences] Culprit.
	const Common::String key = ConfMan.hasKey("culprit") ? ConfMan.get("culprit") : Common::String();
	const MmfwMystery::Result r = MmfwMystery::draw(clues, level, key, seeds, _gameState.slots);
	debugC(1, kDebugScript, "%s", MmfwMystery::describe(r, _gameState.slots).c_str());
	if (!r.fault.empty())
		warning("%s: the mystery is only partly drawn: %s", getGameId().c_str(), r.fault.c_str());
	return r;
}

void TerraglyphEngine::runLevelCheck() {
	// The Level scene with no window (WP-156): opened by a new player's Play
	// on Sign In, each button's voice as the mouse enters it, then a click at
	// each level, each on a fresh player. Each mystery is checked against
	// 0x4013E0's rules as kept here, apart from MmfwMystery, and its save is
	// read back. Then the culprit setting names each suspect in turn (D2).
	// The players are saves in the self-test's own save folder, which must
	// start empty; every player made is deleted.
	static const char *const kNames[] = { "spooky", "spookier", "spooktac" };
	uint failed = 0, events = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "level scene: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "level scene: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "level scene: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const auto removeAll = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "level scene: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		listGen2Players(players);
	};

	// The clues, read here apart from the mystery: each one's ID, suspect and rule.
	Common::Array<int32> clueIds, owners, rules;
	const int root = _scripts->getRoot();
	const int listIndex = root >= 0 ? _scripts->resolveObject((int32)READ_LE_UINT32(_scripts->getRecord(root, 0) + MmfwScripts::kApplicationClues)) : -1;
	Common::Array<int> list;
	if (listIndex >= 0)
		_scripts->getObjectList(listIndex, "ClueList", list);
	for (int object : list) {
		MmfwScripts::ClueInformation c;
		if (object >= 0 && _scripts->getClueInformation(object, c)) {
			clueIds.push_back(c.id);
			owners.push_back(c.suspect);
			rules.push_back(c.rule);
		}
	}
	const auto checkRules = [&](int level, const uint32 *s) -> Common::String {
		const int32 out1 = level == 0 ? 3 : level == 1 ? 4 : 5, out2 = level == 0 ? 4 : 5;
		const int32 culprit = (int32)s[7], fifteen = (int32)s[15];
		if (s[3] != (uint32)level)
			return Common::String::format("slot 3 is %u, not %d", s[3], level);
		if (culprit < 0 || culprit > 4)
			return Common::String::format("the culprit %d isn't a suspect", culprit);
		if (s[8] != 5 || s[14] != 8)
			return Common::String::format("slots 8 and 14 are %u and %u, not 5 and 8", s[8], s[14]);
		if ((int32)s[16] != out1 || (int32)s[17] != out2)
			return Common::String::format("slots 16 and 17 are %u and %u, not %d and %d", s[16], s[17], out1, out2);
		if (fifteen < 0 || fifteen > 3 || fifteen == out1 || fifteen == out2)
			return Common::String::format("slot 15 is %d: not 0-3, or left out", fifteen);
		if (s[18] != (uint32)level + 2 || s[20] != (uint32)level + 2)
			return Common::String::format("slots 18 and 20 are %u and %u, not %d", s[18], s[20], level + 2);
		uint herrings = 0;
		for (uint k = 0; k < 5; k++) {
			const int32 id = (int32)s[9 + k];
			int c = -1;
			for (uint j = 0; j < clueIds.size() && c < 0; j++)
				c = clueIds[j] == id ? (int)j : -1;
			if (c < 0)
				return Common::String::format("clue %d isn't in the ClueList", id);
			for (uint j = 0; j < k; j++) {
				if ((int32)s[9 + j] == id)
					return Common::String::format("clue %d is dealt twice", id);
			}
			// The level rule: 0 any level, 1 Spooky only, 2 any but Spooky.
			const bool allowed = rules[c] == 0 || (rules[c] == 1 && level == 0) || (rules[c] == 2 && level != 0);
			if (!allowed)
				return Common::String::format("clue %d's level rule %d isn't allowed at level %d", id, rules[c], level);
			if (owners[c] == 5)
				return Common::String::format("the final clue %d is dealt", id);
			if (owners[c] != culprit)
				herrings++;
		}
		if (herrings != (level == 0 ? 1U : 2U))
			return Common::String::format("%u red herrings, not %d", herrings, level == 0 ? 1 : 2);
		return Common::String();
	};

	const bool wasFirst = _firstSignIn;
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);

	// A new player by Sign In's Play, which opens scene 3.
	const auto signIn = [&](const char *name) {
		events++;
		changeScene(kSceneSignIn);
		MmfwSignInScene s;
		Common::String sum;
		if (!s.load(*_scripts, *this, sum))
			return false;
		listGen2Players(players);
		s.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = name; *c; c++) {
			uint32 id;
			if (s.mapCharacter(*c, id))
				s.edit(id);
		}
		const SignInPlay r = playSignIn(s, players, false);
		if (r.next >= 0)
			changeScene(r.next);
		if (r.next >= 0 && !isSceneBuilt(r.next))
			changeScene(kSceneMainMenu);
		debugC(3, kDebugGraphics, "level scene: Sign In's Play with %s: %s, next %d; signed in %s, slot %d; scene %d, previous %d", name,
		       r.created ? "new player" : "no new player", r.next, _playerName.empty() ? "nobody" : _playerName.c_str(), _playerSlot, _scene,
		       _previousScene);
		const bool ok = r.created && _scene == kSceneLevel && _previousScene == kSceneSignIn;
		expect(ok, Common::String::format("%s's Play didn't open scene 3", name));
		return ok;
	};
	const auto open = [&](MmfwLevelScene &l) {
		Common::String sum;
		const bool ok = l.load(*_scripts, *this, sum);
		debugC(3, kDebugGraphics, "level scene: opened: %s", ok ? sum.c_str() : "FAIL, not built");
		return ok;
	};

	// 1. Sign In makes a player and opens scene 3.
	MmfwLevelScene first;
	if (!signIn(kNames[0]) || !open(first)) {
		debugC(3, kDebugGraphics, "level scene: FAIL, the scene can't be opened");
		removeAll();
		_firstSignIn = wasFirst;
		_gameState.reset();
		return;
	}

	// 2. Each button's voice as the mouse enters it (0x44E600, 0x44E610, 0x44E620).
	for (uint32 id = 0; id < (uint32)MmfwLevelScene::kLevels; id++) {
		Common::Point p, off;
		const int i = first.findButton(id);
		if (i < 0 || !first.findPoint(i, p)) {
			expect(false, Common::String::format("no point on button %u", id));
			continue;
		}
		if (first.findOffPoint(off))
			first.mouseMove(off, false);
		events++;
		const MmfwButtonScene::Changes c = first.mouseMove(p, false);
		MmfwScripts::Resource voice;
		const bool has = c.entered >= 0 && first.getVoice(c.entered, voice);
		debugC(3, kDebugGraphics, "level scene: the mouse enters button %u at (%d, %d): entered %d, voice %s; cursor %u", id, p.x, p.y, c.entered,
		       has ? describeResource(voice.value, false).c_str() : "none", first.getCursorId());
		expect(c.entered == (int)id && has && voice.value == first.getScene().voices[id].value,
		       Common::String::format("button %u doesn't speak its own voice", id));
	}

	// 3. A click at each level, each on a fresh player.
	for (int level = 0; level < MmfwLevelScene::kLevels; level++) {
		MmfwLevelScene fresh;
		MmfwLevelScene &l = level == 0 ? first : fresh;
		if (level > 0 && (!signIn(kNames[level]) || !open(fresh))) {
			expect(false, Common::String::format("the scene can't be opened for level %d", level));
			break;
		}
		Common::Point p;
		const int i = l.findButton(level);
		if (i < 0 || !l.findPoint(i, p)) {
			expect(false, Common::String::format("no point on button %d", level));
			continue;
		}
		events++;
		l.mouseMove(p, false);
		l.mouseDown(p);
		const int clicked = l.mouseUp(p).clicked;
		expect(clicked == level, Common::String::format("button %d clicked as %d", level, clicked));
		const Common::String who = _playerName;
		const int slot = _playerSlot;
		const MmfwMystery::Result r = chooseLevel(l, level);
		debugC(3, kDebugGraphics, "level scene: %s clicks %s, button %d at (%d, %d): %s", who.c_str(), MmfwMystery::kLevelNames[level], clicked, p.x, p.y,
		       MmfwMystery::describe(r, _gameState.slots).c_str());
		expect(r.fault.empty(), "the mystery is only partly drawn: " + r.fault);
		const Common::String broken = checkRules(level, _gameState.slots);
		debugC(3, kDebugGraphics, "level scene: the rules at %s: %s", MmfwMystery::kLevelNames[level], broken.empty() ? "kept" : broken.c_str());
		expect(broken.empty(), Common::String::format("the mystery at %s breaks a rule: %s", MmfwMystery::kLevelNames[level], broken.c_str()));

		// The blocker: a second click is not taken.
		Common::Point q;
		const int j = l.findButton((level + 1) % MmfwLevelScene::kLevels);
		if (j >= 0 && l.findPoint(j, q)) {
			events++;
			l.mouseMove(q, false);
			l.mouseDown(q);
			const int again = l.mouseUp(q).clicked;
			debugC(3, kDebugGraphics, "level scene: a second click, at (%d, %d): click %d", q.x, q.y, again);
			expect(again < 0, "a second click was taken");
		}

		// The save, read back.
		MmfwGameState back;
		const Common::String err = readGen2Save(slot, back);
		bool same = err.empty() && back.slots[MmfwMystery::kSlotLevel] == _gameState.slots[MmfwMystery::kSlotLevel];
		for (uint k = MmfwMystery::kSlotCulprit; k <= 20; k++)
			same = same && back.slots[k] == _gameState.slots[k];
		debugC(3, kDebugGraphics, "level scene: %s's save read back from slot %d: %s", who.c_str(), slot,
		       !err.empty() ? err.c_str() : same ? "slots 3 and 7-20 the same" : "slots 3 and 7-20 differ");
		expect(same, Common::String::format("%s's save doesn't hold the mystery", who.c_str()));

		// Scene 12, the Game Center (WP-157); the menu, signed in, if it
		// weren't built (WP-155 D2).
		changeScene(MmfwLevelScene::kNextScene);
		if (!isSceneBuilt(MmfwLevelScene::kNextScene))
			changeScene(kSceneMainMenu);
		debugC(3, kDebugGraphics, "level scene: to scene %d%s; scene %d, previous %d; signed in %s", MmfwLevelScene::kNextScene,
		       isSceneBuilt(MmfwLevelScene::kNextScene) ? "" : ", not built: the main menu", _scene, _previousScene, _playerName.c_str());
	}

	// 4. The culprit setting names each suspect in turn; a name in the wrong
	// case is a draw, as 0x445760's comparison has case.
	for (int k = 0; k <= MmfwMystery::kSuspects; k++) {
		const Common::String key = k < MmfwMystery::kSuspects ? MmfwMystery::kCulpritKeys[k] : "SUSPECT_helmut";
		const int level = k % MmfwMystery::kLevels;
		ConfMan.set("culprit", key, Common::ConfigManager::kTransientDomain);
		events++;
		_gameState.slots[MmfwMystery::kSlotLevel] = level;
		const MmfwMystery::Result r = drawMystery(level);
		const Common::String broken = checkRules(level, _gameState.slots);
		debugC(3, kDebugGraphics, "level scene: culprit %s at %s: %s; the rules %s", key.c_str(), MmfwMystery::kLevelNames[level],
		       MmfwMystery::describe(r, _gameState.slots).c_str(), broken.empty() ? "kept" : broken.c_str());
		if (k < MmfwMystery::kSuspects)
			expect(r.culprit == k && r.culpritSet, Common::String::format("%s gave culprit %d", key.c_str(), r.culprit));
		else
			expect(!r.culpritSet, Common::String::format("%s set the culprit", key.c_str()));
		expect(broken.empty(), Common::String::format("the mystery with %s breaks a rule: %s", key.c_str(), broken.c_str()));
	}
	ConfMan.removeKey("culprit", Common::ConfigManager::kTransientDomain);

	// 5. Every player deleted.
	removeAll();
	_firstSignIn = wasFirst;
	_gameState.reset();
	expect(players.empty(), "players are left in the save folder");
	debugC(3, kDebugGraphics, "level scene: closed, %u saved players; %u events, %u failed", players.size(), events, failed);
}

void TerraglyphEngine::runQuitCheck() {
	// The Quit scene with no window or clock (WP-153): reached from the
	// menu's Quit, each event with the label it starts, each label's frames
	// stepped by count, and where each click ends. The labels expected are
	// SceneQuit's (pre-flight F1), kept here apart from the scene's own.
	static const struct {
		int16 rest, overYes, overNo, yes, no;
	} kExpected = { 2, 146, 145, 147, 148 };
	uint failed = 0, frames = 0, events = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "quit scene: FAIL, %s", what.c_str());
			failed++;
		}
	};
	const auto cursorName = [this](uint32 id) {
		const MmfwCursors::Cursor *c = _cursors ? _cursors->find(id) : nullptr;
		return Common::String::format("%u %s", id, c ? c->name.c_str() : "(missing)");
	};

	MmfwMainMenu menu;
	Common::String summary;
	if (!_scripts || !menu.load(*_scripts, *this, summary)) {
		debugC(3, kDebugGraphics, "quit scene: FAIL, no menu");
		return;
	}
	int quitButton = -1;
	for (uint i = 0; i < menu.getButtonCount() && quitButton < 0; i++) {
		if (menu.getClickScene(menu.getButton(i).record.id) == kSceneQuit)
			quitButton = menu.getButton(i).record.id;
	}
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);

	// Each label's frames, until one holds, the animation ends or a key fires.
	const auto runLabel = [&](MmfwQuitScene &q) {
		MmfwAnimPlayer &p = q.getPlayer();
		int32 key = -1;
		for (uint n = 1; n <= 500 && key < 0 && !p.isHeld(); n++) {
			if (!p.runFrame())
				break;
			frames++;
			Graphics::ManagedSurface f;
			q.compose(f);
			key = p.takeFiredKey();
			debugC(3, kDebugGraphics, "quit scene: label %d frame %u at step %u%s: %s; scene md5 %s", p.getLabel(), n, p.getFrameStep(),
			       p.isHeld() ? ", held" : "", p.describeSprites().c_str(), hashRgba(f.rawSurface()).c_str());
		}
		return key;
	};
	const auto open = [&](MmfwQuitScene &q) {
		changeScene(kSceneQuit);
		Common::String s;
		const bool ok = q.load(*_scripts, *this, s);
		debugC(3, kDebugGraphics, "quit scene: the menu's button %d goes to scene %d; scene %d, previous %d: %s", quitButton, kSceneQuit, _scene,
		       _previousScene, ok ? s.c_str() : "FAIL, not built");
		if (!ok || !q.getPlayer().isLoaded())
			return false;
		q.getPlayer().setSilent(true);
		runLabel(q);
		expect(q.getPlayer().getLabel() == kExpected.rest && q.getPlayer().isHeld(), "the scene doesn't open held at label 2");
		return true;
	};
	const auto event = [&](MmfwQuitScene &q, const MmfwButtonScene::Changes &c, const char *what, int16 wanted) {
		events++;
		const int16 label = q.apply(c);
		debugC(3, kDebugGraphics, "quit scene: %s: label %d, cursor %s%s", what, label, cursorName(q.getCursorId()).c_str(),
		       q.isLocked() ? ", buttons locked" : "");
		expect(label == wanted, Common::String::format("%s started label %d, not %d", what, label, wanted));
		return label ? runLabel(q) : -1;
	};

	MmfwQuitScene q1;
	expect(quitButton >= 0, "no menu button goes to scene 4");
	if (quitButton < 0 || !open(q1)) {
		debugC(3, kDebugGraphics, "quit scene: FAIL, the scene or its animation can't be built");
		return;
	}
	Common::Point off, yes, no;
	const int yesIndex = q1.findButton(MmfwQuitScene::kButtonYes), noIndex = q1.findButton(MmfwQuitScene::kButtonNo);
	if (yesIndex < 0 || noIndex < 0 || !q1.findOffPoint(off) || !q1.findPoint(yesIndex, yes) || !q1.findPoint(noIndex, no)) {
		debugC(3, kDebugGraphics, "quit scene: FAIL, no point on Yes, No or off them");
		return;
	}
	event(q1, q1.mouseMove(off, false), Common::String::format("off the buttons at (%d, %d)", off.x, off.y).c_str(), 0);
	event(q1, q1.mouseMove(yes, false), Common::String::format("Yes under the mouse at (%d, %d)", yes.x, yes.y).c_str(), kExpected.overYes);
	event(q1, q1.mouseMove(off, false), "Yes left", kExpected.rest);
	event(q1, q1.mouseMove(no, false), Common::String::format("No under the mouse at (%d, %d)", no.x, no.y).c_str(), kExpected.overNo);
	event(q1, q1.mouseMove(off, false), "No left", kExpected.rest);

	// No: its line, then the previous scene. The mouse goes onto it unlogged,
	// so the label logged is the click's.
	q1.mouseMove(no, false);
	q1.mouseDown(no);
	int32 key = event(q1, q1.mouseUp(no), "No clicked", kExpected.no);
	expect(q1.isLocked(), "the buttons aren't locked after No");
	expect(key == MmfwQuitScene::kLineEndKey, Common::String::format("No's line ended with key %d, not 0", key));
	if (key == MmfwQuitScene::kLineEndKey && q1.getChoice() == MmfwQuitScene::kButtonNo)
		changeScene(_previousScene);
	debugC(3, kDebugGraphics, "quit scene: No's line ended at step %u: to scene %d, previous %d", q1.getPlayer().getFrameStep(), _scene,
	       _previousScene);
	expect(_scene == kSceneMainMenu, Common::String::format("No ends at scene %d, not 8", _scene));
	event(q1, q1.mouseMove(yes, false), "Yes under the mouse after the click", 0);

	// Yes, from the menu again: its line, then scene 50.
	MmfwQuitScene q2;
	if (!open(q2)) {
		debugC(3, kDebugGraphics, "quit scene: FAIL, the scene can't be built again");
		return;
	}
	q2.mouseMove(yes, false);
	q2.mouseDown(yes);
	key = event(q2, q2.mouseUp(yes), "Yes clicked", kExpected.yes);
	expect(q2.isLocked(), "the buttons aren't locked after Yes");
	expect(key == MmfwQuitScene::kLineEndKey, Common::String::format("Yes's line ended with key %d, not 0", key));
	if (key == MmfwQuitScene::kLineEndKey && q2.getChoice() == MmfwQuitScene::kButtonYes)
		changeScene(q2.getScene().exitScene);
	debugC(3, kDebugGraphics, "quit scene: Yes's line ended at step %u: the save step skipped, no player is signed in; to scene %d, previous %d%s",
	       q2.getPlayer().getFrameStep(), _scene, _previousScene, _scene == kSceneExitGame ? ", where a launch ends the game" : "");
	expect(_scene == kSceneExitGame, Common::String::format("Yes ends at scene %d, not 50", _scene));
	debugC(3, kDebugGraphics, "quit scene: %u events, %u frames, %u failed", events, frames, failed);
}

void TerraglyphEngine::runSoundCheck() {
	// The Sound scene with no window (WP-154): opened from the menu's Sound;
	// each knob pressed, dragged past both ends and across, and let go, with
	// its value, its place and the volumes at each step; then the vase. The
	// volumes and samples expected are D1's and the pre-flight's (F2, F4),
	// kept here apart from the engine's own table. The three volumes are put
	// back at the end.
	static const char *const kExpectedKeys[] = { "music_volume", "speech_volume", "sfx_volume" };
	static const Audio::Mixer::SoundType kExpectedTypes[] = { Audio::Mixer::kMusicSoundType, Audio::Mixer::kSpeechSoundType,
	                                                          Audio::Mixer::kSFXSoundType };
	static const char *const kNames[] = { "music", "dialog", "effects" };
	// Known, distinct volumes to start from, so a swap shows.
	static const int kStart[] = { 192, 128, 64 };
	uint failed = 0, events = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "sound scene: FAIL, %s", what.c_str());
			failed++;
		}
	};
	const auto cursorName = [this](uint32 id) {
		const MmfwCursors::Cursor *c = _cursors ? _cursors->find(id) : nullptr;
		return Common::String::format("%u %s", id, c ? c->name.c_str() : "(missing)");
	};
	int saved[3], want[3];
	for (uint k = 0; k < 3; k++) {
		saved[k] = ConfMan.getInt(kExpectedKeys[k]);
		ConfMan.setInt(kExpectedKeys[k], kStart[k]);
		want[k] = kStart[k];
	}
	syncSoundSettings();
	const auto volumes = [&]() {
		return Common::String::format("music %d, dialog %d, effects %d", ConfMan.getInt(kExpectedKeys[0]), ConfMan.getInt(kExpectedKeys[1]),
		                              ConfMan.getInt(kExpectedKeys[2]));
	};
	const auto expectVolumes = [&](const char *when) {
		for (uint k = 0; k < 3; k++)
			expect(ConfMan.getInt(kExpectedKeys[k]) == want[k], Common::String::format("%s, the %s volume is %d, not %d", when, kNames[k],
			                                                                         ConfMan.getInt(kExpectedKeys[k]), want[k]));
	};
	const auto restore = [&]() {
		for (uint k = 0; k < 3; k++)
			ConfMan.setInt(kExpectedKeys[k], saved[k]);
		syncSoundSettings();
	};

	MmfwMainMenu menu;
	Common::String summary;
	if (!_scripts || !menu.load(*_scripts, *this, summary)) {
		debugC(3, kDebugGraphics, "sound scene: FAIL, no menu");
		restore();
		return;
	}
	int soundButton = -1;
	for (uint i = 0; i < menu.getButtonCount() && soundButton < 0; i++) {
		if (menu.getClickScene(menu.getButton(i).record.id) == kSceneSound)
			soundButton = menu.getButton(i).record.id;
	}
	expect(soundButton >= 0, "no menu button goes to scene 9");
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSound);
	MmfwSoundScene s;
	const bool ok = s.load(*_scripts, *this, summary);
	debugC(3, kDebugGraphics, "sound scene: the menu's button %d goes to scene %d; scene %d, previous %d: %s", soundButton, kSceneSound, _scene,
	       _previousScene, ok ? summary.c_str() : "FAIL, not built");
	Common::Point off;
	if (!ok || !s.findOffPoint(off)) {
		debugC(3, kDebugGraphics, "sound scene: FAIL, the scene can't be built");
		restore();
		return;
	}
	setSoundKnobs(s);
	const auto md5 = [&s]() {
		Graphics::ManagedSurface f;
		s.compose(f);
		return hashRgba(f.rawSurface());
	};
	debugC(3, kDebugGraphics, "sound scene: opened, volumes %s; scene md5 %s", volumes().c_str(), md5().c_str());
	expectVolumes("after opening");

	for (uint k = 0; k < MmfwSoundScene::kSliders; k++) {
		MmfwSlider &sl = s.getSlider(k);
		const char *name = kNames[k];
		if (!sl.isLoaded()) {
			debugC(3, kDebugGraphics, "sound scene: the %s slider was left out", name);
			failed++;
			continue;
		}
		const MmfwScripts::Slider &r = sl.getRecord();
		const Common::Point start = sl.getKnobAt();
		debugC(3, kDebugGraphics, "sound scene: %s slider %d %s, groove (%d, %d) to (%d, %d): value %d, knob at (%d, %d)", name, sl.getIndex(),
		       _scripts->getObject(sl.getIndex()).name.c_str(), r.x0, r.y0, r.x1, r.y1, sl.getValue(), start.x, start.y);
		expect(sl.getValue() == kStart[k] * 4, Common::String::format("the %s knob opens at value %d, not %d", name, sl.getValue(), kStart[k] * 4));
		Common::Point p;
		if (!sl.findKnobPoint(p)) {
			debugC(3, kDebugGraphics, "sound scene: FAIL, no opaque point on the %s knob", name);
			failed++;
			continue;
		}
		events++;
		s.mouseMoveAt(p, false);
		debugC(3, kDebugGraphics, "sound scene: %s knob under the mouse at (%d, %d): cursor %s", name, p.x, p.y, cursorName(s.getSceneCursorId()).c_str());
		expect(s.getSceneCursorId() == r.cursor, Common::String::format("the cursor over the %s knob isn't its %u", name, r.cursor));
		events++;
		s.mouseDownAt(p);
		debugC(3, kDebugGraphics, "sound scene: %s knob pressed: held %d", name, sl.isHeld());
		expect(sl.isHeld(), Common::String::format("the %s knob isn't held after a press", name));

		// The knob's corner to each place, past both ends and across the
		// groove; the mouse keeps its offset from the corner.
		const int w = r.x1 - r.x0;
		const struct {
			int x, across;
			const char *what;
		} kSteps[] = { { r.x0 - 40, 0, "past the left end" }, { r.x1 + 40, 0, "past the right end" }, { r.x0 + w / 4, 40, "a quarter, 40 below" },
		               { r.x0 + w * 3 / 8, 0, "three eighths" } };
		for (const auto &step : kSteps) {
			events++;
			const Common::Point m(p.x + step.x - start.x, p.y + step.across);
			const MmfwSoundScene::Input in = s.mouseMoveAt(m, true);
			if (in.moved >= 0)
				want[in.moved] = setSliderVolume(s, in.moved);
			const Common::Point at = sl.getKnobAt();
			debugC(3, kDebugGraphics, "sound scene: %s knob dragged %s, mouse (%d, %d): knob at (%d, %d), value %d, move callback %s; volumes %s; scene md5 %s",
			       name, step.what, m.x, m.y, at.x, at.y, sl.getValue(), in.moved >= 0 ? kNames[in.moved] : "none", volumes().c_str(), md5().c_str());
			expect(at.y == r.y0 && at.x >= r.x0 && at.x <= r.x1, Common::String::format("the %s knob left its groove", name));
			if (step.x < r.x0)
				expect(at.x == r.x0 && sl.getValue() == 0, Common::String::format("the %s knob past the left end is at %d, value %d", name, at.x, sl.getValue()));
			if (step.x > r.x1)
				expect(at.x == r.x1 && sl.getValue() == MmfwSlider::kMaxValue,
				       Common::String::format("the %s knob past the right end is at %d, value %d", name, at.x, sl.getValue()));
			// F2: music's volume follows the knob; the others wait for the release.
			if (k == MmfwSoundScene::kMusic)
				expect(in.moved == (int)k && ConfMan.getInt(kExpectedKeys[k]) == sl.getValue() / 4,
				       Common::String::format("the music volume is %d after a move to value %d", ConfMan.getInt(kExpectedKeys[k]), sl.getValue()));
			else
				expect(in.moved < 0, Common::String::format("the %s knob ran a move callback", name));
			if (k == MmfwSoundScene::kMusic)
				want[k] = sl.getValue() / 4;
			expectVolumes(Common::String::format("after the %s knob was dragged", name).c_str());
		}

		// Let go where it is: dialog and effects set their volume and play
		// their sample on the scene's one player (0x4352F0).
		events++;
		const Common::Point letGo(p.x + kSteps[3].x - start.x, p.y);
		const MmfwSoundScene::Input in = s.mouseUpAt(letGo);
		Common::String sample = "none";
		if (in.released >= 0) {
			want[in.released] = setSliderVolume(s, in.released);
			const MmfwScripts::Resource res = s.getSample(in.released);
			const MmfwArchive *a = MmfwScripts::findResource(getResourceArchives(), res, false);
			const MmfwSounds *sounds = a ? getSounds(a) : nullptr;
			if (sounds) {
				const bool speech = isSpeechSound(*sounds, res.getMember());
				const Audio::Mixer::SoundType type = speech ? Audio::Mixer::kSpeechSoundType : Audio::Mixer::kSFXSoundType;
				sample = Common::String::format("%s, %s, at mixer volume %d", describeResource(res.value, false).c_str(), speech ? "speech" : "effect",
				                                _mixer->getVolumeForSoundType(type));
				expect(type == kExpectedTypes[k], Common::String::format("the %s sample plays as %s", name, speech ? "speech" : "an effect"));
				expect(_mixer->getVolumeForSoundType(type) == ConfMan.getInt(kExpectedKeys[k]),
				       Common::String::format("the %s sample plays at %d, not the %s volume %d", name, _mixer->getVolumeForSoundType(type), name,
				                              ConfMan.getInt(kExpectedKeys[k])));
			} else {
				sample = Common::String::format("0x%08x, in no open sounds archive", res.value);
				expect(false, Common::String::format("the %s sample can't be played", name));
			}
		}
		debugC(3, kDebugGraphics, "sound scene: %s knob let go at (%d, %d): held %d, value %d, release callback %s, volume %d; volumes %s; sample %s",
		       name, letGo.x, letGo.y, sl.isHeld(), sl.getValue(), in.released >= 0 ? kNames[in.released] : "none",
		       ConfMan.getInt(kExpectedKeys[k]), volumes().c_str(), sample.c_str());
		expect(!sl.isHeld() && in.letGo == (int)k, Common::String::format("the %s knob wasn't let go", name));
		if (k == MmfwSoundScene::kMusic)
			expect(in.released < 0, "the music knob ran a release callback");
		else
			expect(in.released == (int)k && ConfMan.getInt(kExpectedKeys[k]) == sl.getValue() / 4,
			       Common::String::format("the %s volume is %d after a release at value %d", name, ConfMan.getInt(kExpectedKeys[k]), sl.getValue()));
		expectVolumes(Common::String::format("after the %s knob was let go", name).c_str());
		s.mouseMoveAt(off, false);
	}

	// The vase: back to scene 8, with cursor 151 and the scene locked.
	const int back = s.findButton(MmfwSoundScene::kButtonBack);
	Common::Point vase;
	if (back < 0 || !s.findPoint(back, vase)) {
		debugC(3, kDebugGraphics, "sound scene: FAIL, no point on the vase");
		failed++;
	} else {
		events++;
		s.mouseMoveAt(vase, false);
		const uint32 over = s.getSceneCursorId();
		debugC(3, kDebugGraphics, "sound scene: the vase under the mouse at (%d, %d): cursor %s; scene md5 %s", vase.x, vase.y, cursorName(over).c_str(),
		       md5().c_str());
		expect(over == s.getButton(back).record.cursor, "the cursor over the vase isn't its own");
		events++;
		s.mouseDownAt(vase);
		const MmfwSoundScene::Input in = s.mouseUpAt(vase);
		uint32 cursor = s.getSceneCursorId();
		if (in.buttons.clicked == (int)MmfwSoundScene::kButtonBack) {
			s.lock();
			cursor = MmfwSoundScene::kClickCursor;
			changeScene(MmfwSoundScene::kBackScene);
		}
		debugC(3, kDebugGraphics, "sound scene: the vase clicked: click %d, cursor %s%s; to scene %d, previous %d", in.buttons.clicked,
		       cursorName(cursor).c_str(), s.isLocked() ? ", buttons locked" : "", _scene, _previousScene);
		expect(_scene == kSceneMainMenu && _previousScene == kSceneSound, Common::String::format("the vase ends at scene %d, not 8", _scene));
		Common::Point p;
		for (uint k = 0; k < MmfwSoundScene::kSliders; k++) {
			if (s.getSlider(k).isLoaded() && s.getSlider(k).findKnobPoint(p)) {
				s.mouseDownAt(p);
				expect(!s.getSlider(k).isHeld(), Common::String::format("the %s knob takes a press after the click", kNames[k]));
				break;
			}
		}
	}
	debugC(3, kDebugGraphics, "sound scene: closed, volumes %s", volumes().c_str());
	expectVolumes("after closing");
	restore();
	debugC(3, kDebugGraphics, "sound scene: volumes put back; %u events, %u failed", events, failed);
}

void TerraglyphEngine::runSignInCheck() {
	// The Sign In scene with no window (WP-155): opened from the menu, a
	// name typed by buttons and keys with each rule of 0x44E6E0, Play making
	// the player, the list with its rows, arrows and clicks, Delete, and
	// Quit. The players are saves in the self-test's own save folder, which
	// must start empty; every player made is deleted. The letter IDs are
	// checked against a table kept here apart from the scene's map: a to z
	// are 6 to 31, 0 to 9 32 to 41, and the space 42.
	static const char *const kOthers[] = { "fred", "daphne", "velma", "shaggy", "scrappy", "jinx" };
	uint failed = 0, events = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "sign in scene: FAIL, %s", what.c_str());
			failed++;
		}
	};
	const auto idsOf = [](const char *s) {
		Common::Array<uint32> ids;
		for (; *s; s++)
			ids.push_back(*s == ' ' ? 42 : (*s >= '0' && *s <= '9') ? 32 + (*s - '0') : 6 + (*s - 'a'));
		return ids;
	};
	const auto lineName = [this](const MmfwSignInScene &s, int which) {
		return which < 0 ? Common::String("none") : Common::String::format("%d %s", which, describeResource(s.getScene().lines[which].value, false).c_str());
	};

	MmfwMainMenu menu;
	Common::String summary;
	if (!_scripts || !menu.load(*_scripts, *this, summary)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, no menu");
		return;
	}
	Common::String buttons;
	for (uint i = 0; i < menu.getButtonCount(); i++) {
		if (menu.getClickScene(menu.getButton(i).record.id) == kSceneSignIn)
			buttons += Common::String::format("%s%u", buttons.empty() ? "" : ", ", menu.getButton(i).record.id);
	}
	expect(!buttons.empty(), "no menu button goes to scene 5");
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);

	uint32 clock = 1000; // the presses' times, for the double click
	const auto open = [&](MmfwSignInScene &s) {
		changeScene(kSceneSignIn);
		Common::String sum;
		const bool ok = s.load(*_scripts, *this, sum);
		listGen2Players(players);
		if (ok)
			s.setPlayers(playerNames(players));
		const Common::String music = _firstSignIn ? describeResource(s.getScene().music.value, false) + ", the first Sign In" : Common::String("none, not the first Sign In");
		_firstSignIn = false;
		debugC(3, kDebugGraphics, "sign in scene: the menu's buttons %s go to scene %d; scene %d, previous %d: %s; %u players; music %s; line %s",
		       buttons.c_str(), kSceneSignIn, _scene, _previousScene, ok ? sum.c_str() : "FAIL, not built", players.size(), music.c_str(),
		       ok ? lineName(s, MmfwScripts::kLineIntro).c_str() : "none");
		return ok;
	};
	const auto state = [](const MmfwSignInScene &s) {
		return Common::String::format("offset %d, row %d, player %d, arrows up %d down %d; list md5 %s", s.getOffset(), s.getSelectedRow(),
		                              s.getSelectedPlayer(), s.isArrowEnabled(MmfwSignInScene::kButtonUp), s.isArrowEnabled(MmfwSignInScene::kButtonDown),
		                              s.hashList().c_str());
	};
	// A button clicked through the mouse, as a launch's would be: its ID, or -1.
	const auto click = [&](MmfwSignInScene &s, const Common::Point &p) {
		events++;
		s.mouseMoveAt(p, false);
		s.mouseDownAt(p, clock += 1000);
		return s.mouseUpAt(p).buttons.clicked;
	};
	const auto pointOf = [](const MmfwSignInScene &s, uint32 id, Common::Point &p) {
		const int i = s.findButton(id);
		return i >= 0 && s.findPoint(i, p);
	};
	// A typing button or key, as the live scene takes it.
	const auto typed = [](MmfwSignInScene &s, uint32 id) {
		if (s.getSelectedRow() >= 0)
			s.deselect();
		return s.edit(id);
	};
	const auto typeButton = [&](MmfwSignInScene &s, uint32 id, const char *what, bool wanted) {
		Common::Point p;
		if (!pointOf(s, id, p)) {
			expect(false, Common::String::format("no point on button %u", id));
			return;
		}
		const int clicked = click(s, p);
		const bool changed = clicked == (int)id && MmfwSignInScene::isTypingButton(clicked) && typed(s, clicked);
		debugC(3, kDebugGraphics, "sign in scene: %s, button %u at (%d, %d): click %d, %s; typed %s; name md5 %s", what, id, p.x, p.y, clicked,
		       changed ? "changed" : "no change", idList(s.getTyped()).c_str(), s.hashName().c_str());
		expect(clicked == (int)id, Common::String::format("button %u clicked as %d", id, clicked));
		expect(changed == wanted, Common::String::format("%s %s the name", what, changed ? "changed" : "didn't change"));
	};
	const auto typeKeys = [&](MmfwSignInScene &s, const char *keys, uint wanted) {
		uint changes = 0;
		for (const char *k = keys; *k; k++) {
			events++;
			uint32 id;
			if (s.mapCharacter(*k, id) && typed(s, id))
				changes++;
		}
		debugC(3, kDebugGraphics, "sign in scene: keys \"%s\": %u changes; typed %s; name md5 %s", keys, changes, idList(s.getTyped()).c_str(),
		       s.hashName().c_str());
		expect(changes == wanted, Common::String::format("keys \"%s\" made %u changes, not %u", keys, changes, wanted));
	};
	const auto doPlay = [&](MmfwSignInScene &s, const char *what, bool linePlaying) {
		events++;
		const SignInPlay r = playSignIn(s, players, linePlaying);
		listGen2Players(players);
		debugC(3, kDebugGraphics, "sign in scene: %s: %s%s, line %s, next %d; signed in %s, slot %d; %u saved players%s%s", what,
		       r.created ? "new player" : r.loaded ? "player loaded" : "no player", r.loaded ? Common::String::format(" (scene slot %u)", _gameState.slots[MmfwGameState::kSlotScene]).c_str() : "",
		       lineName(s, r.line).c_str(), r.next, _playerName.empty() ? "nobody" : _playerName.c_str(), _playerSlot, players.size(),
		       r.fault.empty() ? "" : ", fault ", r.fault.c_str());
		return r;
	};
	const auto leave = [&](int next) {
		// The line's end (0x435140): the scene, or the menu if it isn't built (D2).
		changeScene(next);
		if (!isSceneBuilt(next))
			changeScene(kSceneMainMenu);
		debugC(3, kDebugGraphics, "sign in scene: to scene %d%s; scene %d, previous %d", next, isSceneBuilt(next) ? "" : ", not built: the main menu",
		       _scene, _previousScene);
	};

	// 1. Opened from the menu with no players: the arrows disabled.
	MmfwSignInScene s1;
	if (!open(s1)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, the scene can't be built");
		return;
	}
	debugC(3, kDebugGraphics, "sign in scene: opened: %u rows; %s", s1.getRowCount(), state(s1).c_str());
	expect(!s1.isArrowEnabled(MmfwSignInScene::kButtonUp) && !s1.isArrowEnabled(MmfwSignInScene::kButtonDown), "an arrow is enabled with no players");
	int draw;
	uint idle = getSignInIdleLine(s1, draw);
	debugC(3, kDebugGraphics, "sign in scene: idle with no name: draw %d, line %s", draw, lineName(s1, idle).c_str());
	expect(idle == (draw == 0 ? MmfwScripts::kLineNamePrompt : MmfwScripts::kLineIntro), "the idle line isn't 0x44FD10's");

	// 2. The name, by each rule.
	typeButton(s1, MmfwSignInScene::kButtonSpace, "space first", false);
	typeKeys(s1, " ", 0);
	typeKeys(s1, "SCOOB", 5);
	typeButton(s1, idsOf("y")[0], "letter y", true);
	typeButton(s1, MmfwSignInScene::kButtonBackspace, "backspace", true);
	typeKeys(s1, "y", 1);
	typeButton(s1, MmfwSignInScene::kButtonSpace, "space", true);
	typeKeys(s1, " ", 0);
	typeButton(s1, MmfwSignInScene::kButtonSpace, "space after a space", false);
	typeKeys(s1, "doo", 3);
	typeKeys(s1, "x", 0);
	// The space button checks no length (0x44E6E0), as the game does.
	typeButton(s1, MmfwSignInScene::kButtonSpace, "space at 10 letters", true);
	typeButton(s1, MmfwSignInScene::kButtonBackspace, "backspace", true);
	expect(s1.getTyped() == idsOf("scooby doo"), Common::String::format("the name is %s, not scooby doo's IDs", idList(s1.getTyped()).c_str()));
	idle = getSignInIdleLine(s1, draw);
	debugC(3, kDebugGraphics, "sign in scene: idle with a name: draw %d, line %s", draw, lineName(s1, idle).c_str());
	expect(idle == MmfwScripts::kLineDonePrompt && draw < 0, "the idle line with a name isn't the done prompt");

	// 3. Play: a new player, to scene 3.
	Common::Point play;
	expect(pointOf(s1, MmfwSignInScene::kButtonPlay, play) && click(s1, play) == MmfwSignInScene::kButtonPlay, "Play isn't clicked");
	SignInPlay r = doPlay(s1, "Play with a new name", false);
	expect(r.created && r.next == kSceneLevel && r.line == MmfwScripts::kLinePlay, "Play didn't make a player for scene 3");
	expect(players.size() == 1 && sameName(players[0].state.name, idsOf("scooby doo")) && players[0].name == "scooby doo" &&
	       players[0].state.slots[MmfwGameState::kSlotScene] == 12,
	       "the save isn't scooby doo's new state");
	leave(r.next);

	// 4. Opened again: the player listed, hovered, clicked once, twice.
	MmfwSignInScene s2;
	if (!open(s2)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, the scene can't be built again");
		return;
	}
	debugC(3, kDebugGraphics, "sign in scene: opened: %s", state(s2).c_str());
	expect(s2.getPlayerCount() == 1 && !s2.isArrowEnabled(MmfwSignInScene::kButtonUp) && !s2.isArrowEnabled(MmfwSignInScene::kButtonDown),
	       "one player and an arrow enabled");
	idle = getSignInIdleLine(s2, draw);
	debugC(3, kDebugGraphics, "sign in scene: idle with a player: draw %d, line %s", draw, lineName(s2, idle).c_str());
	expect(idle == (draw == 0 ? MmfwScripts::kLineNamePrompt : MmfwScripts::kLineSavedPrompt), "the idle line isn't 0x44FD10's");
	Common::Point row0;
	if (!s2.findRowPoint(0, row0)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, no point on row 0");
		return;
	}
	events++;
	s2.mouseMoveAt(row0, false);
	debugC(3, kDebugGraphics, "sign in scene: row 0 under the mouse at (%d, %d): row %d; %s", row0.x, row0.y, s2.getRowUnderMouse(), state(s2).c_str());
	expect(s2.getRowUnderMouse() == 0, "row 0 isn't under the mouse");
	const auto pressRow = [&](MmfwSignInScene &s, const Common::Point &p, uint32 gap) {
		events++;
		clock += gap;
		const MmfwSignInScene::Input in = s.mouseDownAt(p, clock);
		s.mouseUpAt(p);
		const bool selected = in.rowPressed >= 0 && s.selectRow(in.rowPressed);
		debugC(3, kDebugGraphics, "sign in scene: row pressed at (%d, %d), %u ms after the last: row %d, %s%s; %s", p.x, p.y, gap, in.rowPressed,
		       selected ? "selected" : "not selected", in.twice ? ", a double click" : "", state(s).c_str());
		return in;
	};
	MmfwSignInScene::Input in = pressRow(s2, row0, 5000);
	expect(!in.twice && s2.getSelectedPlayer() == 0, "one press didn't select player 0");
	in = pressRow(s2, row0, MmfwSignInScene::kDoubleClickTime + 1);
	expect(!in.twice, "two presses apart are a double click");
	in = pressRow(s2, row0, MmfwSignInScene::kDoubleClickTime);
	expect(in.twice, "two quick presses aren't a double click");
	r = doPlay(s2, "the double click's Play", false);
	expect(r.loaded && r.next == 12 && _playerName == "scooby doo", "the double click didn't load scooby doo for scene 12");
	leave(r.next);

	// 5. More players than rows, typed and played, then the arrows.
	const uint more = s2.getRowCount();
	expect(more <= ARRAYSIZE(kOthers), Common::String::format("%u rows, more than the %u names kept", more, (uint)ARRAYSIZE(kOthers)));
	for (uint k = 0; k < more && k < ARRAYSIZE(kOthers); k++) {
		MmfwSignInScene s;
		if (!open(s))
			break;
		typeKeys(s, kOthers[k], (uint)strlen(kOthers[k]));
		// Enter, as Play (Inferred).
		r = doPlay(s, "Enter with a new name", false);
		expect(r.created, Common::String::format("%s wasn't made", kOthers[k]));
		leave(r.next);
	}
	MmfwSignInScene s3;
	if (!open(s3)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, the scene can't be built again");
		return;
	}
	Common::String names;
	for (uint k = 0; k < s3.getPlayerCount(); k++)
		names += (k ? ", " : "") + s3.toCharacters(s3.getPlayer(k));
	debugC(3, kDebugGraphics, "sign in scene: opened: players %s; %s", names.c_str(), state(s3).c_str());
	expect(s3.getPlayerCount() == more + 1 && !s3.isArrowEnabled(MmfwSignInScene::kButtonUp) && s3.isArrowEnabled(MmfwSignInScene::kButtonDown),
	       "the list doesn't open with only the down arrow");
	Common::Point down, up;
	if (!pointOf(s3, MmfwSignInScene::kButtonDown, down)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, no point on the down arrow");
		return;
	}
	const auto arrow = [&](MmfwSignInScene &s, const Common::Point &p, uint32 id, const char *what) {
		const int clicked = click(s, p);
		if (clicked == MmfwSignInScene::kButtonUp)
			s.scrollUp();
		else if (clicked == MmfwSignInScene::kButtonDown)
			s.scrollDown();
		debugC(3, kDebugGraphics, "sign in scene: %s, button %u at (%d, %d): click %d; %s", what, id, p.x, p.y, clicked, state(s).c_str());
		return clicked;
	};
	expect(arrow(s3, down, MmfwSignInScene::kButtonDown, "down") == MmfwSignInScene::kButtonDown && s3.getOffset() == 1 &&
	       s3.isArrowEnabled(MmfwSignInScene::kButtonUp) && !s3.isArrowEnabled(MmfwSignInScene::kButtonDown),
	       "down didn't scroll to the end");
	expect(arrow(s3, down, MmfwSignInScene::kButtonDown, "down, disabled") < 0 && s3.getOffset() == 1, "the disabled down arrow took a click");
	if (!pointOf(s3, MmfwSignInScene::kButtonUp, up)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, no point on the up arrow");
		return;
	}
	expect(arrow(s3, up, MmfwSignInScene::kButtonUp, "up") == MmfwSignInScene::kButtonUp && s3.getOffset() == 0, "up didn't scroll back");
	Common::Point last;
	if (s3.findRowPoint(more - 1, last)) {
		pressRow(s3, last, 5000);
		expect(s3.getSelectedPlayer() == (int)more - 1 && s3.isArrowEnabled(MmfwSignInScene::kButtonUp) && s3.isArrowEnabled(MmfwSignInScene::kButtonDown),
		       "the last row's selection doesn't enable both arrows");
		arrow(s3, down, MmfwSignInScene::kButtonDown, "down with the last row selected");
		expect(s3.getOffset() == 1 && s3.getSelectedRow() == (int)more - 1 && s3.getSelectedPlayer() == (int)more &&
		       !s3.isArrowEnabled(MmfwSignInScene::kButtonDown),
		       "down at the last row didn't scroll the list under the selection");
		arrow(s3, up, MmfwSignInScene::kButtonUp, "up with a row selected");
		expect(s3.getOffset() == 1 && s3.getSelectedRow() == (int)more - 2, "up didn't move the selection");
	} else {
		expect(false, "no point on the last row");
	}
	// A letter deselects (0x44F9D0).
	typeKeys(s3, "a", 1);
	expect(s3.getSelectedRow() < 0, "a letter didn't deselect");

	// 6. Each player selected and deleted, from a fresh scene.
	MmfwSignInScene s4;
	if (!open(s4)) {
		debugC(3, kDebugGraphics, "sign in scene: FAIL, the scene can't be built again");
		return;
	}
	events++;
	expect(!deleteSignInPlayer(s4, players), "Delete with no selection deleted");
	while (s4.getPlayerCount()) {
		const uint before = players.size();
		const Common::String name = s4.toCharacters(s4.getPlayer(0));
		pressRow(s4, row0, 5000);
		events++;
		const bool deleted = deleteSignInPlayer(s4, players);
		Common::Array<Gen2Player> saved;
		listGen2Players(saved);
		debugC(3, kDebugGraphics, "sign in scene: Delete %s: %s; %u listed, %u saved; signed in %s; %s", name.c_str(), deleted ? "deleted" : "not deleted",
		       s4.getPlayerCount(), saved.size(), _playerName.empty() ? "nobody" : _playerName.c_str(), state(s4).c_str());
		if (!deleted || saved.size() != before - 1 || s4.getPlayerCount() != saved.size()) {
			expect(false, Common::String::format("%s wasn't deleted", name.c_str()));
			break;
		}
	}

	// 7. Play with no name: the name prompt, unless a line plays.
	r = doPlay(s4, "Play with no name", false);
	expect(!r.created && !r.loaded && r.line == MmfwScripts::kLineNamePrompt && r.next < 0, "Play with no name isn't the name prompt");
	r = doPlay(s4, "Play with no name while a line plays", true);
	expect(r.line < 0 && r.next < 0, "Play with no name over a line plays one");

	// 8. Quit: its line, then scene 4.
	Common::Point quit;
	const int clicked = pointOf(s4, MmfwSignInScene::kButtonQuit, quit) ? click(s4, quit) : -1;
	debugC(3, kDebugGraphics, "sign in scene: Quit, button %d at (%d, %d): click %d, line %s", MmfwSignInScene::kButtonQuit, quit.x, quit.y, clicked,
	       lineName(s4, MmfwScripts::kLineQuit).c_str());
	expect(clicked == MmfwSignInScene::kButtonQuit, "Quit isn't clicked");
	leave(MmfwSignInScene::kQuitScene);
	expect(_scene == kSceneQuit && _previousScene == kSceneSignIn, Common::String::format("Quit ends at scene %d, not 4", _scene));
	listGen2Players(players);
	_firstSignIn = wasFirst;
	_gameState.reset();
	expect(players.empty(), "players are left in the save folder");
	debugC(3, kDebugGraphics, "sign in scene: closed, %u saved players; %u events, %u failed", players.size(), events, failed);
}

Common::Error TerraglyphEngine::runGen2() {
	syncSoundSettings();

	// Open each films, pictures and sounds archive on the search path, which
	// holds the game's folder, in file name order so the log is the same
	// from run to run. The scripts archive (.mms) is opened on its own,
	// after the sounds (WP-151), so these lines stay as they were.
	Common::ArchiveMemberList list;
	SearchMan.listMatchingMembers(list, "*.mm?");
	Common::StringArray names;
	for (const Common::ArchiveMemberPtr &m : list) {
		const Common::String name = m->getName();
		if (!name.hasSuffixIgnoreCase(".mms") && Common::find(names.begin(), names.end(), name) == names.end())
			names.push_back(name);
	}
	Common::sort(names.begin(), names.end(), [](const Common::String &a, const Common::String &b) {
		return a.compareToIgnoreCase(b) < 0;
	});

	uint failed = 0;
	for (const Common::String &name : names) {
		MmfwArchive *a = new MmfwArchive();
		if (a->open(Common::Path(name))) {
			_mmfw.push_back(a);
		} else {
			warning("MMFW: %s is not readable; skipped", name.c_str());
			delete a;
			failed++;
		}
	}
	debugC(1, kDebugResource, "MMFW: %u archives open, %u failed", _mmfw.size(), failed);

	// The pictures archives' type blocks (WP-149).
	failed = 0;
	for (const MmfwArchive *a : _mmfw) {
		if (a->getTag() != "Pictures")
			continue;
		MmfwPictures *p = new MmfwPictures(*a);
		if (p->open()) {
			_pictures.push_back(p);
		} else {
			warning("MMFW: the pictures of %s are not readable; skipped", a->getFileName().c_str());
			delete p;
			failed++;
		}
	}
	debugC(1, kDebugResource, "MMFW: pictures of %u archives open, %u failed", _pictures.size(), failed);

	// The sounds archives' (WP-150).
	failed = 0;
	for (const MmfwArchive *a : _mmfw) {
		if (a->getTag() != "Sounds")
			continue;
		MmfwSounds *s = new MmfwSounds(*a);
		if (s->open()) {
			_sounds.push_back(s);
		} else {
			warning("MMFW: the sounds of %s are not readable; skipped", a->getFileName().c_str());
			delete s;
			failed++;
		}
	}
	debugC(1, kDebugAudio, "MMFW: sounds of %u archives open, %u failed", _sounds.size(), failed);

	// The films archives' (WP-161), logged with the film check or the launch,
	// so that the lines before those stay as they were.
	uint filmsFailed = 0;
	for (const MmfwArchive *a : _mmfw) {
		if (a->getTag() != "Films")
			continue;
		MmfwFilms *f = new MmfwFilms(*a);
		if (f->open()) {
			_films.push_back(f);
		} else {
			warning("MMFW: the films of %s are not readable; skipped", a->getFileName().c_str());
			delete f;
			filmsFailed++;
		}
	}

	// The scripts (WP-151): the one .mms archive, and its objects.
	Common::ArchiveMemberList scriptFiles;
	SearchMan.listMatchingMembers(scriptFiles, "*.mms");
	if (!scriptFiles.empty()) {
		const Common::String name = scriptFiles.front()->getName();
		_scriptsArchive = new MmfwArchive();
		if (_scriptsArchive->open(Common::Path(name))) {
			_scripts = new MmfwScripts(*_scriptsArchive);
			if (!_scripts->open()) {
				warning("MMFW: the scripts of %s are not readable; skipped", name.c_str());
				delete _scripts;
				_scripts = nullptr;
			}
		} else {
			warning("MMFW: %s is not readable; skipped", name.c_str());
		}
	}
	debugC(1, kDebugResource, "MMFW: scripts %s", _scripts ? "open" : "not open");

	// The self-test reads every member back (WP-148) and decodes every
	// picture (WP-149) and sound (WP-150), then ends as Gen 1's does, for
	// tools/Invoke-SelfTest.ps1.
	if (debugChannelSet(3, kDebugResource)) {
		uint bad = 0;
		for (const MmfwArchive *a : _mmfw)
			bad += a->checkMembers();
		debugC(3, kDebugResource, "mmfw check: %u archives, %u failed", _mmfw.size(), bad);
	}
	if (debugChannelSet(3, kDebugGraphics)) {
		uint pictures = 0, bad = 0;
		for (const MmfwPictures *p : _pictures) {
			pictures += p->getCount();
			bad += p->checkPictures();
		}
		debugC(3, kDebugGraphics, "picture check: %u pictures, %u failed", pictures, bad);
	}
	if (debugChannelSet(3, kDebugAudio)) {
		uint sounds = 0, bad = 0;
		for (const MmfwSounds *s : _sounds) {
			sounds += s->getCount();
			bad += s->checkSounds();
		}
		debugC(3, kDebugAudio, "sound check: %u sounds, %u failed", sounds, bad);
	}
	if (debugChannelSet(3, kDebugResource) && _scripts) {
		const uint bad = _scripts->checkScripts(getResourceArchives());
		debugC(3, kDebugResource, "script check: %u objects, %u failed", _scripts->getCount(), bad);
	}
	// The game's cursors (WP-152), each logged at resource level 3.
	if (_scripts) {
		_cursors = new MmfwCursors();
		const uint bad = _cursors->load(*_scripts, *this);
		debugC(1, kDebugResource, "MMFW: %u cursors, %u failed", _cursors->getCount(), bad);
	}

	if (debugChannelSet(3, kDebugScript)) {
		// The main menu, composed off-screen, as a launch shows it (D1).
		Graphics::ManagedSurface menu;
		Common::String summary;
		if (composeMainMenu(menu, summary))
			debugC(3, kDebugGraphics, "menu built: %s, md5 %s", summary.c_str(), hashRgba(menu.rawSurface()).c_str());
		else
			debugC(3, kDebugGraphics, "menu built: FAIL");
		if (debugChannelSet(3, kDebugGraphics))
			runMenuInputCheck();
		// Every animation's steps (WP-153), then the Quit scene's pass, after
		// WP-152's lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkAnimations(*_scripts, getResourceArchives());
		if (debugChannelSet(3, kDebugGraphics))
			runQuitCheck();
		// The Sound scene's objects and its pass (WP-154), after WP-153's
		// lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkSoundObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runSoundCheck();
		// The Sign In scene's objects and its pass (WP-155), after WP-154's
		// lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkSignInObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runSignInCheck();
		// The Level scene's objects and its pass (WP-156), after WP-155's
		// lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkLevelObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runLevelCheck();
		// The rooms' objects and the Game Center's pass (WP-157), after
		// WP-156's lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkRoomObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runGameCenterCheck();
		// The clicks' objects and pass (WP-158), after WP-157's lines so they
		// stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkClickObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runGameCenterClicksCheck();
		// The toolbar's objects and pass (WP-159), after WP-158's lines so
		// they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkToolbarObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runToolbarCheck();
		// The Suspects and Clues scene's object and its pass (WP-160), after
		// WP-159's lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkSuspectsObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runSuspectsCheck();
		// Every film, decoded, and the films' pass (WP-161), after WP-160's
		// lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource)) {
			uint films = 0, bad = filmsFailed;
			for (const MmfwFilms *f : _films) {
				films += f->getCount();
				bad += f->checkFilms();
			}
			debugC(3, kDebugResource, "film check: %u archives, %u films, %u failed", _films.size(), films, bad);
		}
		if (debugChannelSet(3, kDebugGraphics))
			runFilmCheck();
		// The Diary's object and its pass (WP-163), after WP-161's lines so
		// they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkDiaryObjects(*_scripts, *this);
		if (debugChannelSet(3, kDebugGraphics))
			runDiaryCheck();
		// The GenericScenes and the Servants Chamber's pass (WP-167), after
		// WP-163's lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkGenericScenes(*_scripts);
		if (debugChannelSet(3, kDebugGraphics))
			runServantsChamberCheck();
		// The clickables' chances and the Town's pass (WP-168), after WP-167's
		// lines so they stay as they were.
		if (debugChannelSet(3, kDebugResource) && _scripts)
			checkChances(*_scripts);
		if (debugChannelSet(3, kDebugGraphics))
			runTownCheck();
		// The Pizzeria's pass (WP-169), after WP-168's lines so they stay as
		// they were.
		if (debugChannelSet(3, kDebugGraphics))
			runPizzeriaCheck();
		// The Pyramid Center's and the Souvenir shop's pass (WP-170), after
		// WP-169's lines so they stay as they were.
		if (debugChannelSet(3, kDebugGraphics))
			runPyramidCenterCheck();
		// The Pyramid Entrance's pass (WP-171), after WP-170's lines so they
		// stay as they were.
		if (debugChannelSet(3, kDebugGraphics))
			runPyramidEntranceCheck();
		// The Pyramid Interior's pass (WP-172), after WP-171's lines so they
		// stay as they were.
		if (debugChannelSet(3, kDebugGraphics))
			runPyramidInteriorCheck();
		// The labels' stop (WP-173), after WP-172's lines so they stay as they
		// were.
		if (debugChannelSet(3, kDebugGraphics))
			runLabelStopCheck();
		debugC(3, kDebugScript, "self-test done");
		// The self-test ends here, before the window's loop. An error return
		// would open a dialog, which hangs a headless run, so stop cleanly.
		warning("%s: the Gen 2 game is not playable yet; its archives were read and it stops here", getGameId().c_str());
		return Common::kNoError;
	}

	debugC(1, kDebugResource, "MMFW: films of %u archives open, %u failed", _films.size(), filmsFailed);

	// The scenes by the game's numbers (WP-153 D3), from the main menu. A
	// menu click whose scene isn't built is logged and the menu stays
	// (WP-152 D1).
	if (!_scripts)
		return Common::Error(Common::kNoGameDataFoundError, "the main menu, from the scripts");
	{
		MmfwMainMenu menu;
		Common::String summary;
		if (!menu.load(*_scripts, *this, summary))
			return Common::Error(Common::kNoGameDataFoundError, "the main menu, from the scripts");
	}
	warning("%s: the Gen 2 game is not playable yet; its main menu, Sign In, Level, Quit, Sound, Suspects and Clues and Diary scenes, the Game Center, the Servants Chamber, the Town, the Pizzeria, the Pyramid Center, the Souvenir shop, the Pyramid Entrance and the Pyramid Interior are shown, and the menu's other buttons go nowhere",
	        getGameId().c_str());
	CursorMan.showMouse(true);
	changeScene(kSceneMainMenu);
	while (!shouldQuit()) {
		_sceneChanged = false;
		debugC(1, kDebugScript, "scene %d, previous %d", _scene, _previousScene);
		if (_scene == kSceneMainMenu) {
			runMainMenuScene();
		} else if (_scene == kSceneQuit) {
			runQuitScene();
		} else if (_scene == kSceneSound) {
			runSoundScene();
		} else if (_scene == kSceneSignIn) {
			runSignInScene();
		} else if (_scene == kSceneLevel) {
			runLevelScene();
		} else if (_scene == kSceneGameCenter || isGenericSceneBuilt(_scene)) {
			runRoomScene();
		} else if (_scene == kSceneSuspects) {
			runSuspectsScene();
		} else if (_scene == kSceneDiary) {
			runDiaryScene();
		} else if (_scene == kSceneExitGame) {
			// SceneExitGame (0x43AA10) asks the application to end; here that
			// is ScummVM's own quit (D1).
			debugC(1, kDebugScript, "scene 50: the game ends");
			quitGame();
			break;
		} else {
			warning("%s: scene %d isn't built; back to the main menu", getGameId().c_str(), _scene);
			changeScene(kSceneMainMenu);
		}
	}
	return Common::kNoError;
}

void TerraglyphEngine::runMainMenuScene() {
	// The main menu as the scripts describe it, with the game's cursors and
	// its buttons' input (WP-152). Its music field is empty, so it is silent
	// until the mouse enters a button with a voice (D3).
	MmfwMainMenu menu;
	Common::String summary;
	if (!menu.load(*_scripts, *this, summary)) {
		quitGame();
		return;
	}
	Graphics::ManagedSurface menuFrame;
	menu.compose(menuFrame);
	_system->copyRectToScreen(menuFrame.getPixels(), menuFrame.pitch, 0, 0, menuFrame.w, menuFrame.h);
	if (debugChannelSet(1, kDebugGraphics)) {
		const Graphics::Surface *screen = _system->lockScreen();
		debugC(1, kDebugGraphics, "menu %s shown, screen md5 %s", summary.c_str(), screen ? hashRgba(*screen).c_str() : "-");
		_system->unlockScreen();
	}
	showGameCursor(menu.getCursorId());

	Common::Event e;
	// Every loop limits itself, even with vsync on: updateScreen() swaps, and so
	// waits for vsync, only when the screen has changed.
	Graphics::FrameLimiter limiter(_system, 60, false);
	bool held = false;
	while (!shouldQuit() && !_sceneChanged) {
		while (!_sceneChanged && _system->getEventManager()->pollEvent(e)) {
			MmfwMainMenu::Changes c;
			if (e.type == Common::EVENT_MOUSEMOVE) {
				c = menu.mouseMove(e.mouse, held);
			} else if (e.type == Common::EVENT_LBUTTONDOWN) {
				held = true;
				c = menu.mouseDown(e.mouse);
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				held = false;
				c = menu.mouseUp(e.mouse);
			} else {
				continue;
			}
			MmfwScripts::Resource sound;
			if (c.entered >= 0 && menu.getRolloverSound(c.entered, sound)) {
				const MmfwArchive *a = MmfwScripts::findResource(getResourceArchives(), sound, false);
				const MmfwSounds *sounds = a ? getSounds(a) : nullptr;
				if (!sounds || !playSound(*sounds, sound.getMember()))
					warning("%s: button %d's sound 0x%08x can't be played", getGameId().c_str(), c.entered, sound.value);
			}
			if (c.clicked >= 0) {
				const Common::String to = menu.describeClick(*_scripts, c.clicked);
				const int scene = menu.getClickScene(c.clicked);
				debugC(1, kDebugScript, "menu click: button %d, to %s", c.clicked, to.c_str());
				if (scene >= 0 && isSceneBuilt(scene))
					changeScene(scene);
				else
					warning("%s: the main menu's button %d goes to %s, which isn't built yet; the menu stays", getGameId().c_str(), c.clicked,
					        to.c_str());
			}
			if (c.redraw) {
				menu.compose(menuFrame);
				_system->copyRectToScreen(menuFrame.getPixels(), menuFrame.pitch, 0, 0, menuFrame.w, menuFrame.h);
			}
			showGameCursor(menu.getCursorId());
		}
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
}

void TerraglyphEngine::runQuitScene() {
	// SceneQuit (WP-153): Scooby's eyes follow Yes and No; a click locks the
	// buttons and starts his line, and the line's op 10 key 0 runs the click's
	// callback: No goes back to the previous scene, Yes to scene 50 (D1).
	MmfwQuitScene quit;
	Common::String summary;
	if (!quit.load(*_scripts, *this, summary)) {
		warning("%s: the Quit scene can't be built; back to scene %d", getGameId().c_str(), _previousScene);
		changeScene(_previousScene);
		return;
	}
	debugC(1, kDebugScript, "quit scene: %s", summary.c_str());
	Graphics::ManagedSurface frame;
	const auto show = [&]() {
		quit.compose(frame);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	quit.getPlayer().update(_system->getMillis());
	show();
	// The mouse may already be over a button.
	const Common::Point mouse = _system->getEventManager()->getMousePos();
	if (quit.apply(quit.mouseMove(mouse, false)))
		quit.getPlayer().update(_system->getMillis());
	show();
	showGameCursor(quit.getCursorId());

	Common::Event e;
	Graphics::FrameLimiter limiter(_system, 60, false);
	bool held = false;
	while (!shouldQuit() && !_sceneChanged) {
		bool redraw = false;
		while (_system->getEventManager()->pollEvent(e)) {
			MmfwButtonScene::Changes c;
			if (e.type == Common::EVENT_MOUSEMOVE) {
				c = quit.mouseMove(e.mouse, held);
			} else if (e.type == Common::EVENT_LBUTTONDOWN) {
				held = true;
				c = quit.mouseDown(e.mouse);
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				held = false;
				c = quit.mouseUp(e.mouse);
			} else {
				continue;
			}
			const int16 label = quit.apply(c);
			if (label)
				debugC(1, kDebugScript, "quit scene: label %d%s", label, c.clicked >= 0 ? Common::String::format(", button %d clicked", c.clicked).c_str() : "");
			redraw |= c.redraw;
			showGameCursor(quit.getCursorId());
		}
		redraw |= quit.getPlayer().update(_system->getMillis());
		if (quit.getPlayer().takeFiredKey() == MmfwQuitScene::kLineEndKey) {
			if (quit.getChoice() == MmfwQuitScene::kButtonYes) {
				// 0x455DE0: the signed-in player saved (0x43CED0), if there is
				// one; then the scene Yes leads to.
				if (_playerSlot >= 0) {
					debugC(1, kDebugScript, "quit scene: Yes's line ended; %s saved; to scene %u", _playerName.c_str(), quit.getScene().exitScene);
					saveGen2Player();
				} else {
					debugC(1, kDebugScript, "quit scene: Yes's line ended; the save step skipped, no player is signed in; to scene %u", quit.getScene().exitScene);
				}
				changeScene(quit.getScene().exitScene);
			} else {
				debugC(1, kDebugScript, "quit scene: No's line ended; to scene %d", _previousScene);
				changeScene(_previousScene);
			}
		}
		if (redraw)
			show();
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
	quit.getPlayer().stopSounds();
}

void TerraglyphEngine::runSoundScene() {
	// SceneSoundMenu (WP-154): three knobs set ScummVM's music, speech and
	// effects volumes (D1). Music follows its knob; dialog and effects are
	// set when theirs is let go, and play their sample. Field 4 isn't read,
	// so no music plays (D2). The vase goes back to scene 8.
	static const char *const kNames[] = { "music", "dialog", "effects" };
	MmfwSoundScene scene;
	Common::String summary;
	if (!scene.load(*_scripts, *this, summary)) {
		warning("%s: the Sound scene can't be built; back to scene %d", getGameId().c_str(), _previousScene);
		changeScene(_previousScene);
		return;
	}
	setSoundKnobs(scene);
	debugC(1, kDebugScript, "sound scene: %s; volumes music %d, speech %d, sfx %d", summary.c_str(), ConfMan.getInt(kSliderVolumeKeys[0]),
	       ConfMan.getInt(kSliderVolumeKeys[1]), ConfMan.getInt(kSliderVolumeKeys[2]));
	Graphics::ManagedSurface frame;
	const auto show = [&]() {
		scene.compose(frame);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	// The mouse may already be over the vase or a knob.
	scene.mouseMoveAt(_system->getEventManager()->getMousePos(), false);
	show();
	showGameCursor(scene.getSceneCursorId());

	// The scene's one sound player (+0x5C): a sample stops the one before.
	Audio::SoundHandle sample;
	bool changed = false;
	Common::Event e;
	Graphics::FrameLimiter limiter(_system, 60, false);
	bool held = false;
	while (!shouldQuit() && !_sceneChanged) {
		bool redraw = false;
		while (!_sceneChanged && _system->getEventManager()->pollEvent(e)) {
			MmfwSoundScene::Input in;
			if (e.type == Common::EVENT_MOUSEMOVE) {
				in = scene.mouseMoveAt(e.mouse, held);
			} else if (e.type == Common::EVENT_LBUTTONDOWN) {
				held = true;
				in = scene.mouseDownAt(e.mouse);
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				held = false;
				in = scene.mouseUpAt(e.mouse);
			} else {
				continue;
			}
			if (in.moved >= 0) {
				const int volume = setSliderVolume(scene, in.moved);
				changed = true;
				debugC(2, kDebugScript, "sound scene: %s knob at %d, volume %d", kNames[in.moved], scene.getSlider(in.moved).getValue(), volume);
			}
			if (in.released >= 0) {
				const int volume = setSliderVolume(scene, in.released);
				changed = true;
				debugC(1, kDebugScript, "sound scene: %s knob let go at %d, volume %d", kNames[in.released], scene.getSlider(in.released).getValue(),
				       volume);
				const MmfwScripts::Resource res = scene.getSample(in.released);
				const MmfwArchive *a = MmfwScripts::findResource(getResourceArchives(), res, false);
				const MmfwSounds *sounds = a ? getSounds(a) : nullptr;
				if (!sounds || !playSound(*sounds, res.getMember(), sample))
					warning("%s: the %s sample 0x%08x can't be played", getGameId().c_str(), kNames[in.released], res.value);
			}
			if (in.buttons.clicked == (int)MmfwSoundScene::kButtonBack) {
				// 0x45A7E0: scene 8, then cursor 151 and the buttons locked.
				debugC(1, kDebugScript, "sound scene: the vase clicked; to scene %d", MmfwSoundScene::kBackScene);
				scene.lock();
				showGameCursor(MmfwSoundScene::kClickCursor);
				changeScene(MmfwSoundScene::kBackScene);
			}
			redraw |= in.redraw;
			if (!scene.isLocked())
				showGameCursor(scene.getSceneCursorId());
		}
		if (redraw)
			show();
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
	_mixer->stopHandle(sample);
	// ScummVM keeps the volumes in its settings, so they outlast a restart.
	if (changed)
		ConfMan.flushToDisk();
}

void TerraglyphEngine::runSignInScene() {
	// SceneSignIn (WP-155): a name typed by the letter buttons or the keys,
	// or a saved player picked from the list, then Play. Players are ScummVM
	// saves (D1). Play's line leads to the player's scene, which isn't built
	// yet, so the menu comes back with the player signed in (D2).
	MmfwSignInScene scene;
	Common::String summary;
	if (!scene.load(*_scripts, *this, summary)) {
		warning("%s: the Sign In scene can't be built; back to scene %d", getGameId().c_str(), _previousScene);
		changeScene(_previousScene);
		return;
	}
	const MmfwScripts::SignInScene &record = scene.getScene();
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	scene.setPlayers(playerNames(players));
	debugC(1, kDebugScript, "sign in scene: %s; %u players", summary.c_str(), players.size());

	// The music, on the first Sign In since the game started (0x43CB90 with
	// +0x508 set), looping (Inferred).
	if (_firstSignIn) {
		_firstSignIn = false;
		MmfwScripts::Resource m = record.music;
		const MmfwArchive *a = m.isNone() ? nullptr : MmfwScripts::findResource(getResourceArchives(), m, false);
		const MmfwSounds *sounds = a ? getSounds(a) : nullptr;
		Audio::SeekableAudioStream *stream = sounds ? sounds->createAudioStream(m.getMember()) : nullptr;
		if (stream) {
			debugC(1, kDebugAudio, "music %s playing, looping", describeResource(m.value, false).c_str());
			_mixer->stopHandle(_musicHandle);
			_mixer->playStream(Audio::Mixer::kMusicSoundType, &_musicHandle, Audio::makeLoopingAudioStream(stream, 0));
		} else if (!m.isNone()) {
			warning("%s: the Sign In music 0x%08x can't be played", getGameId().c_str(), m.value);
		}
	}

	Graphics::ManagedSurface frame;
	const auto show = [&]() {
		scene.compose(frame);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	scene.mouseMoveAt(_system->getEventManager()->getMousePos(), false);
	show();
	showGameCursor(scene.getCursorId());

	// The scene's one line player (+0x5C), and a channel for each click that
	// overlaps (+0x1D4).
	Audio::SoundHandle line;
	Common::Array<Audio::SoundHandle> clicks;
	const auto playLine = [&](uint which) {
		debugC(1, kDebugScript, "sign in scene: line %u, %s", which, describeResource(record.lines[which].value, false).c_str());
		if (!record.lines[which].isNone() && !playResource(record.lines[which].value, line))
			warning("%s: the Sign In line 0x%08x can't be played", getGameId().c_str(), record.lines[which].value);
	};
	const auto playClick = [&]() {
		for (Audio::SoundHandle &h : clicks) {
			if (!_mixer->isSoundHandleActive(h)) {
				playResource(record.click.value, h);
				return;
			}
		}
		clicks.push_back(Audio::SoundHandle());
		playResource(record.click.value, clicks.back());
	};
	uint32 idleFrom = _system->getMillis();
	int next = -1; // the scene the playing line leads to
	playLine(MmfwScripts::kLineIntro);

	bool redraw = false;
	const auto play = [&]() {
		const SignInPlay r = playSignIn(scene, players, _mixer->isSoundHandleActive(line));
		idleFrom = _system->getMillis();
		if (!r.fault.empty())
			warning("%s: Play can't make the player: %s", getGameId().c_str(), r.fault.c_str());
		if (r.line >= 0)
			playLine(r.line);
		if (r.next >= 0) {
			// The engine takes no input while the line plays: the game's
			// code doesn't say.
			debugC(1, kDebugScript, "sign in scene: Play, %s %s; to scene %d after the line", r.created ? "new player" : "player",
			       _playerName.c_str(), r.next);
			next = r.next;
			scene.lock();
		}
	};
	const auto type = [&](uint32 id) {
		// 0x44F9D0 for a letter, backspace or space; and a key (0x44F120).
		playClick();
		idleFrom = _system->getMillis();
		if (scene.getSelectedRow() >= 0)
			scene.deselect();
		if (scene.edit(id))
			debugC(2, kDebugScript, "sign in scene: typed %s", scene.toCharacters(scene.getTyped()).c_str());
		redraw = true;
	};

	Common::Event e;
	Graphics::FrameLimiter limiter(_system, 60, false);
	bool held = false;
	while (!shouldQuit() && !_sceneChanged) {
		while (!_sceneChanged && _system->getEventManager()->pollEvent(e)) {
			if (e.type == Common::EVENT_KEYDOWN) {
				if (scene.isLocked())
					continue;
				if (e.kbd.keycode == Common::KEYCODE_RETURN || e.kbd.keycode == Common::KEYCODE_KP_ENTER) {
					// Enter runs a callback bound at run time (0x40DE80): Play (Inferred).
					play();
				} else if (e.kbd.keycode == Common::KEYCODE_BACKSPACE) {
					type(MmfwSignInScene::kButtonBackspace);
				} else if (e.kbd.keycode == Common::KEYCODE_DELETE) {
					if (deleteSignInPlayer(scene, players))
						redraw = true;
				} else if (e.kbd.ascii >= 32 && e.kbd.ascii < 127) {
					uint32 id;
					if (scene.mapCharacter((char)e.kbd.ascii, id))
						type(id);
				}
				continue;
			}
			MmfwSignInScene::Input in;
			if (e.type == Common::EVENT_MOUSEMOVE) {
				in = scene.mouseMoveAt(e.mouse, held);
			} else if (e.type == Common::EVENT_LBUTTONDOWN) {
				held = true;
				in = scene.mouseDownAt(e.mouse, _system->getMillis());
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				held = false;
				in = scene.mouseUpAt(e.mouse);
			} else {
				continue;
			}
			redraw |= in.redraw;
			if (in.rowPressed >= 0 && scene.selectRow(in.rowPressed)) {
				// 0x44FBD0, and 0x44FC60 for the second press: Play.
				redraw = true;
				debugC(2, kDebugScript, "sign in scene: row %d selected, %s", in.rowPressed,
				       scene.toCharacters(scene.getPlayer(scene.getSelectedPlayer())).c_str());
				if (in.twice)
					play();
			}
			const int clicked = in.buttons.clicked;
			if (clicked >= 0) {
				if (MmfwSignInScene::isTypingButton(clicked)) {
					type(clicked);
				} else if (clicked == MmfwSignInScene::kButtonPlay) {
					play();
				} else if (clicked == MmfwSignInScene::kButtonQuit) {
					debugC(1, kDebugScript, "sign in scene: Quit; to scene %d after the line", MmfwSignInScene::kQuitScene);
					next = MmfwSignInScene::kQuitScene;
					scene.lock();
					playLine(MmfwScripts::kLineQuit);
				} else if (clicked == MmfwSignInScene::kButtonUp) {
					scene.scrollUp();
					redraw = true;
				} else if (clicked == MmfwSignInScene::kButtonDown) {
					scene.scrollDown();
					redraw = true;
				}
			}
			if (!scene.isLocked())
				showGameCursor(scene.getCursorId());
		}
		const uint32 now = _system->getMillis();
		if (next >= 0 && !_mixer->isSoundHandleActive(line)) {
			// The line ended (0x435140): its scene.
			if (isSceneBuilt(next)) {
				changeScene(next);
			} else {
				warning("%s: %s is signed in; Play goes to scene %d%s, which isn't built yet, so the main menu comes back", getGameId().c_str(),
				        _playerName.c_str(), next, next == kSceneLevel ? ", the Level scene" : "");
				changeScene(kSceneMainMenu);
			}
		} else if (!scene.isLocked() && record.idleTime && now - idleFrom >= record.idleTime) {
			int draw;
			playLine(getSignInIdleLine(scene, draw));
			idleFrom = now;
		}
		if (redraw)
			show();
		redraw = false;
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
	_mixer->stopHandle(line);
}

void TerraglyphEngine::runLevelScene() {
	// SceneLevelChooser (WP-156): Spooky, Spookier or Spooktacular, each
	// speaking its name as the mouse enters it. A click sets the level, draws
	// the mystery and saves the player, then goes to scene 12, the Game
	// Center (WP-157). Sign In's music plays on (pre-flight F5).
	MmfwLevelScene scene;
	Common::String summary;
	if (!scene.load(*_scripts, *this, summary)) {
		warning("%s: the Level scene can't be built; back to scene %d", getGameId().c_str(), _previousScene);
		changeScene(_previousScene);
		return;
	}
	debugC(1, kDebugScript, "level scene: %s; %s signed in", summary.c_str(), _playerName.empty() ? "nobody" : _playerName.c_str());
	Graphics::ManagedSurface frame;
	const auto show = [&]() {
		scene.compose(frame);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	// The voice of a button the mouse enters (0x4352F0), as the main menu's.
	const auto speak = [&](int id) {
		MmfwScripts::Resource voice;
		if (id < 0 || !scene.getVoice(id, voice))
			return;
		const MmfwArchive *a = MmfwScripts::findResource(getResourceArchives(), voice, false);
		const MmfwSounds *sounds = a ? getSounds(a) : nullptr;
		if (!sounds || !playSound(*sounds, voice.getMember()))
			warning("%s: button %d's voice 0x%08x can't be played", getGameId().c_str(), id, voice.value);
	};
	speak(scene.mouseMove(_system->getEventManager()->getMousePos(), false).entered);
	show();
	showGameCursor(scene.getCursorId());

	Common::Event e;
	Graphics::FrameLimiter limiter(_system, 60, false);
	bool held = false;
	while (!shouldQuit() && !_sceneChanged) {
		while (!_sceneChanged && _system->getEventManager()->pollEvent(e)) {
			MmfwButtonScene::Changes c;
			if (e.type == Common::EVENT_MOUSEMOVE) {
				c = scene.mouseMove(e.mouse, held);
			} else if (e.type == Common::EVENT_LBUTTONDOWN) {
				held = true;
				c = scene.mouseDown(e.mouse);
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				held = false;
				c = scene.mouseUp(e.mouse);
			} else {
				continue;
			}
			speak(c.entered);
			if (c.redraw)
				show();
			if (c.clicked >= 0 && c.clicked < MmfwLevelScene::kLevels) {
				// 0x44E270: the wait cursor, then the level, the mystery and the save.
				showGameCursor(MmfwLevelScene::kWaitCursor);
				_system->updateScreen();
				chooseLevel(scene, c.clicked);
				debugC(1, kDebugScript, "level scene: %s chose %s; to scene %d", _playerName.c_str(), MmfwMystery::kLevelNames[c.clicked],
				       MmfwLevelScene::kNextScene);
				if (isSceneBuilt(MmfwLevelScene::kNextScene)) {
					changeScene(MmfwLevelScene::kNextScene);
				} else {
					warning("%s: %s chose %s and the mystery is drawn; the Level scene goes to scene %d, the Game Center, which isn't built yet, so the "
					        "main menu comes back",
					        getGameId().c_str(), _playerName.c_str(), MmfwMystery::kLevelNames[c.clicked], MmfwLevelScene::kNextScene);
					changeScene(kSceneMainMenu);
				}
			} else if (!scene.isLocked()) {
				showGameCursor(scene.getCursorId());
			}
		}
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
}

const MmfwFilms *TerraglyphEngine::getFilms(const MmfwArchive *archive) const {
	for (const MmfwFilms *f : _films) {
		if (&f->getArchive() == archive)
			return f;
	}
	return nullptr;
}

Common::Array<const MmfwArchive *> TerraglyphEngine::getMmfwArchives() const {
	Common::Array<const MmfwArchive *> archives;
	for (const MmfwArchive *a : _mmfw)
		archives.push_back(a);
	return archives;
}

void TerraglyphEngine::playGen2Music(uint32 music, bool restart) {
	MmfwScripts::Resource m;
	m.value = music;
	if (m.isNone()) {
		stopGen2Music();
		return;
	}
	if (!restart && _musicResource == music && _mixer->isSoundHandleActive(_musicHandle)) {
		debugC(1, kDebugAudio, "music %s already playing", describeResource(music, false).c_str());
		return;
	}
	const MmfwArchive *a = MmfwScripts::findResource(getResourceArchives(), m, false);
	const MmfwSounds *sounds = a ? getSounds(a) : nullptr;
	Audio::SeekableAudioStream *stream = sounds ? sounds->createAudioStream(m.getMember()) : nullptr;
	if (!stream) {
		warning("%s: the music 0x%08x can't be played", getGameId().c_str(), music);
		return;
	}
	_mixer->stopHandle(_musicHandle);
	_mixer->playStream(Audio::Mixer::kMusicSoundType, &_musicHandle, Audio::makeLoopingAudioStream(stream, 0));
	_musicResource = music;
	debugC(1, kDebugAudio, "music %s playing, looping", describeResource(music, false).c_str());
}

void TerraglyphEngine::stopGen2Music() {
	if (_mixer->isSoundHandleActive(_musicHandle))
		debugC(1, kDebugAudio, "music stopped");
	_mixer->stopHandle(_musicHandle);
	_musicResource = 0xFFFFFFFF;
}

int TerraglyphEngine::findGameCenterRoom() const {
	// The application's offset 0 is theGameCenterScene (0x402939), whose one
	// field is its room.
	const int root = _scripts ? _scripts->getRoot() : -1;
	if (root < 0 || _scripts->getTypeName(_scripts->getObject(root).type) != "MummyApplication")
		return -1;
	const int scene = _scripts->resolveObject((int32)READ_LE_UINT32(_scripts->getRecord(root, 0) + MmfwRoom::kApplicationGameCenter));
	if (scene < 0 || _scripts->getTypeName(_scripts->getObject(scene).type) != "GameCenterScene" ||
	    _scripts->getTypeSize(_scripts->getObject(scene).type) != 4 || _scripts->getObject(scene).records < 1)
		return -1;
	return _scripts->resolveObject((int32)READ_LE_UINT32(_scripts->getRecord(scene, 0)));
}

int TerraglyphEngine::findGenericRoom(int scene, Common::String &why) const {
	// The application's switch (0x403D30) builds a GenericScene (0x44DF40)
	// from one of its fields: scene 18's case (0x402BA3) reads flag 78,
	// Daphne lost: set, 0x30; clear, 0x2C (WP-167). Scene 21's (0x402984)
	// reads no flag: 0x04, the Town (WP-168). Scene 24's (0x402D69) asks the
	// player's items (0x430EF0) for 0, then 1, the scarab's left half and the
	// whole scarab: either held, 0x44, the Pizzeria with the Turnbuckles;
	// neither, 0x48 (WP-169). It asks as the scene opens, before the room's
	// startup pool may give the scarab. Scene 13's (0x403A67) reads flag 86,
	// the flashlight taken: set, 0x0C, the Souvenir shop without Joseph;
	// clear, 0x08, with. Scene 14's (0x402AD1) reads no flag: 0x10, the
	// Pyramid Center (WP-170). Scene 15's (0x403B5A) reads none either: 0x14,
	// the Pyramid Entrance, whose own class (0x4557A0) differs only in what a
	// snack does, MmfwRoom::clickSnack()'s (WP-171). Scene 16's (0x4029EC)
	// reads flag 78 as 18's does: clear, 0x18, the Pyramid Interior with
	// Daphne; set, 0x1C, without (WP-172).
	static const struct {
		int scene;
		int flag;       // -1: none
		int32 items[2]; // either one held sets it; -1: none
		uint32 clear, set;
	} kGeneric[] = {
		{ kSceneServantsChamber, 78, { -1, -1 }, 0x2C, 0x30 },
		{ kSceneTown, -1, { -1, -1 }, 0x04, 0x04 },
		{ kScenePizzeria, -1, { 0, 1 }, 0x48, 0x44 },
		{ kSceneSouvenirShop, 86, { -1, -1 }, 0x08, 0x0C },
		{ kScenePyramidCenter, -1, { -1, -1 }, 0x10, 0x10 },
		{ kScenePyramidEntrance, -1, { -1, -1 }, 0x14, 0x14 },
		{ kScenePyramidInterior, 78, { -1, -1 }, 0x18, 0x1C }
	};
	const int root = _scripts ? _scripts->getRoot() : -1;
	if (root < 0 || _scripts->getTypeName(_scripts->getObject(root).type) != "MummyApplication") {
		why = "the application isn't Jinx's";
		return -1;
	}
	for (uint k = 0; k < ARRAYSIZE(kGeneric); k++) {
		if (kGeneric[k].scene != scene)
			continue;
		bool set = false;
		Common::String by = "no flag";
		if (kGeneric[k].flag >= 0) {
			set = _gameState.flags[kGeneric[k].flag] != 0;
			by = Common::String::format("flag %d is %u", kGeneric[k].flag, set ? 1 : 0);
		} else if (kGeneric[k].items[0] >= 0) {
			by = Common::String::format("neither item %d nor %d held", kGeneric[k].items[0], kGeneric[k].items[1]);
			for (uint n = 0; n < ARRAYSIZE(kGeneric[k].items) && !set; n++) {
				set = Common::find(_gameState.set.begin(), _gameState.set.end(), (uint32)kGeneric[k].items[n]) != _gameState.set.end();
				if (set)
					by = Common::String::format("item %d held", kGeneric[k].items[n]);
			}
		}
		const uint32 offset = set ? kGeneric[k].set : kGeneric[k].clear;
		const int32 v = (int32)READ_LE_UINT32(_scripts->getRecord(root, 0) + offset);
		const int g = _scripts->resolveObject(v);
		if (g < 0 || _scripts->getTypeName(_scripts->getObject(g).type) != "GenericScene") {
			why = Common::String::format("%s, and the application's field 0x%02X (%d) isn't a GenericScene", by.c_str(), offset, v);
			return -1;
		}
		int room;
		const Common::String line = describeGenericScene(*_scripts, g, room);
		why = Common::String::format("%s: object %d %s, %s", by.c_str(), g, _scripts->getObject(g).name.c_str(), line.c_str());
		return room;
	}
	why = Common::String::format("scene %d isn't a GenericScene the engine builds", scene);
	return -1;
}

Common::String TerraglyphEngine::debugGoScene(int scene, int from) {
	// D1 (WP-167): the open room closes, as for any scene change, and the
	// scene opens with @p from as the scene before (the application's +0x188).
	if (!_gen2Room)
		return "no room is open: scene_go works from a room, the Game Center or a built GenericScene's";
	if (!isSceneBuilt(scene) || scene == kSceneExitGame)
		return Common::String::format("scene %d isn't one the engine builds", scene);
	debugC(1, kDebugScript, "Debug: scene_go %d from %d, from %s", scene, from, _gen2Room->getName().c_str());
	_scene = scene;
	_previousScene = from;
	_sceneChanged = true;
	return Common::String();
}

void TerraglyphEngine::runRoomScene() {
	// SceneGameCenter (WP-157): theGenterCommonInfo as scene 12, its music
	// and gang, and its arrival. WP-158: its clicks and the idle timer. An
	// exit's sequence ends in the leave state; WP-160: so does an op 9, or
	// the toolbar's Suspects and Clues. Scene 34 isn't built
	// (21 is, WP-168; 14, WP-170), so the room closes, the player is saved, a warning names the
	// scene and the main menu comes back, signed in (D1). Closing the room
	// sets its mark. WP-161: its films, and Escape, which skips the rest of
	// the sequence that plays.
	//
	// WP-167: a GenericScene (0x44DF40) is the same room base, with no
	// Scooby Snack rule on its exits and no flag 5 for a snack. Scene 18's
	// room is picked by flag 78. Its exit to 16 is built since WP-172.
	//
	// WP-168: scene 21, the Town, the Game Center's exit with no snack gate.
	// Its exits to 19 and 22, which aren't built, leave the same way (D2).
	//
	// WP-169: scene 24, the Pizzeria, the Town's exit; its room is picked by
	// items 0 and 1. Its exits to 25 and 26, the mini-games, which aren't
	// built, leave the same way.
	//
	// WP-170: scene 14, the Pyramid Center, the Game Center's exit, and scene
	// 13, the Souvenir shop, its room by flag 86. The flashlight's sequence
	// sets the flag and ends with op 9 to 13 from 13, so the shop closes and
	// opens again, its other room.
	//
	// WP-171: scene 15, the Pyramid Entrance, 14's exit. Its exit to 16
	// opens once the doorway's snacks are eaten.
	//
	// WP-172: scene 16, the Pyramid Interior, the exit of 15 and 18, its room
	// by flag 78 too. Its torch sets the flag and ends with op 9 to 16 from
	// 16, as the flashlight's does. Its exit to 20, the King's Chamber, which
	// isn't built, leaves for the main menu.
	//
	// The room's clock stops while the engine is paused, as the mixer does:
	// a film's picture must keep with its sound.
	const bool center = _scene == kSceneGameCenter;
	const int scene = _scene;
	Common::String why;
	const int object = center ? findGameCenterRoom() : findGenericRoom(scene, why);
	const Common::String label = center ? Common::String("game center") : Common::String::format("scene %d", scene);
	const Common::String where = center ? Common::String("the Game Center") : Common::String::format("scene %d", scene);
	MmfwRoom room(*this, _gameState);
	Common::String summary;
	if (object < 0 || !room.load(*_scripts, object, scene, summary)) {
		warning("%s: %s can't be built%s%s; back to the main menu", getGameId().c_str(), where.c_str(), why.empty() ? "" : ": ", why.c_str());
		changeScene(kSceneMainMenu);
		return;
	}
	if (!why.empty())
		debugC(1, kDebugScript, "%s: %s", label.c_str(), why.c_str());
	debugC(1, kDebugScript, "%s: %s; %s signed in", label.c_str(), summary.c_str(), _playerName.empty() ? "nobody" : _playerName.c_str());
	playGen2Music(room.getMusic().value, false);
	const Common::String chose = room.arrive(_previousScene, getTotalPlayTime());
	debugC(1, kDebugScript, "%s: after scene %d, %s", label.c_str(), _previousScene, chose.c_str());
	// The room's generator, which Jinx seeds from its clock: here from the
	// engine's random source, as WP-156 D1 seeds the mystery's.
	room.seedRandom((int32)(1 + getRandomNumber(0x7FFFFFFD)));
	_gen2Room = &room;

	Graphics::ManagedSurface frame;
	const auto show = [&]() {
		room.compose(frame);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	show();
	Common::Point mouse = _system->getEventManager()->getMousePos();
	showGameCursor(room.getCursorAt(mouse));
	Common::Event e;
	Graphics::FrameLimiter limiter(_system, 60, false);
	// The cursor follows the room's mode and what is under it (WP-159: an
	// item's, a snack's, help's), so it is set whenever it changes.
	uint32 cursor = room.getCursorAt(mouse);
	while (!shouldQuit() && !_sceneChanged) {
		while (_system->getEventManager()->pollEvent(e)) {
			if (e.type == Common::EVENT_MOUSEMOVE) {
				mouse = e.mouse;
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				room.click(e.mouse, getTotalPlayTime());
				show();
			} else if (e.type == Common::EVENT_KEYDOWN && e.kbd.keycode == Common::KEYCODE_ESCAPE) {
				// 0x437130, the game's code 5.
				if (room.skip(getTotalPlayTime()))
					show();
			}
		}
		if (room.update(getTotalPlayTime()))
			show();
		if (cursor != room.getCursorAt(mouse)) {
			cursor = room.getCursorAt(mouse);
			showGameCursor(cursor);
		}
		if (room.getLeaveScene() >= 0)
			break;
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
	const int leave = room.getLeaveScene();
	// The Diary shows the room as it was last drawn (WP-163).
	_roomFrame.copyFrom(frame);
	_gen2Room = nullptr;
	room.close();
	if (_playerSlot >= 0)
		saveGen2Player();
	if (leave == kSceneMainMenu) {
		// The toolbar's main menu button (WP-159): scene 8, built.
		debugC(1, kDebugScript, "%s: the main menu button: scene %d, %s signed in", label.c_str(), leave, _playerName.empty() ? "nobody" : _playerName.c_str());
		changeScene(kSceneMainMenu);
	} else if (leave == kSceneSuspects) {
		// The toolbar's Suspects and Clues button, or a sequence's op 9
		// (WP-160).
		debugC(1, kDebugScript, "%s: to scene %d, Suspects and Clues", label.c_str(), leave);
		changeScene(leave);
	} else if (leave == kSceneDiary) {
		// The toolbar's Diary button (WP-163).
		debugC(1, kDebugScript, "%s: to scene %d, the Diary", label.c_str(), leave);
		changeScene(leave);
	} else if (leave >= 0 && leave != kSceneExitGame && isSceneBuilt(leave)) {
		debugC(1, kDebugScript, "%s: to scene %d", label.c_str(), leave);
		changeScene(leave);
	} else if (leave >= 0) {
		// WP-158 D1, WP-167 D2: the scene isn't built, so back to the main
		// menu, signed in.
		warning("%s: %s's exit leads to scene %d, which isn't built yet, so the main menu comes back with %s signed in", getGameId().c_str(),
		        center ? "the Game Center" : room.getName().c_str(), leave, _playerName.empty() ? "nobody" : _playerName.c_str());
		changeScene(kSceneMainMenu);
	}
}

void TerraglyphEngine::runDiaryScene() {
	// DiaryScene (WP-163), from the toolbar's button: the book over the room
	// as it was last drawn, its first page read at once; button 1 turns to
	// the next, after the last the first (D1); button 0, the room's picture,
	// and Escape go back. The room's music plays on (Inferred: the scene
	// neither starts nor stops any).
	MmfwDiaryScene scene;
	Common::String summary;
	if (_roomFrame.w != 640 || _roomFrame.h != 480) {
		_roomFrame.create(640, 480, Graphics::PixelFormat::createFormatRGBA32());
		_roomFrame.clear(_roomFrame.format.RGBToColor(0, 0, 0));
	}
	if (!scene.load(*_scripts, *this, _roomFrame, _previousScene, summary)) {
		warning("%s: the Diary can't be built; back to scene %d", getGameId().c_str(), _previousScene);
		changeScene(_previousScene);
		return;
	}
	debugC(1, kDebugScript, "diary: %s", summary.c_str());

	Graphics::ManagedSurface frame;
	const auto show = [&]() {
		scene.compose(frame);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	const auto act = [&](const MmfwDiaryScene::Action &a) {
		if (!a.what.empty())
			debugC(1, kDebugScript, "diary: %s", a.what.c_str());
		if (a.kind == MmfwDiaryScene::Action::kLeave) {
			if (isSceneBuilt(a.scene)) {
				changeScene(a.scene);
			} else {
				warning("%s: the Diary goes back to scene %d, which isn't built yet, so the main menu comes back", getGameId().c_str(), a.scene);
				changeScene(kSceneMainMenu);
			}
		}
	};
	act(scene.start());
	scene.update(getTotalPlayTime());
	scene.mouseMove(_system->getEventManager()->getMousePos(), false);
	show();
	uint32 cursor = scene.getCursorId();
	showGameCursor(cursor);
	bool held = false;
	Common::Event e;
	Graphics::FrameLimiter limiter(_system, 60, false);
	while (!shouldQuit() && !_sceneChanged) {
		while (!_sceneChanged && _system->getEventManager()->pollEvent(e)) {
			MmfwButtonScene::Changes c;
			if (e.type == Common::EVENT_MOUSEMOVE) {
				c = scene.mouseMove(e.mouse, held);
			} else if (e.type == Common::EVENT_LBUTTONDOWN) {
				held = true;
				c = scene.mouseDown(e.mouse);
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				held = false;
				c = scene.mouseUp(e.mouse);
			} else if (e.type == Common::EVENT_KEYDOWN && e.kbd.keycode == Common::KEYCODE_ESCAPE) {
				// 0x44A190, the game's code 5.
				act(scene.escape());
				continue;
			} else {
				continue;
			}
			if (c.redraw)
				show();
			if (c.clicked >= 0) {
				act(scene.click(c.clicked));
				// A new page's first frame runs at once.
				if (!_sceneChanged && scene.update(getTotalPlayTime()))
					show();
			}
		}
		if (_sceneChanged)
			break;
		if (scene.update(getTotalPlayTime())) {
			// The mouse may now be over the book, or off it.
			scene.mouseMove(_system->getEventManager()->getMousePos(), held);
			show();
		}
		if (cursor != scene.getCursorId()) {
			cursor = scene.getCursorId();
			showGameCursor(cursor);
		}
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
	scene.getPlayer().stopSounds();
}

void TerraglyphEngine::accuseSuspect(int suspect) {
	// 0x45D2C0 with the final clue in. The game clears the player, deletes the
	// save and plays the finale, scene 6. That isn't built, so the player and
	// the save are kept as they are and the main menu comes back (WP-160 D1).
	warning("%s: %s accused %s; the finale, scene %d, isn't built yet, so the main menu comes back with %s signed in and the save kept", getGameId().c_str(),
	        _playerName.empty() ? "nobody" : _playerName.c_str(), suspect >= 0 && suspect < MmfwMystery::kSuspects ? MmfwMystery::kSuspectNames[suspect] : "nobody",
	        MmfwSuspectsScene::kFinaleScene, _playerName.empty() ? "nobody" : _playerName.c_str());
	changeScene(kSceneMainMenu);
}

void TerraglyphEngine::runSuspectsScene() {
	// SceneSuspectsAndClues (WP-160), from the toolbar's button or a
	// sequence's op 9: the suspects met and the clues found. The room's music
	// plays on (Inferred: the scene neither starts nor stops any).
	MmfwSuspectsScene scene;
	Common::String summary;
	if (!scene.load(*_scripts, *this, _gameState, _previousScene, summary)) {
		warning("%s: the Suspects and Clues scene can't be built; back to scene %d", getGameId().c_str(), _previousScene);
		changeScene(_previousScene);
		return;
	}
	debugC(1, kDebugScript, "suspects scene: %s; %s signed in", summary.c_str(), _playerName.empty() ? "nobody" : _playerName.c_str());

	Graphics::ManagedSurface frame;
	const auto show = [&]() {
		scene.compose(frame);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	// The scene's one voice player (0x4352F0).
	Audio::SoundHandle voice;
	const auto act = [&](const MmfwSuspectsScene::Action &a) {
		if (!a.what.empty())
			debugC(1, kDebugScript, "suspects scene: %s", a.what.c_str());
		if (a.kind == MmfwSuspectsScene::Action::kSay) {
			if (!playResource(a.sound.value, voice))
				warning("%s: Suspects and Clues' %s, 0x%08x, can't be played", getGameId().c_str(), a.what.c_str(), a.sound.value);
		} else if (a.kind == MmfwSuspectsScene::Action::kLeave) {
			if (isSceneBuilt(a.scene)) {
				changeScene(a.scene);
			} else {
				warning("%s: Suspects and Clues goes back to scene %d, which isn't built yet, so the main menu comes back", getGameId().c_str(), a.scene);
				changeScene(kSceneMainMenu);
			}
		} else if (a.kind == MmfwSuspectsScene::Action::kAccuse) {
			accuseSuspect(a.suspect);
		}
	};
	scene.mouseMove(_system->getEventManager()->getMousePos(), false);
	show();
	act(scene.start(_system->getMillis()));
	uint32 cursor = scene.getSceneCursorId();
	showGameCursor(cursor);

	Common::Event e;
	Graphics::FrameLimiter limiter(_system, 60, false);
	bool held = false;
	while (!shouldQuit() && !_sceneChanged) {
		while (!_sceneChanged && _system->getEventManager()->pollEvent(e)) {
			MmfwButtonScene::Changes c;
			if (e.type == Common::EVENT_MOUSEMOVE) {
				c = scene.mouseMove(e.mouse, held);
			} else if (e.type == Common::EVENT_LBUTTONDOWN) {
				held = true;
				c = scene.mouseDown(e.mouse);
			} else if (e.type == Common::EVENT_LBUTTONUP) {
				held = false;
				c = scene.mouseUp(e.mouse);
			} else {
				continue;
			}
			if (c.redraw)
				show();
			if (c.clicked >= 0)
				act(scene.click(c.clicked, _system->getMillis()));
		}
		if (!_sceneChanged)
			act(scene.update(_system->getMillis(), _mixer->isSoundHandleActive(voice)));
		if (cursor != scene.getSceneCursorId()) {
			cursor = scene.getSceneCursorId();
			showGameCursor(cursor);
		}
		animateGameCursor();
		limiter.delayBeforeSwap();
		_system->updateScreen();
		limiter.startFrame();
	}
	_mixer->stopHandle(voice);
}

namespace {

/** A film a pass's room showed, for its log */
Common::String describeFilm(const MmfwRoom::ShownFilm &f) {
	return Common::String::format("film %s, %u frames, %u ms, %s from %u to %u ms; screen md5 %s first, %s last", f.name.c_str(), f.frames, f.length,
	                              f.ended ? "played" : "stopped", f.startedAt, f.endedAt, f.first.c_str(), f.last.c_str());
}

/** Whether @p f played to its end in its own length, on a clock of 10 ms a tick, and its picture changed */
bool filmRight(const MmfwRoom::ShownFilm &f) {
	const uint32 took = f.endedAt - f.startedAt;
	return f.ended && f.frames > 0 && f.waited == 0 && took >= f.length && took < f.length + 10 && !f.first.empty() && f.first != f.last;
}

} // End of anonymous namespace

void TerraglyphEngine::runSuspectsCheck() {
	// Suspects and Clues with no window (WP-160), after WP-159's pass, on a
	// clock of its own, 10 ms a tick: a new player, whose six clues are the
	// pass's own. The empty board; the vase, back to the Game Center; one of
	// the game's sequences there, whose op 11 gives a clue and op 9 opens the
	// scene; the clue's voice after Shaggy's line, once; five clues and five
	// suspects, each voice and text; the final clue and the accusation (D1);
	// and the save read back. Each button's flag, voice and place are kept
	// here, apart from MmfwSuspectsScene. The player is deleted; the save
	// folder must start empty.
	typedef MmfwSuspectsScene::Action Action;
	static const struct {
		uint32 button;
		uint flag;
		const char *name;
		uint32 voice; // Mummy.MMA's archive ID is 0; HD.MMA's is 0x2710
		uint32 clue;  // the ID the pass puts in its slot, 9 to 14
	} kBoard[] = {
		{ 1, 73, "helmutSuspect", 160, 0 },        { 2, 74, "starrySuspect", 158, 0 },      { 3, 75, "ishmaelSuspect", 156, 0 },
		{ 4, 76, "josephSuspect", 164, 0 },        { 5, 77, "turnbucklesSuspect", 162, 0 }, { 6, 67, "alienKeyChainClue", 228, 0 },
		{ 7, 68, "hatFeatherClue", 231, 11 },      { 8, 69, "paintbrushClue", 183, 17 },    { 9, 70, "starChartClue", 185, 23 },
		{ 10, 71, "calculatorClue", 215, 5 },      { 11, 72, "finalTreasureClue", 0x271001E1, 8 }
	};
	const char *const kSequence = "theSphinxRearSequenceEnterFromPDAGameGetClueClosed";
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "suspects pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "suspects pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "suspects pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "suspects pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "suspects pass: closed, %u clicks, %u failed", clicks, failed);
	};

	// 1. A new player, made as Sign In's Play makes one, its mark for the
	// Game Center set and its clues the pass's own.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "suspects"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		made = playSignIn(signIn, players, false).created;
	}
	expect(made && _playerSlot >= 0, "no new player");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	_gameState.marks[kSceneGameCenter] = 1;
	for (uint k = 0; k < MmfwMystery::kCluesFound; k++)
		_gameState.slots[9 + k] = kBoard[5 + k].clue;
	_scene = kSceneGameCenter;
	_previousScene = kSceneLevel;

	uint32 now = 0, soundUntil = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwSuspectsScene &scene) {
		scene.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	const auto stateMd5 = [](const MmfwGameState &state) {
		Common::MemoryWriteStreamDynamic out(DisposeAfterUse::YES);
		state.write(out);
		Common::MemoryReadStream in(out.getData(), out.size());
		return Common::computeStreamMD5AsString(in);
	};
	// What the scene said to do: a sound lasts its length on the pass's clock.
	const auto act = [&](const Action &a, const Common::String &what) {
		Common::String sound;
		if (a.kind == Action::kSay) {
			const MmfwArchive *archive = MmfwScripts::findResource(getResourceArchives(), a.sound, false);
			const MmfwSounds *sounds = archive ? getSounds(archive) : nullptr;
			const uint32 length = sounds && a.sound.getMember() < sounds->getCount() ? sounds->getLengthMs(a.sound.getMember()) : 0;
			soundUntil = now + length;
			sound = Common::String::format(": %s, %u ms", describeResource(a.sound.value, false).c_str(), length);
		}
		debugC(3, kDebugGraphics, "suspects pass: %s, %u ms: %s%s", what.c_str(), now, a.what.empty() ? "nothing" : a.what.c_str(), sound.c_str());
		return a;
	};
	// The scene opened from @p previous: its board against the flags as the
	// pass reads them, then its line.
	const auto open = [&](MmfwSuspectsScene &scene, int previous, uint32 line, const Common::String &what) {
		byte flags[MmfwGameState::kFlags];
		memcpy(flags, _gameState.flags, sizeof(flags));
		Common::String summary;
		if (!scene.load(*_scripts, *this, _gameState, previous, summary)) {
			debugC(3, kDebugGraphics, "suspects pass: %s: FAIL, not built", what.c_str());
			failed++;
			return false;
		}
		debugC(3, kDebugGraphics, "suspects pass: %s: after scene %d, %s; screen md5 %s", what.c_str(), previous, summary.c_str(), screen(scene).c_str());
		expect(_gameState.flags[66] == 0, what + ": flag 66 isn't cleared");
		Common::String board;
		for (uint k = 0; k < scene.getButtonCount(); k++) {
			const MmfwButtonScene::Button &b = scene.getButton(k);
			const bool done = b.record.id == 0;
			uint flag = 72;
			Common::String name = "done";
			for (uint n = 0; n < ARRAYSIZE(kBoard); n++) {
				if (kBoard[n].button == b.record.id) {
					flag = kBoard[n].flag;
					name = kBoard[n].name;
				}
			}
			const bool wanted = done ? !flags[72] : flags[flag] != 0;
			if (b.enabled)
				board += Common::String::format("%s%u %s", board.empty() ? "" : ", ", b.record.id, name.c_str());
			expect(b.enabled == wanted, Common::String::format("%s: button %u, %s, is %s with flag %u at %u", what.c_str(), b.record.id, name.c_str(),
			                                                   b.enabled ? "shown" : "hidden", flag, flags[flag]));
			if (b.enabled && !done)
				expect(scene.getOwner(b.record.id) == name, Common::String::format("%s: button %u is %s, not %s", what.c_str(), b.record.id,
				                                                                  scene.getOwner(b.record.id).c_str(), name.c_str()));
		}
		debugC(3, kDebugGraphics, "suspects pass: %s: the board: %s", what.c_str(), board.empty() ? "empty" : board.c_str());
		const Action a = act(scene.start(now), what);
		expect(a.kind == Action::kSay && a.sound.value == line, Common::String::format("%s: the line isn't Mummy.MMA %u", what.c_str(), line));
		expect(scene.isWaiting() && scene.getSceneCursorId() == 151, what + ": not waiting for the line, with cursor 151");
		return true;
	};
	// The clock to the arrival line's end. Returns what the scene did then.
	const auto lineEnd = [&](MmfwSuspectsScene &scene, const Common::String &what) {
		const uint32 end = soundUntil;
		Action a;
		while (scene.isWaiting()) {
			now += 10;
			a = scene.update(now, now < soundUntil);
		}
		expect(now >= end && now < end + 10, what + ": the line's state didn't end with the line");
		return act(a, what + ", the line ended");
	};
	// The clock to the next thing the scene does, or @p ms.
	const auto waitFor = [&](MmfwSuspectsScene &scene, uint32 ms, const Common::String &what) {
		const uint32 until = now + ms;
		Action a;
		while (a.kind == Action::kNone && now < until) {
			now += 10;
			a = scene.update(now, now < soundUntil);
		}
		return act(a, what);
	};
	// The mouse to button @p id, pressed and let go.
	const auto clickButton = [&](MmfwSuspectsScene &scene, uint32 id, const Common::String &what) {
		const int k = scene.findButton(id);
		Common::Point p;
		if (k < 0 || !scene.findPoint(k, p)) {
			debugC(3, kDebugGraphics, "suspects pass: FAIL, %s: button %u has no point to click", what.c_str(), id);
			failed++;
			return Action();
		}
		clicks++;
		scene.mouseMove(p, false);
		scene.mouseDown(p);
		const int clicked = scene.mouseUp(p).clicked;
		const Common::String at = Common::String::format("click %u, %s, button %u at (%d, %d), cursor %u", clicks, what.c_str(), id, p.x, p.y,
		                                                 scene.getSceneCursorId());
		expect(clicked == (int)id, what + ": the click didn't reach the button");
		return act(clicked >= 0 ? scene.click(clicked, now) : Action(), at);
	};
	const auto openRoom = [&](MmfwRoom &room, int previous, const char *what) {
		room.setSilent(true);
		Common::String summary;
		if (!room.load(*_scripts, findGameCenterRoom(), kSceneGameCenter, summary)) {
			debugC(3, kDebugGraphics, "suspects pass: %s: FAIL, not built", what);
			failed++;
			return false;
		}
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(160);
		debugC(3, kDebugGraphics, "suspects pass: %s at %u ms: after scene %d, %s", what, now, previous, chose.c_str());
		expect(room.getArrivalSequence() == -1, Common::String(what) + ": an entrance was played");
		return true;
	};
	// One of the game's "gets a clue" sequences in the Game Center, as the
	// console's seq_play runs it, until the room leaves; then the room closed
	// and the player saved, as the Game Center does.
	const auto giveClue = [&](uint flag) {
		MmfwRoom room(*this, _gameState);
		const Common::String what = Common::String::format("the sequence for flag %u", flag);
		if (!openRoom(room, kSceneSuspects, "the Game Center"))
			return;
		expect(!_gameState.flags[flag], what + ": the flag is set already");
		const int object = _scripts->findObject(kSequence);
		expect(object >= 0 && room.playSequenceAlone(object, now).empty(), what + " didn't play");
		for (const uint32 until = now + 60000; room.getLeaveScene() < 0 && now < until;) {
			now += 10;
			room.update(now);
		}
		const Common::Array<MmfwRoom::ShownFilm> films = room.takeFilms();
		for (const MmfwRoom::ShownFilm &f : films)
			debugC(3, kDebugGraphics, "suspects pass: %s: %s", what.c_str(), describeFilm(f).c_str());
		expect(films.size() == 1 && filmRight(films[0]), what + ": its film didn't play to the end");
		for (const Common::String &line : room.getSequence().takeLog())
			debugC(3, kDebugGraphics, "suspects pass: %s: %s", what.c_str(), line.c_str());
		Common::String flags;
		for (uint k = 66; k <= 77; k++)
			flags += Common::String::format(" %u", _gameState.flags[k]);
		debugC(3, kDebugGraphics, "suspects pass: %s: leaving for scene %d at %u ms; flags 66 to 77:%s", what.c_str(), room.getLeaveScene(), now, flags.c_str());
		expect(room.getLeaveScene() == 10, what + ": the room doesn't leave for scene 10");
		bool order = _gameState.flags[66] == 1;
		for (uint k = 67; k <= 72; k++)
			order = order && _gameState.flags[k] == (k <= flag ? 1 : 0);
		expect(order, what + ": flags 66 and 67 to itself aren't the ones set");
		expect(_gameState.flags[74] == 1, what + ": flag 74, Starry, isn't set");
		room.close();
		saveGen2Player();
	};

	// 2. The toolbar's button, the way in; then the empty board: the vase
	// only, and nothing where the others would be.
	{
		MmfwRoom room(*this, _gameState);
		if (openRoom(room, kSceneSuspects, "the Game Center")) {
			const auto press = [&](int32 id, const char *what) {
				for (uint k = 0; k < room.getRegions().size(); k++) {
					Common::Point p;
					const MmfwRoom::Region &r = room.getRegions()[k];
					if (r.kind != MmfwRoom::Region::kToolbar || r.index != id || !room.findPoint(k, p))
						continue;
					clicks++;
					const uint32 cursor = room.getCursorAt(p);
					debugC(3, kDebugGraphics, "suspects pass: click %u, %s, at (%d, %d), cursor %u: %s", clicks, what, p.x, p.y, cursor, room.click(p, now).c_str());
					return;
				}
				expect(false, Common::String(what) + " has no point to click");
			};
			const auto rest = [&]() {
				for (const uint32 limit = now + 60000; now < limit && (!room.isQuiet() || room.isToolbarMoving());) {
					now += 10;
					room.update(now);
				}
			};
			rest();
			press(MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
			rest();
			expect(room.isToolbarOpen(), "the toolbar isn't open");
			press(MmfwRoom::kIdSuspects, "Suspects and Clues");
			expect(room.getLeaveScene() == 10, "Suspects and Clues doesn't leave the room for scene 10");
		}
	}
	{
		MmfwSuspectsScene scene;
		if (open(scene, kSceneGameCenter, 676, "the empty board")) {
			const Action early = clickButton(scene, 0, "the vase during the line");
			expect(early.kind == Action::kNone && scene.isWaiting(), "a click during the line did something");
			const Action ended = lineEnd(scene, "the empty board");
			expect(ended.kind == Action::kNone && scene.getSceneCursorId() != 151, "something spoke after the line with no new clue");
			for (uint k = 0; k < scene.getButtonCount(); k++) {
				const MmfwButtonScene::Button &b = scene.getButton(k);
				if (b.record.id == 0)
					continue;
				const Graphics::ManagedSurface *pic = b.pictures[0].get();
				const Common::Point p(b.record.x + (pic ? pic->w / 2 : 40), b.record.y + (pic ? pic->h / 2 : 40));
				const int hit = scene.hitTest(p);
				scene.mouseMove(p, false);
				scene.mouseDown(p);
				const int clicked = scene.mouseUp(p).clicked;
				debugC(3, kDebugGraphics, "suspects pass: a click at (%d, %d), where button %u would be: hits %d, clicks %d", p.x, p.y, b.record.id, hit, clicked);
				expect(hit < 0 && clicked < 0, Common::String::format("hidden button %u took a click", b.record.id));
			}
			const Action idle = waitFor(scene, 31000, "left alone");
			expect(idle.kind == Action::kSay && idle.sound.value == 675, "the idle line isn't Mummy.MMA 675");
			const uint32 first = now;
			const Action again = waitFor(scene, 31000, "left alone again");
			expect(again.sound.value == 675 && now - first == 30000, "the idle line didn't come again 30 seconds on");
			const Action done = clickButton(scene, 0, "the vase");
			expect(done.kind == Action::kLeave && done.scene == kSceneGameCenter, "the vase doesn't go back to scene 12");
		}
		MmfwSuspectsScene boat;
		if (open(boat, 27, 676, "from the boat trip")) {
			lineEnd(boat, "from the boat trip");
			const Action done = clickButton(boat, 0, "the vase from the boat trip");
			expect(done.kind == Action::kLeave && done.scene == 31, "the vase from scene 27 doesn't go to 31");
		}
	}

	// 3. The first clue, from a sequence: its voice after the line, once.
	giveClue(67);
	{
		MmfwSuspectsScene scene;
		if (open(scene, kSceneGameCenter, 676, "the first clue")) {
			const Action spoke = lineEnd(scene, "the first clue");
			expect(spoke.kind == Action::kSay && spoke.sound.value == kBoard[5].voice, "the new clue didn't speak after the line");
		}
		MmfwSuspectsScene again;
		if (open(again, kSceneGameCenter, 676, "the first clue again")) {
			const Action spoke = lineEnd(again, "the first clue again");
			expect(spoke.kind == Action::kNone, "the clue spoke again with flag 66 clear");
		}
	}

	// 4. The second: a click on the first clue while the line plays does
	// nothing but show its text; the line plays on, and the new clue speaks.
	giveClue(68);
	{
		MmfwSuspectsScene scene;
		if (open(scene, kSceneGameCenter, 676, "the second clue")) {
			const uint32 end = soundUntil;
			now += 500;
			const Action early = clickButton(scene, 6, "the first clue during the line");
			expect(early.kind == Action::kNone && scene.isWaiting() && soundUntil == end, "a clue's click during the line did something");
			expect(scene.getTextButton() == 6, "the first clue's text isn't shown during the line");
			const Action spoke = lineEnd(scene, "the second clue");
			expect(spoke.kind == Action::kSay && spoke.sound.value == kBoard[6].voice, "the second clue didn't speak after the line");
		}
	}

	// 5. Five clues and five suspects: each one's text, gone off it, and voice.
	for (int flag = 69; flag <= 71; flag++) {
		const int given = MmfwMystery::giveNextClue(_gameState);
		debugC(3, kDebugGraphics, "suspects pass: the next clue: flag %d", given);
		expect(given == flag, Common::String::format("the next clue isn't flag %d", flag));
	}
	for (uint k = 73; k <= 77; k++)
		_gameState.flags[k] = 1;
	{
		MmfwSuspectsScene scene;
		if (open(scene, kSceneGameCenter, 676, "five clues")) {
			const Action spoke = lineEnd(scene, "five clues");
			expect(spoke.sound.value == kBoard[9].voice, "the fifth clue didn't speak after the line");
			Common::Point off;
			expect(scene.findOffPoint(off), "no point off the buttons");
			scene.mouseMove(off, false);
			const Common::String rest = screen(scene);
			Common::Array<Common::String> texts;
			for (uint k = 5; k < 10; k++) {
				Common::Point p;
				const int b = scene.findButton(kBoard[k].button);
				if (b < 0 || !scene.findPoint(b, p)) {
					expect(false, Common::String::format("no point over %s", kBoard[k].name));
					continue;
				}
				scene.mouseMove(p, false);
				const int shown = scene.getTextButton();
				const Common::String over = screen(scene);
				scene.mouseMove(off, false);
				const Common::String away = screen(scene);
				debugC(3, kDebugGraphics, "suspects pass: the mouse over %s at (%d, %d): its text %s, screen md5 %s; off it, %s", kBoard[k].name, p.x, p.y,
				       shown == (int)kBoard[k].button ? "shown" : "not shown", over.c_str(), away == rest ? "gone" : "not gone");
				expect(shown == (int)kBoard[k].button && over != rest, Common::String::format("%s's text isn't shown", kBoard[k].name));
				expect(away == rest && scene.getTextButton() < 0, Common::String::format("%s's text isn't gone off it", kBoard[k].name));
				expect(Common::find(texts.begin(), texts.end(), over) == texts.end(), Common::String::format("%s's text is another's", kBoard[k].name));
				texts.push_back(over);
			}
			for (uint k = 0; k < 10; k++) {
				const Action a = clickButton(scene, kBoard[k].button, kBoard[k].name);
				expect(a.kind == Action::kSay && a.sound.value == kBoard[k].voice, Common::String::format("%s doesn't say its own line", kBoard[k].name));
				now += 1000;
			}
		}
	}

	// 6. The sixth, the final clue: the other line, no vase, both idle lines,
	// the clue's voice, and the accusation, which changes nothing (D1).
	giveClue(72);
	Common::String saved;
	{
		MmfwGameState before;
		const Common::String err = readGen2Save(slot, before);
		expect(err.empty(), "the save can't be read before the accusation");
		saved = stateMd5(before);
		debugC(3, kDebugGraphics, "suspects pass: the save before the accusation: md5 %s", saved.c_str());
		MmfwSuspectsScene scene;
		if (open(scene, kSceneGameCenter, 165, "the final clue")) {
			const Action spoke = lineEnd(scene, "the final clue");
			expect(spoke.kind == Action::kNone, "something spoke after the final clue's line");
			const int vase = scene.findButton(0);
			Common::Point p;
			expect(vase >= 0 && !scene.findPoint(vase, p), "the vase can still be clicked");
			static const uint32 kIdle[] = { 166, 167, 166 };
			for (uint k = 0; k < ARRAYSIZE(kIdle); k++) {
				const Action idle = waitFor(scene, 31000, "left alone with the final clue");
				expect(idle.sound.value == kIdle[k], Common::String::format("idle line %u isn't Mummy.MMA %u", k + 1, kIdle[k]));
			}
			const Action clue = clickButton(scene, 11, "the final clue");
			expect(clue.kind == Action::kSay && clue.sound.value == kBoard[10].voice, "the final clue doesn't say its own line");
			Common::Point off;
			expect(scene.findOffPoint(off), "no point off the buttons with the final clue in");
			const Common::String over = screen(scene);
			const bool shown = scene.getTextButton() == 11;
			scene.mouseMove(off, false);
			const Common::String away = screen(scene);
			debugC(3, kDebugGraphics, "suspects pass: the mouse over finalTreasureClue: its text %s, screen md5 %s; off it, screen md5 %s",
			       shown ? "shown" : "not shown", over.c_str(), away.c_str());
			expect(shown && over != away && scene.getTextButton() < 0, "the final clue's text isn't shown, or isn't gone off it");
			const Common::String state = stateMd5(_gameState);
			const Action accused = clickButton(scene, 2, "Starry accused");
			expect(accused.kind == Action::kAccuse && accused.suspect == 1 && accused.scene == 6, "a click on Starry doesn't accuse them");
			if (accused.kind == Action::kAccuse)
				accuseSuspect(accused.suspect);
			debugC(3, kDebugGraphics, "suspects pass: after the accusation: scene %d, %s signed in, slot %d, the player's state %s", _scene,
			       _playerName.c_str(), _playerSlot, stateMd5(_gameState) == state ? "as it was" : "changed");
			expect(_scene == kSceneMainMenu && _playerSlot == slot && !_playerName.empty(), "the main menu isn't back with the player signed in");
			expect(stateMd5(_gameState) == state, "the accusation changed the player's state");
		}
	}
	// All six in: op 11 sets flag 66 only.
	_gameState.flags[66] = 0;
	expect(MmfwMystery::giveNextClue(_gameState) == -1 && _gameState.flags[66] == 1, "a seventh clue isn't flag 66 only");

	// 7. The save read back: the player still there, as it was.
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	listGen2Players(players);
	debugC(3, kDebugGraphics, "suspects pass: the save read back from slot %d: %s, %u players; %s; flag 72 is %u, flag 74 is %u", slot,
	       err.empty() ? "read" : err.c_str(), players.size(), err.empty() && stateMd5(back) == saved ? "as it was" : "changed", back.flags[72], back.flags[74]);
	expect(err.empty() && players.size() == 1 && stateMd5(back) == saved && back.flags[72] == 1, "the save isn't as it was before the accusation");
	finish();
}

void TerraglyphEngine::runFilmCheck() {
	// Escape with no window (WP-161 D1), after WP-160's pass, on a clock of
	// its own, 10 ms a tick. A new player's first arrival, Escape in its
	// second film; the arrival again, Escape in its first full-screen
	// animation, then in its first line; Escape at rest; a film alone, as
	// film_play shows it, Escape in it; and four of the game's sequences that
	// give something, Escape in the first film of each. The player is deleted; the save
	// folder must start empty.
	uint failed = 0, escapes = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "films pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "films pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "films pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "films pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "films pass: closed, %u escapes, %u failed", escapes, failed);
	};

	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "skipper"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		made = playSignIn(signIn, players, false).created;
	}
	expect(made && _playerSlot >= 0, "no new player");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	_scene = kSceneGameCenter;
	_previousScene = kSceneLevel;
	const int roomObject = findGameCenterRoom();

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	const auto open = [&](MmfwRoom &room, const char *what) {
		room.setSilent(true);
		Common::String summary;
		if (!room.load(*_scripts, roomObject, kSceneGameCenter, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		room.arrive(kSceneLevel, now);
		room.seedRandom(1);
		return true;
	};
	// Run the room until its sequence waits for @p wait the @p nth time, and
	// @p into ms more.
	const auto runTo = [&](MmfwRoom &room, const char *what, const char *wait, uint nth, uint32 into) {
		const MmfwSequencePlayer &s = room.getSequence();
		uint seen = 0, last = 0xFFFFFFFF;
		for (const uint32 until = now + 300000; now < until; now += 10) {
			room.update(now);
			if (s.isRunning() && s.getWait() == wait && s.getStep() != last) {
				last = s.getStep();
				if (++seen == nth) {
					for (const uint32 then = now + into; now < then;) {
						now += 10;
						room.update(now);
					}
					if (s.isRunning() && s.getWait() == wait && s.getStep() == last)
						return true;
					break;
				}
			}
		}
		expect(false, Common::String::format("%s: no %s number %u to press Escape in", what, wait, nth));
		return false;
	};
	// Escape, then the room's next update, as its loop runs it: the steps
	// Escape ran, the films and the lines since the room opened.
	struct After {
		uint films = 0, ended = 0, lines = 0;
		bool did = false, normal = false;
		int leave = -1;
		Common::String screen;
	};
	const auto escape = [&](MmfwRoom &room, const char *what) {
		After a;
		escapes++;
		room.getSequence().takeLog();
		debugC(3, kDebugGraphics, "films pass: %s: Escape at %u ms, %s; screen md5 %s", what, now, room.describeUnquiet().c_str(), screen(room).c_str());
		a.did = room.skip(now);
		room.update(now);
		for (const Common::String &line : room.getSequence().takeLog())
			debugC(3, kDebugGraphics, "films pass: %s: %s", what, line.c_str());
		for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
			debugC(3, kDebugGraphics, "films pass: %s: %s", what, describeFilm(f).c_str());
			a.films++;
			a.ended += f.ended;
		}
		a.lines = room.takeSaidLines().size();
		a.normal = room.getMode() == MmfwRoom::kModeNormal && !room.isBusy();
		a.leave = room.getLeaveScene();
		a.screen = screen(room);
		debugC(3, kDebugGraphics, "films pass: %s: after it, %s, leaving for %d, music %s, %u films of which %u ended, %u lines said; screen md5 %s", what,
		       a.normal ? "the room at rest" : "the room not at rest", a.leave, room.isMusicOn() ? "on" : "off", a.films, a.ended, a.lines, a.screen.c_str());
		return a;
	};
	// Nothing more plays once Escape has been pressed.
	const auto staysQuiet = [&](MmfwRoom &room) {
		bool quiet = true;
		for (uint k = 0; k < 300; k++) {
			now += 10;
			room.update(now);
			for (uint i = 0; i < room.getAvatarCount(); i++)
				quiet = quiet && !room.getAvatar(i).talking;
			quiet = quiet && !room.isBusy();
		}
		return quiet && room.takeFilms().empty() && room.takeSaidLines().empty();
	};

	// 1. The first arrival, Escape in its second film: the music, which comes
	// last but for the lines, is on; neither line is said; the mark is saved.
	{
		const char *const what = "the second film";
		MmfwRoom room(*this, _gameState);
		if (open(room, what) && runTo(room, what, "film", 2, 1000)) {
			expect(!room.isMusicOn(), "the music is on during the first arrival's films");
			const After a = escape(room, what);
			expect(a.did && a.films == 2 && a.ended == 1 && a.lines == 0, "Escape in the second film didn't stop it there");
			expect(a.normal && room.isMusicOn() && staysQuiet(room), "Escape in the second film didn't leave the room at rest with its music on");
		}
		room.close();
		saveGen2Player();
		MmfwGameState back;
		const Common::String err = readGen2Save(slot, back);
		expect(err.empty() && back.marks[kSceneGameCenter] == 1, "the mark isn't in the save after Escape");
	}

	// 2. Escape in the first arrival's first animation, then in its first
	// line, which is cut off.
	static const struct {
		const char *what;
		const char *wait;
		uint nth;
		uint films;
	} kOthers[] = { { "the animation", "animation", 1, 3 }, { "Fred's line", "talking", 1, 6 } };
	for (uint k = 0; k < ARRAYSIZE(kOthers); k++) {
		const char *const what = kOthers[k].what;
		_gameState.marks[kSceneGameCenter] = 0;
		MmfwRoom room(*this, _gameState);
		if (open(room, what) && runTo(room, what, kOthers[k].wait, kOthers[k].nth, 500)) {
			const After a = escape(room, what);
			expect(a.did && a.films == kOthers[k].films && a.ended == a.films && a.lines == 0, Common::String("Escape didn't stop ") + what);
			expect(a.normal && room.isMusicOn() && staysQuiet(room), Common::String("Escape in ") + what + " didn't leave the room at rest with its music on");
		}
		room.close();
	}

	// 3. At rest, Escape does nothing. Then a film alone, and Escape in it.
	{
		const char *const what = "at rest";
		MmfwRoom room(*this, _gameState);
		if (open(room, what)) {
			// Its first update starts the idle animations, so compare after it.
			room.update(now);
			const Common::String before = screen(room);
			const After a = escape(room, what);
			expect(!a.did && a.normal && a.screen == before && a.films == 0, "Escape at rest did something");
			const MmfwFilms *films = _films.empty() ? nullptr : _films.front();
			const Common::String fault = films ? room.playFilmAlone(*films, 0, now) : Common::String("there are no films");
			expect(fault.empty(), "a film alone doesn't play: " + fault);
			for (uint t = 0; t < 100; t++) {
				now += 10;
				room.update(now);
			}
			expect(room.isFilmPlaying() && room.hitTest(Common::Point(320, 240)) < 0, "a film alone isn't in the room's place");
			const After b = escape(room, "a film alone");
			expect(b.did && b.normal && b.films == 1 && b.ended == 0, "Escape didn't stop a film alone");

			// A stall of kStall ms in a film with a voice all through: it goes
			// on from where its sound ran out, 0.4 to 1.6 s on, not from where
			// the clock is, and still plays to its end.
			const uint32 kStall = 5000;
			const int index = films ? films->getArchive().findMember("Intro_02.flm") : -1;
			expect(index >= 0 && room.playFilmAlone(*films, index, now).empty(), "the film to stall doesn't play");
			for (uint t = 0; t < 1000; t++) {
				now += 10;
				room.update(now);
			}
			now += kStall;
			for (const uint32 until = now + 120000; room.isFilmPlaying() && now < until; now += 10)
				room.update(now);
			const Common::Array<MmfwRoom::ShownFilm> stalled = room.takeFilms();
			for (const MmfwRoom::ShownFilm &f : stalled)
				debugC(3, kDebugGraphics, "films pass: a stall of %u ms: %s; it waited %u ms", kStall, describeFilm(f).c_str(), f.waited);
			expect(stalled.size() == 1 && stalled[0].ended && stalled[0].waited >= kStall - 1600 && stalled[0].waited <= kStall - 300,
			       "a stalled film didn't wait for its sound");
		}
		room.close();
	}

	// 4. Escape in the first film of four of the game's sequences. The first
	// gives its clue before the film and opens Suspects and Clues after it.
	// The others do all they do after it: a flag and a scene change, an item,
	// and a clue and a scene change.
	const auto countClues = [&]() {
		uint n = 0;
		for (uint f = 67; f <= 72; f++)
			n += _gameState.flags[f];
		return n;
	};
	const auto hasItem = [&](uint32 item) { return Common::find(_gameState.set.begin(), _gameState.set.end(), item) != _gameState.set.end(); };
	static const struct {
		const char *name;
		uint cluesBefore, cluesAfter; // given by the film, and by its Escape
		int flag, item;               // set by Escape, or -1
		int leave;
	} kSkipped[] = {
		{ "theSphinxRearSequenceEnterFromPDAGameGetClueClosed", 1, 1, -1, -1, kSceneSuspects },
		{ "theBoatTripToDockNothingCollected1Sequence", 0, 0, 59, -1, 28 },
		{ "thePyramidChaseSequenceEnter", 0, 0, -1, 0, -1 },
		{ "theSphinxHiddenChamberSequenceLeaveToFinale", 0, 1, -1, -1, kSceneSuspects }
	};
	for (uint k = 0; k < ARRAYSIZE(kSkipped); k++) {
		const char *const what = kSkipped[k].name;
		MmfwRoom room(*this, _gameState);
		const int object = _scripts->findObject(what);
		const uint clues = countClues();
		if (open(room, what) && object >= 0 && room.playSequenceAlone(object, now).empty() && runTo(room, what, "film", 1, 1000)) {
			room.takeSaidLines();
			expect(countClues() == clues + kSkipped[k].cluesBefore && room.getLeaveScene() < 0 && (kSkipped[k].flag < 0 || !_gameState.flags[kSkipped[k].flag]) &&
			           (kSkipped[k].item < 0 || !hasItem(kSkipped[k].item)),
			       Common::String(what) + ": what it gives isn't as it should be in its film");
			const After a = escape(room, what);
			debugC(3, kDebugGraphics, "films pass: %s: %u clues in, %u before it; %u items", what, countClues(), clues, _gameState.set.size());
			expect(a.did && a.films == 1 && a.ended == 0 && a.lines == 0, Common::String(what) + ": Escape didn't stop its film");
			expect(countClues() == clues + kSkipped[k].cluesAfter, Common::String(what) + ": Escape lost its clue");
			expect(kSkipped[k].flag < 0 || _gameState.flags[kSkipped[k].flag] == 1, Common::String(what) + ": Escape lost its flag");
			expect(kSkipped[k].item < 0 || hasItem(kSkipped[k].item), Common::String(what) + ": Escape lost its item");
			expect(a.leave == kSkipped[k].leave, Common::String(what) + ": Escape lost its scene change");
		} else {
			expect(false, Common::String(what) + ": it didn't play to its film");
		}
		room.close();
	}
	finish();
}

void TerraglyphEngine::runDiaryCheck() {
	// The Diary with no window (WP-163), after WP-161's pass, on a clock of
	// its own, 10 ms a tick: a new player in the Game Center with no Diary;
	// one of the game's own sequences that gives it (its film, then op 12);
	// the toolbar's button; page 1 over the room's picture, read to its end;
	// five clicks on the book's right edge, pages 2 to 5 and page 1 again
	// (D1); a click during a voice; a click on the book, which does nothing;
	// a click off it, back with no entrance; opened again at page 1; Escape;
	// and the save read back. The player is deleted; the save folder must
	// start empty.
	typedef MmfwDiaryScene::Action Action;
	static const uint32 kVoices[] = { 1134, 1135, 1136, 1137, 1138 }; // Mummy.MMA, archive ID 0
	static const int16 kLabels[] = { 3, 4, 5, 6, 7 };
	const char *const kSequence = "theServantsChamberSequenceYesDaphneDiarySelected";
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "diary pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "diary pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "diary pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "diary pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "diary pass: closed, %u clicks, %u failed", clicks, failed);
	};

	// 1. A new player, made as Sign In's Play makes one, its mark for the
	// Game Center set.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "diary"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		made = playSignIn(signIn, players, false).created;
	}
	expect(made && _playerSlot >= 0, "no new player");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	_gameState.marks[kSceneGameCenter] = 1;
	_scene = kSceneGameCenter;
	_previousScene = kSceneLevel;

	uint32 now = 0;
	Graphics::ManagedSurface frame, roomFrame;
	const auto roomScreen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	const auto diaryScreen = [&](const MmfwDiaryScene &scene) {
		scene.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	// The Game Center after the Diary: no entrance.
	const auto openRoom = [&](MmfwRoom &room, const char *what) {
		room.setSilent(true);
		Common::String summary;
		if (!room.load(*_scripts, findGameCenterRoom(), kSceneGameCenter, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		const Common::String chose = room.arrive(kSceneDiary, now);
		room.seedRandom(163);
		debugC(3, kDebugGraphics, "diary pass: %s at %u ms: after scene %d, %s; the Diary %s, flag 4 is %u", what, now, kSceneDiary, chose.c_str(),
		       room.isDiaryShown() ? "shown" : "not shown", _gameState.flags[4]);
		expect(room.getArrivalSequence() == -1, Common::String(what) + ": an entrance was played");
		return true;
	};
	const auto rest = [&](MmfwRoom &room) {
		for (const uint32 limit = now + 60000; now < limit && (!room.isQuiet() || room.isToolbarMoving());) {
			now += 10;
			room.update(now);
		}
	};
	// The toolbar's button @p id, if it has a point to click.
	const auto press = [&](MmfwRoom &room, int32 id, const char *what) {
		for (uint k = 0; k < room.getRegions().size(); k++) {
			Common::Point p;
			const MmfwRoom::Region &r = room.getRegions()[k];
			if (r.kind != MmfwRoom::Region::kToolbar || r.index != id || !room.findPoint(k, p))
				continue;
			clicks++;
			const uint32 cursor = room.getCursorAt(p);
			debugC(3, kDebugGraphics, "diary pass: click %u, %s, at (%d, %d), cursor %u: %s", clicks, what, p.x, p.y, cursor, room.click(p, now).c_str());
			return true;
		}
		return false;
	};
	// The toolbar opened, then the Diary: the room leaves for scene 11, its
	// picture as last drawn kept.
	const auto toDiary = [&](MmfwRoom &room, const char *what) {
		rest(room);
		if (!room.isToolbarOpen()) {
			press(room, MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
			rest(room);
		}
		expect(room.isToolbarOpen() && room.isDiaryShown(), Common::String(what) + ": the toolbar isn't open with the Diary");
		expect(press(room, MmfwRoom::kIdDiary, "the Diary"), Common::String(what) + ": the Diary has no point to click");
		const Common::String md5 = roomScreen(room);
		roomFrame.copyFrom(frame);
		debugC(3, kDebugGraphics, "diary pass: %s: the room leaves for scene %d; its picture, screen md5 %s", what, room.getLeaveScene(), md5.c_str());
		expect(room.getLeaveScene() == kSceneDiary, Common::String(what) + ": the room doesn't leave for scene 11");
		room.close();
		saveGen2Player();
		return md5;
	};
	// A page from its start, run until it holds: its label, its one voice,
	// and that the voice ends before the hold.
	const auto runPage = [&](MmfwDiaryScene &scene, const Action &a, uint page, const Common::String &what) {
		const uint32 from = now;
		uint32 voiceAt = 0;
		Common::Array<uint32> voices;
		scene.update(now);
		for (const uint32 limit = now + 40000; !scene.isHeld() && now < limit;) {
			Common::Array<uint32> played = scene.getPlayer().takeSounds();
			if (!played.empty() && voices.empty())
				voiceAt = now;
			voices.push_back(played);
			now += 10;
			scene.update(now);
		}
		voices.push_back(scene.getPlayer().takeSounds());
		const MmfwScripts::Resource r = { voices.empty() ? 0xFFFFFFFF : voices[0] };
		const MmfwArchive *archive = voices.empty() ? nullptr : MmfwScripts::findResource(getResourceArchives(), r, false);
		const MmfwSounds *sounds = archive ? getSounds(archive) : nullptr;
		const uint32 length = sounds && r.getMember() < sounds->getCount() ? sounds->getLengthMs(r.getMember()) : 0;
		debugC(3, kDebugGraphics, "diary pass: %s, %u ms: %s; label %d runs; voice %s, %u ms, from %u ms; %s at %u ms; screen md5 %s", what.c_str(), from,
		       a.what.c_str(), scene.getPlayer().getLabel(), voices.empty() ? "none" : describeResource(voices[0], false).c_str(), length, voiceAt,
		       scene.isHeld() ? "held" : "not held", now, diaryScreen(scene).c_str());
		expect(a.kind == Action::kPage && a.page == page && a.label == kLabels[page - 1] && scene.getPlayer().getLabel() == kLabels[page - 1],
		       Common::String::format("%s: not page %u, label %d", what.c_str(), page, kLabels[page - 1]));
		expect(voices.size() == 1 && voices[0] == kVoices[page - 1], Common::String::format("%s: the voice isn't Mummy.MMA %u alone", what.c_str(), kVoices[page - 1]));
		expect(scene.isHeld() && length > 0 && voiceAt + length <= now, what + ": the page doesn't hold after its voice's end");
	};
	// The mouse to button @p id, pressed and let go.
	const auto clickButton = [&](MmfwDiaryScene &scene, uint32 id, const Common::String &what) {
		const int k = scene.findButton(id);
		Common::Point p;
		if (k < 0 || !scene.findPoint(k, p)) {
			expect(false, Common::String::format("%s: button %u has no point to click", what.c_str(), id));
			return Action();
		}
		clicks++;
		scene.mouseMove(p, false);
		const uint32 cursor = scene.getCursorId();
		scene.mouseDown(p);
		const int clicked = scene.mouseUp(p).clicked;
		expect(clicked == (int)id, what + ": the click didn't reach the button");
		const Action a = clicked >= 0 ? scene.click(clicked) : Action();
		debugC(3, kDebugGraphics, "diary pass: click %u, %s, button %u at (%d, %d), cursor %u, %u ms: %s", clicks, what.c_str(), id, p.x, p.y, cursor, now,
		       a.what.empty() ? "nothing" : a.what.c_str());
		return a;
	};
	// Scene 11 over @p room's picture, opened from the Game Center.
	const auto openDiary = [&](MmfwDiaryScene &scene, const Common::String &roomMd5, const char *what) {
		Common::String summary;
		if (!scene.load(*_scripts, *this, roomFrame, kSceneGameCenter, summary)) {
			expect(false, Common::String(what) + ": the Diary isn't built");
			return false;
		}
		const int room = scene.findButton(MmfwDiaryScene::kButtonRoom);
		const Common::String still = room >= 0 && scene.getButton(room).pictures[0] ? hashRgba(scene.getButton(room).pictures[0]->rawSurface()) : "-";
		debugC(3, kDebugGraphics, "diary pass: %s: %s; button 0's picture md5 %s", what, summary.c_str(), still.c_str());
		expect(still == roomMd5, Common::String(what) + ": button 0's picture isn't the room as last drawn");
		return true;
	};

	// 2. The Game Center with flag 4 clear: no Diary in the toolbar.
	{
		MmfwRoom room(*this, _gameState);
		if (openRoom(room, "the Game Center")) {
			rest(room);
			press(room, MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
			rest(room);
			expect(room.isToolbarOpen(), "the toolbar isn't open");
			const bool none = !room.isDiaryShown() && !press(room, MmfwRoom::kIdDiary, "the Diary");
			debugC(3, kDebugGraphics, "diary pass: the toolbar open with flag 4 at %u: the Diary %s; screen md5 %s", _gameState.flags[4],
			       none ? "isn't there" : "is there", roomScreen(room).c_str());
			expect(none && _gameState.flags[4] == 0, "the Diary is in the toolbar with flag 4 clear");

			// 3. The game's sequence that gives the Diary, as seq_play runs it:
			// its film, then op 12, flag 4 and the toolbar with the Diary.
			const int object = _scripts->findObject(kSequence);
			expect(object >= 0 && room.playSequenceAlone(object, now).empty(), Common::String(kSequence) + " didn't play");
			for (const uint32 until = now + 60000; now < until && (room.getSequence().isRunning() || !room.isQuiet() || room.isToolbarMoving());) {
				now += 10;
				room.update(now);
			}
			const Common::Array<MmfwRoom::ShownFilm> films = room.takeFilms();
			for (const MmfwRoom::ShownFilm &f : films)
				debugC(3, kDebugGraphics, "diary pass: %s: %s", kSequence, describeFilm(f).c_str());
			expect(films.size() == 1 && filmRight(films[0]), "the sequence's film didn't play to the end");
			for (const Common::String &line : room.getSequence().takeLog())
				debugC(3, kDebugGraphics, "diary pass: %s: %s", kSequence, line.c_str());
			debugC(3, kDebugGraphics, "diary pass: the sequence ended at %u ms: flag 4 is %u, the Diary %s, the toolbar %s; screen md5 %s", now,
			       _gameState.flags[4], room.isDiaryShown() ? "shown" : "not shown", room.isToolbarOpen() ? "open" : "shut", roomScreen(room).c_str());
			expect(_gameState.flags[4] == 1 && room.isDiaryShown(), "the sequence didn't set flag 4 and show the Diary");
			toDiary(room, "the Diary from the toolbar");
		}
	}

	// 4. Page 1 over the room, then five clicks on the right edge: pages 2
	// to 5, and page 1 again.
	const Common::String firstRoom = hashRgba(roomFrame.rawSurface());
	{
		MmfwDiaryScene scene;
		if (openDiary(scene, firstRoom, "opened")) {
			runPage(scene, scene.start(), 1, "opened");
			// The cursors: the room's picture, the book, the right edge.
			Common::Point onRoom, onBook, onEdge;
			const bool points = scene.findPoint(scene.findButton(MmfwDiaryScene::kButtonRoom), onRoom) && scene.findOffPoint(onBook) &&
			                    scene.findPoint(scene.findButton(MmfwDiaryScene::kButtonNextPage), onEdge);
			expect(points, "no point on the room's picture, the book and the right edge");
			if (points) {
				scene.mouseMove(onRoom, false);
				const uint32 c0 = scene.getCursorId();
				scene.mouseMove(onBook, false);
				const uint32 c1 = scene.getCursorId();
				scene.mouseMove(onEdge, false);
				const uint32 c2 = scene.getCursorId();
				debugC(3, kDebugGraphics, "diary pass: the cursor on the room's picture at (%d, %d) %u, on the book at (%d, %d) %u, on the right edge at (%d, %d) %u",
				       onRoom.x, onRoom.y, c0, onBook.x, onBook.y, c1, onEdge.x, onEdge.y, c2);
				expect(c0 == 154 && c1 == MmfwButtonScene::kBackgroundCursor && c2 == 159, "the cursors aren't 154, 100 and 159");
			}
			for (uint n = 2; n <= 6; n++) {
				const uint page = n <= 5 ? n : 1;
				const Common::String what = Common::String::format("the right edge, turn %u", n - 1);
				runPage(scene, clickButton(scene, MmfwDiaryScene::kButtonNextPage, what), page, what);
			}

			// 5. A click during the voice: the next page at once.
			const Action a = clickButton(scene, MmfwDiaryScene::kButtonNextPage, "the right edge, turn 6");
			for (const uint32 until = now + 3000; now < until;) {
				now += 10;
				scene.update(now);
			}
			Common::Array<uint32> mid = scene.getPlayer().takeSounds();
			debugC(3, kDebugGraphics, "diary pass: 3000 ms into page %u: label %d, voice %s; screen md5 %s", a.page, scene.getPlayer().getLabel(),
			       mid.empty() ? "none" : describeResource(mid[0], false).c_str(), diaryScreen(scene).c_str());
			expect(a.page == 2 && mid.size() == 1 && mid[0] == kVoices[1] && !scene.isHeld(), "page 2's voice doesn't play 3000 ms in");
			// The click stops the voice, before the next page's first frame.
			const uint32 before = scene.getPlayer().getChannelSound(0);
			const Action cut = clickButton(scene, MmfwDiaryScene::kButtonNextPage, "the right edge during page 2's voice");
			const uint32 after = scene.getPlayer().getChannelSound(0);
			debugC(3, kDebugGraphics, "diary pass: page 2's voice at the click, %u ms: %s before it, %s after it; %s", now,
			       before == 0xFFFFFFFF ? "none" : describeResource(before, false).c_str(), after == 0xFFFFFFFF ? "stopped" : describeResource(after, false).c_str(),
			       scene.getPlayer().describeSprites().c_str());
			expect(before == kVoices[1] && after == 0xFFFFFFFF, "the click didn't stop page 2's voice");
			runPage(scene, cut, 3, "the right edge during page 2's voice");

			// 6. A click on the book does nothing; one off it goes back.
			if (points) {
				clicks++;
				scene.mouseMove(onBook, false);
				scene.mouseDown(onBook);
				const int clicked = scene.mouseUp(onBook).clicked;
				scene.update(now);
				debugC(3, kDebugGraphics, "diary pass: click %u, the book at (%d, %d): hits %d, clicks %d; page %u, label %d", clicks, onBook.x, onBook.y,
				       scene.hitTest(onBook), clicked, scene.getPage(), scene.getPlayer().getLabel());
				expect(clicked < 0 && scene.getPage() == 3, "a click on the book did something");
			}
			const Action back = clickButton(scene, MmfwDiaryScene::kButtonRoom, "the room's picture");
			expect(back.kind == Action::kLeave && back.scene == kSceneGameCenter, "the room's picture doesn't go back to scene 12");
		}
	}

	// 7. Back in the Game Center: no entrance, the Diary still there. Opened
	// again, it starts at page 1; Escape goes back.
	{
		MmfwRoom room(*this, _gameState);
		if (openRoom(room, "back in the Game Center")) {
			expect(room.isDiaryShown(), "the Diary isn't in the toolbar after it");
			const Common::String md5 = toDiary(room, "the Diary again");
			MmfwDiaryScene scene;
			if (openDiary(scene, md5, "opened again")) {
				runPage(scene, scene.start(), 1, "opened again");
				const Action esc = scene.escape();
				debugC(3, kDebugGraphics, "diary pass: Escape, %u ms: %s", now, esc.what.c_str());
				expect(esc.kind == Action::kLeave && esc.scene == kSceneGameCenter, "Escape doesn't go back to scene 12");
			}
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (openRoom(room, "back in the Game Center after Escape")) {
			expect(room.isDiaryShown(), "the Diary isn't in the toolbar after Escape");
			room.close();
			saveGen2Player();
		}
	}

	// 8. The save read back: flag 4 kept.
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	listGen2Players(players);
	debugC(3, kDebugGraphics, "diary pass: the save read back from slot %d: %s, %u players; flag 4 is %u", slot, err.empty() ? "read" : err.c_str(),
	       players.size(), back.flags[4]);
	expect(err.empty() && players.size() == 1 && back.flags[4] == 1, "the save doesn't keep flag 4");
	finish();
}

void TerraglyphEngine::runServantsChamberCheck() {
	// The Servants Chamber with no window (WP-167), after WP-163's pass, on a
	// clock of its own, 10 ms a tick, the room's generator seeded with kSeed.
	// Scene 18 after scene 16, as scene_go opens it (D1): flag 78 clear, the
	// room with Daphne, its entrance and the idle timer with no sequences; the
	// face, the sky and the vase; Daphne; the map with nothing, twice; the
	// charcoal and the rubbing given and held on the map, which empties and
	// refills the idle sequences (ops 19 and 17); an idle tick that draws one;
	// the Diary; Daphne twice; the exit to 16 (D2); the room again. Then a
	// new player with flag 78 set: the room without Daphne, its idle timer
	// with no lines, Fred and the Diary. The saves are read back and every
	// player made is deleted; the save folder must start empty.
	const int32 kSeed = 167;
	const int32 kMap = 2, kDiary = 0, kDaphne = 3;
	const char *const kWith = "theServantsChamberWithDaphneCommonInfo";
	const char *const kWithout = "theServantsChamberWithoutDaphneCommonInfo";
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "servants chamber pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "servants chamber pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "servants chamber pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "servants chamber pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "servants chamber pass: closed, %u clicks, %u failed", clicks, failed);
	};
	// A new player, made as Sign In's Play makes one.
	const auto makePlayer = [&](const char *name) {
		listGen2Players(players);
		_scene = _previousScene = 0;
		changeScene(kSceneMainMenu);
		changeScene(kSceneSignIn);
		MmfwSignInScene signIn;
		Common::String sum;
		bool made = signIn.load(*_scripts, *this, sum);
		if (made) {
			signIn.setPlayers(playerNames(players));
			_firstSignIn = false;
			for (const char *c = name; *c; c++) {
				uint32 id;
				if (signIn.mapCharacter(*c, id))
					signIn.edit(id);
			}
			made = playSignIn(signIn, players, false).created;
		}
		expect(made && _playerSlot >= 0, Common::String::format("no new player %s", name));
		_scene = kSceneServantsChamber;
		_previousScene = kScenePyramidInterior;
		return made && _playerSlot >= 0;
	};

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	const auto idleList = [](const MmfwRoom &room) {
		Common::String s;
		for (int32 id : room.getIdleSequences())
			s += Common::String::format("%s%d", s.empty() ? "" : " ", id);
		return s.empty() ? Common::String("none") : s;
	};
	const auto held = [&](int32 item) {
		return Common::find(_gameState.set.begin(), _gameState.set.end(), (uint32)item) != _gameState.set.end();
	};
	// Scene 18 after scene 16, its room by flag 78, silent.
	const auto open = [&](MmfwRoom &room, const char *what) {
		room.setSilent(true);
		Common::String why, summary;
		const int object = findGenericRoom(kSceneServantsChamber, why);
		debugC(3, kDebugGraphics, "servants chamber pass: %s: scene %d, %s", what, kSceneServantsChamber, why.c_str());
		// The warning runRoomScene gives when the room can't be built.
		if (object < 0)
			warning("%s: scene %d can't be built: %s; back to the main menu", getGameId().c_str(), kSceneServantsChamber, why.c_str());
		if (object < 0 || !room.load(*_scripts, object, kSceneServantsChamber, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		const Common::String chose = room.arrive(kScenePyramidInterior, now);
		room.seedRandom(kSeed);
		debugC(3, kDebugGraphics, "servants chamber pass: %s at %u ms: %s; after scene %d, %s; idle sequences %s; music %s; screen md5 %s", what, now,
		       summary.c_str(), kScenePyramidInterior, chose.c_str(), idleList(room).c_str(), room.isMusicOn() ? "on" : "off", screen(room).c_str());
		return true;
	};
	// What the room has done since the last call, logged.
	bool mouthsRight = true;
	Common::Array<MmfwRoom::ShownFilm> films;
	Common::Array<Common::String> ticks;
	const auto drain = [&](MmfwRoom &room, const char *what) {
		for (const Common::String &s : room.takeStarted())
			debugC(3, kDebugGraphics, "servants chamber pass: %s: sequence %s started at %u ms", what, s.c_str(), now);
		for (const Common::String &l : room.getSequence().takeLog())
			debugC(3, kDebugGraphics, "servants chamber pass: %s: %s", what, l.c_str());
		for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
			const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
			mouthsRight = mouthsRight && same;
			debugC(3, kDebugGraphics, "servants chamber pass: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
		}
		for (const Common::String &t : room.takeIdleTicks()) {
			ticks.push_back(t);
			debugC(3, kDebugGraphics, "servants chamber pass: %s: %s at %u ms, screen md5 %s", what, t.c_str(), now, screen(room).c_str());
		}
		for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
			films.push_back(f);
			debugC(3, kDebugGraphics, "servants chamber pass: %s: %s", what, describeFilm(f).c_str());
		}
	};
	// Run the clock until the room is quiet, or leaves: each wait with the
	// screen's MD5.
	const auto settle = [&](MmfwRoom &room, const char *what) {
		const uint32 kLimit = now + 120 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		drain(room, what);
		while ((!room.isQuiet() || room.isToolbarMoving()) && room.getMode() != MmfwRoom::kModeLeave && now < kLimit) {
			now += 10;
			room.update(now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait))
				debugC(3, kDebugGraphics, "servants chamber pass: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, screen(room).c_str());
			lastStep = s.getStep();
			lastWait = wait;
			drain(room, what);
		}
		debugC(3, kDebugGraphics, "servants chamber pass: %s: %s at %u ms; idle sequences %s; screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       room.isQuiet() ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, idleList(room).c_str(), screen(room).c_str());
		expect(room.isQuiet() || room.getMode() == MmfwRoom::kModeLeave, Common::String(what) + ": the room didn't come to rest");
	};
	// The idle timer, run until a tick's text has @p want, at most @p limit ticks.
	const auto idleUntil = [&](MmfwRoom &room, const char *what, const char *want, uint limit) {
		ticks.clear();
		const uint32 kLimit = now + (limit + 1) * 60 * 1000;
		Common::String found;
		while (found.empty() && ticks.size() < limit && now < kLimit) {
			now += 10;
			room.update(now);
			drain(room, what);
			for (const Common::String &t : ticks) {
				if (found.empty() && t.contains(want))
					found = t;
			}
		}
		expect(!found.empty(), Common::String::format("%s: no idle tick in %u has \"%s\"", what, limit, want));
		settle(room, what);
		return found;
	};
	// The region of @p kind whose avatar ID, picture ID or exit scene is @p which.
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, const char *what) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			const MmfwRoom::Region &r = regions[k];
			if (r.kind != kind)
				continue;
			const int32 target = kind == MmfwRoom::Region::kAvatar ? room.getAvatar(r.index).id : kind == MmfwRoom::Region::kClickable ||
			                     kind == MmfwRoom::Region::kToolbar ? r.index : room.getRegionTarget(r);
			Common::Point p;
			if (target != which || !room.findPoint(k, p))
				continue;
			clicks++;
			const uint32 cursor = room.getCursorAt(p);
			const Common::String did = room.click(p, now);
			debugC(3, kDebugGraphics, "servants chamber pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what, p.x, p.y, cursor, now, did.c_str());
			return did;
		}
		expect(false, Common::String(what) + ": no region to click");
		return Common::String();
	};
	// Item @p item given as op 7 gives it, as item_give does.
	const auto give = [&](MmfwRoom &room, int32 item, const char *what) {
		debugC(3, kDebugGraphics, "servants chamber pass: item_give %d, %s: %s", item, what, room.giveItem(item).c_str());
		settle(room, what);
	};
	// Item @p item picked up from the open toolbar, then clicked on picture @p id.
	const auto use = [&](MmfwRoom &room, int32 item, int32 id, const char *what) {
		if (!room.isToolbarOpen()) {
			clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
			settle(room, "the toolbar opening");
		}
		int slot = -1;
		for (uint k = 0; k < 4 && slot < 0; k++)
			slot = room.getSlotItem(k) == item ? (int)k : -1;
		expect(slot >= 0, Common::String::format("%s: item %d isn't in a slot", what, item));
		if (slot < 0)
			return Common::String();
		const Common::String up = clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSlot0 + slot, "its slot");
		expect(room.getHeldItem() == item, Common::String::format("%s: item %d isn't held", what, item));
		return clickOn(room, MmfwRoom::Region::kPicture, id, what);
	};
	// Film @p member played to its end, alone. SCfirstEntry (16) ends on the
	// picture it starts on, so its last frame is held to the one
	// tools/Get-MmfwFilm.ps1 gives (its Last) instead of to a change.
	const auto filmIs = [&](uint32 member, const char *what, const char *last) {
		bool one = films.size() == 1 && films[0].name.hasPrefix(Common::String::format("Mummy_01.MMF %u ", member));
		if (one && last) {
			const uint32 took = films[0].endedAt - films[0].startedAt;
			one = films[0].ended && films[0].frames > 0 && films[0].waited == 0 && took >= films[0].length && took < films[0].length + 10 &&
			      films[0].last == last;
		} else if (one) {
			one = filmRight(films[0]);
		}
		expect(one, Common::String::format("%s: Mummy_01.MMF %u didn't play to its end, alone", what, member));
		films.clear();
	};

	// 1. A new player; scene 18 after 16 with flag 78 clear: the room with
	// Daphne, its music, entrance 222 the first time (flag 35).
	if (!makePlayer("servants")) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	{
		MmfwRoom room(*this, _gameState);
		if (!open(room, "the room with Daphne")) {
			finish();
			return;
		}
		expect(room.getName() == kWith && room.getAvatarCount() == 2 && room.getMusic().value == 1147 && room.isMusicOn(),
		       "the room isn't the one with Daphne, two avatars and Mummy.MMA 1147");
		expect(room.getArrivalSequence() == 222 && _gameState.flags[35] == 1, "the first entrance isn't 222 with flag 35");
		settle(room, "the entrance");
		expect(mouthsRight, "the entrance's lines didn't show the rule's mouths");

		// 2. The idle timer before op 17: lines, and no sequences to draw.
		idleUntil(room, "the idle timer before the map", "no sequences", 60);

		// 3. The face, the sky and the vase: label 2 each.
		static const char *const kClickables[] = { "the face", "the sky", "the vase" };
		for (uint c = 0; c < ARRAYSIZE(kClickables); c++) {
			const Common::String did = clickOn(room, MmfwRoom::Region::kClickable, c, kClickables[c]);
			expect(did.hasSuffix("; label 2"), Common::String(kClickables[c]) + " didn't play label 2");
			settle(room, kClickables[c]);
		}

		// 4. Daphne before the Diary: her answer.
		const Common::String answer = clickOn(room, MmfwRoom::Region::kAvatar, kDaphne, "Daphne before the Diary");
		expect((answer.contains(" says ") || answer.contains("fidgets")) && !answer.contains("sequence"), "Daphne didn't answer");
		settle(room, "Daphne's answer");

		// 5. The map with nothing: 224, flag 38, film 16; again, 227.
		expect(clickOn(room, MmfwRoom::Region::kPicture, kMap, "the map").contains("sequence 224"), "the map didn't play 224");
		settle(room, "the map");
		filmIs(16, "the map", "8a8b75c96b31385289bf37af18a5746c");
		expect(_gameState.flags[38] == 1, "224 didn't set flag 38");
		expect(clickOn(room, MmfwRoom::Region::kPicture, kMap, "the map again").contains("sequence 227"), "the map again didn't play 227");
		settle(room, "the map again");

		// 6. Charcoal given and held on the map: 230.
		give(room, 2, "the charcoal");
		expect(use(room, 2, kMap, "the charcoal on the map").contains("sequence 230"), "the charcoal on the map didn't play 230");
		settle(room, "the charcoal on the map");

		// 7. The rubbing given and held on the map: 234. The idle sequences
		// emptied, then 235 and 236; the map hidden and given; the rubbing
		// gone; flag 1.
		give(room, 6, "the rubbing");
		expect(use(room, 6, kMap, "the rubbing on the map").contains("sequence 234"), "the rubbing on the map didn't play 234");
		settle(room, "the rubbing on the map");
		filmIs(15, "the rubbing on the map", nullptr);
		debugC(3, kDebugGraphics, "servants chamber pass: after 234: idle sequences %s; the map %s; item 10 %s, item 6 %s; flag 1 is %u",
		       idleList(room).c_str(), room.isObjectShown(kMap) ? "shown" : "hidden", held(10) ? "held" : "not held", held(6) ? "held" : "not held",
		       _gameState.flags[1]);
		expect(idleList(room) == "235 236", "op 19 and op 17 didn't leave the idle sequences 235 and 236");
		expect(!room.isObjectShown(kMap) && held(10) && !held(6) && _gameState.flags[1] == 1, "234 didn't take the map");

		// 8. An idle tick that draws a sequence: 235 or 236.
		const Common::String drew = idleUntil(room, "the idle timer after the map", "sequence 23", 60);
		expect(drew.contains("sequence 235") || drew.contains("sequence 236"), "the idle tick didn't draw 235 or 236");

		// 9. The Diary: 237, film 13, flag 4, the toolbar's Diary.
		expect(clickOn(room, MmfwRoom::Region::kPicture, kDiary, "the Diary").contains("sequence 237"), "the Diary didn't play 237");
		settle(room, "the Diary");
		filmIs(13, "the Diary", nullptr);
		debugC(3, kDebugGraphics, "servants chamber pass: after 237: flag 4 is %u, the Diary %s, in the toolbar %s, the music %s", _gameState.flags[4],
		       room.isObjectShown(kDiary) ? "shown" : "hidden", room.isDiaryShown() ? "shown" : "not shown", room.isMusicOn() ? "on" : "off");
		expect(_gameState.flags[4] == 1 && !room.isObjectShown(kDiary) && room.isDiaryShown() && room.isMusicOn(), "237 didn't give the Diary");

		// 10. Daphne: 238, then 239.
		expect(clickOn(room, MmfwRoom::Region::kAvatar, kDaphne, "Daphne").contains("sequence 238"), "Daphne didn't play 238");
		settle(room, "Daphne");
		expect(clickOn(room, MmfwRoom::Region::kAvatar, kDaphne, "Daphne again").contains("sequence 239"), "Daphne again didn't play 239");
		settle(room, "Daphne again");
		expect(_gameState.flags[36] == 1 && _gameState.flags[37] == 1, "Daphne's sequences didn't set flags 36 and 37");
		expect(mouthsRight, "a line didn't show the rule's mouths");

		// 11. The exit: 243 or 244, then scene 16 (WP-172), the mark for 18.
		const Common::String out = clickOn(room, MmfwRoom::Region::kExit, kScenePyramidInterior, "the exit to 16");
		expect(out.contains("sequence 243") || out.contains("sequence 244"), "the exit didn't play 243 or 244");
		settle(room, "the exit to 16");
		expect(room.getLeaveScene() == kScenePyramidInterior, "the exit didn't leave for scene 16");
		room.close();
		saveGen2Player();
		debugC(3, kDebugGraphics, "servants chamber pass: scene %d is built (WP-172), so the Pyramid Interior would open, %s signed in; the mark for %d is %u",
		       room.getLeaveScene(), _playerName.c_str(), kSceneServantsChamber, _gameState.marks[kSceneServantsChamber]);
		expect(_gameState.marks[kSceneServantsChamber] == 1 && isSceneBuilt(kScenePyramidInterior), "the room's mark isn't set, or scene 16 isn't built");
	}

	// 12. Scene 18 again: entrance 223, the map and the Diary hidden, the
	// idle sequences 235 and 236.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, "the room again")) {
			expect(room.getArrivalSequence() == 223 && !room.isObjectShown(kMap) && !room.isObjectShown(kDiary) && idleList(room) == "235 236",
			       "the room again isn't entrance 223 with the map and the Diary hidden and the idle sequences 235 and 236");
			settle(room, "the room again");
			room.close();
			saveGen2Player();
		}
	}
	MmfwGameState back;
	Common::String err = readGen2Save(slot, back);
	const bool map = err.empty() && Common::find(back.set.begin(), back.set.end(), 10u) != back.set.end();
	const bool rubbing = err.empty() && Common::find(back.set.begin(), back.set.end(), 6u) != back.set.end();
	debugC(3, kDebugGraphics, "servants chamber pass: the save read back from slot %d: %s; mark %u, item 10 %s, item 6 %s, flags 1 %u, 4 %u, 35 %u, 36 %u, "
	       "37 %u, 38 %u, 78 %u", slot, err.empty() ? "read" : err.c_str(), back.marks[kSceneServantsChamber], map ? "held" : "not held",
	       rubbing ? "held" : "not held", back.flags[1], back.flags[4], back.flags[35], back.flags[36], back.flags[37], back.flags[38], back.flags[78]);
	expect(err.empty() && back.marks[kSceneServantsChamber] == 1 && map && !rubbing && back.flags[1] == 1 && back.flags[4] == 1 && back.flags[35] == 1 &&
	       back.flags[36] == 1 && back.flags[37] == 1 && back.flags[38] == 1 && back.flags[78] == 0, "the save doesn't keep the room's mark, items and flags");

	// 13. A new player with flag 78 set: the room without Daphne, entrance
	// 216 or 217, Fred alone; its idle timer with no lines; Fred's click
	// (no dialog); the Diary, 220 and film 14.
	if (!makePlayer("nodaphne")) {
		finish();
		return;
	}
	const int slot2 = _playerSlot;
	_gameState.flags[78] = 1;
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, "the room without Daphne")) {
			expect(room.getName() == kWithout && room.getAvatarCount() == 1 && room.getAvatar(0).id == 2,
			       "the room isn't the one without Daphne, with Fred alone");
			expect(room.getArrivalSequence() == 216 || room.getArrivalSequence() == 217, "the entrance isn't 216 or 217");
			settle(room, "the entrance without Daphne");
			idleUntil(room, "the idle timer without Daphne", "no lines", 60);
			const Common::String fred = clickOn(room, MmfwRoom::Region::kAvatar, 2, "Fred");
			expect(fred.contains("fidgets") && !fred.contains(" says "), "Fred, with no dialog, didn't fidget");
			settle(room, "Fred");
			expect(clickOn(room, MmfwRoom::Region::kPicture, kDiary, "the Diary without Daphne").contains("sequence 220"), "the Diary didn't play 220");
			settle(room, "the Diary without Daphne");
			filmIs(14, "the Diary without Daphne", nullptr);
			expect(_gameState.flags[4] == 1 && room.isDiaryShown(), "220 didn't give the Diary");
			room.close();
			saveGen2Player();
		}
	}
	err = readGen2Save(slot2, back);
	debugC(3, kDebugGraphics, "servants chamber pass: the save read back from slot %d: %s; mark %u, flags 4 %u, 78 %u", slot2,
	       err.empty() ? "read" : err.c_str(), back.marks[kSceneServantsChamber], back.flags[4], back.flags[78]);
	expect(err.empty() && back.marks[kSceneServantsChamber] == 1 && back.flags[4] == 1 && back.flags[78] == 1, "the second save doesn't keep flags 4 and 78");
	finish();
}

void TerraglyphEngine::runTownCheck() {
	// The Town with no window (WP-168), after WP-167's pass, on a clock of its
	// own, 10 ms a tick. A new player at Spooktacular walks from the Game
	// Center's exit to 21: the first arrival 332 and film 9, the music; each
	// of the gang; the Pharaoh with the draw at the chance or above, four
	// times; the chance at each level; the Pharaoh with the draw under it:
	// 527, the ghost shown and at label 20 (op 6), the gang at 244,
	// GStownCenter, then the Game Center from 21. The Game Center's exit to
	// 21 again: one of 334 to 338, and an idle tick that draws a sequence
	// (after the ghost, which leaves the room); the exit to 12, 345 the first
	// time, and the Game Center's entrance from 21; the exits to 22, 24 and
	// 19, each from the Town after 12, then the main menu (D2). The draw is
	// forced by MmfwRoom::forceNextDraw(), one draw at a time, logged. The
	// save is read back and every player made is deleted; the save folder
	// must start empty.
	const int32 kSeed = 168;
	const int32 kGhost = 34, kGhostLabel = 20, kScaredLabel = 244;
	const uint kPharaoh = 0;
	const uint32 kLevel = 2; // Spooktacular, as Jeff's launch
	const char *const kTown = "theTownCommonInfo";
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "town pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "town pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "town pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "town pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "town pass: closed, %u clicks, %u failed", clicks, failed);
	};

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	// What the room has done since the last call, logged.
	bool mouthsRight = true;
	Common::Array<MmfwRoom::ShownFilm> films;
	Common::Array<Common::String> ticks, steps;
	const auto drain = [&](MmfwRoom &room, const char *what) {
		for (const Common::String &s : room.takeStarted())
			debugC(3, kDebugGraphics, "town pass: %s: sequence %s started at %u ms", what, s.c_str(), now);
		for (const Common::String &l : room.getSequence().takeLog()) {
			steps.push_back(l);
			debugC(3, kDebugGraphics, "town pass: %s: %s", what, l.c_str());
		}
		for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
			const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
			mouthsRight = mouthsRight && same;
			debugC(3, kDebugGraphics, "town pass: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
		}
		for (const Common::String &t : room.takeIdleTicks()) {
			ticks.push_back(t);
			debugC(3, kDebugGraphics, "town pass: %s: %s at %u ms, screen md5 %s", what, t.c_str(), now, screen(room).c_str());
		}
		for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
			films.push_back(f);
			debugC(3, kDebugGraphics, "town pass: %s: %s", what, describeFilm(f).c_str());
		}
	};
	// Run the clock until the room is quiet, or leaves, or its sequence
	// reaches step @p stop (0: none): each wait with the screen's MD5.
	const auto run = [&](MmfwRoom &room, const char *what, uint stop) {
		// The Game Center's first arrival, its films and animations, is the
		// longest: about 3 minutes.
		const uint32 kLimit = now + 600 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		drain(room, what);
		while ((!room.isQuiet() || room.isToolbarMoving()) && room.getMode() != MmfwRoom::kModeLeave && now < kLimit &&
		       !(stop && room.getSequence().isRunning() && room.getSequence().getStep() >= stop)) {
			now += 10;
			room.update(now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait))
				debugC(3, kDebugGraphics, "town pass: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, screen(room).c_str());
			lastStep = s.getStep();
			lastWait = wait;
			drain(room, what);
		}
	};
	const auto settle = [&](MmfwRoom &room, const char *what) {
		run(room, what, 0);
		debugC(3, kDebugGraphics, "town pass: %s: %s at %u ms; music %s; screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       room.isQuiet() ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, room.isMusicOn() ? "on" : "off", screen(room).c_str());
		expect(room.isQuiet() || room.getMode() == MmfwRoom::kModeLeave, Common::String(what) + ": the room didn't come to rest");
	};
	// The room of @p scene after @p previous, silent: the Game Center (12)
	// or the Town (21).
	const auto open = [&](MmfwRoom &room, int scene, int previous, const char *what) {
		room.setSilent(true);
		Common::String why, summary;
		const int object = scene == kSceneGameCenter ? findGameCenterRoom() : findGenericRoom(scene, why);
		if (scene != kSceneGameCenter)
			debugC(3, kDebugGraphics, "town pass: %s: scene %d, %s", what, scene, why.c_str());
		if (object < 0)
			warning("%s: scene %d can't be built: %s; back to the main menu", getGameId().c_str(), scene, why.c_str());
		if (object < 0 || !room.load(*_scripts, object, scene, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		_scene = scene;
		_previousScene = previous;
		films.clear();
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(kSeed);
		debugC(3, kDebugGraphics, "town pass: %s at %u ms: %s; after scene %d, %s; music %s; screen md5 %s", what, now, summary.c_str(), previous,
		       chose.c_str(), room.isMusicOn() ? "on" : "off", screen(room).c_str());
		return true;
	};
	// The region of @p kind whose avatar ID, clickable index or exit scene is @p which.
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, const char *what) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			const MmfwRoom::Region &r = regions[k];
			if (r.kind != kind)
				continue;
			const int32 target = kind == MmfwRoom::Region::kAvatar ? room.getAvatar(r.index).id : kind == MmfwRoom::Region::kClickable ? r.index :
			                     room.getRegionTarget(r);
			Common::Point p;
			if (target != which || !room.findPoint(k, p))
				continue;
			clicks++;
			const uint32 cursor = room.getCursorAt(p);
			const Common::String did = room.click(p, now);
			debugC(3, kDebugGraphics, "town pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what, p.x, p.y, cursor, now, did.c_str());
			return did;
		}
		expect(false, Common::String(what) + ": no region to click");
		return Common::String();
	};
	// One film, Mummy.MMF @p member, played to its end.
	const auto filmIs = [&](uint32 member, const char *what) {
		const bool one = films.size() == 1 && films[0].name.hasPrefix(Common::String::format("Mummy.MMF %u ", member)) && filmRight(films[0]);
		expect(one, Common::String::format("%s: Mummy.MMF %u didn't play to its end, alone", what, member));
		films.clear();
	};
	// The Town's exit to @p scene, from a room just opened: @p sequence, the
	// first time (@p flag), then the leave state.
	const auto leave = [&](MmfwRoom &room, int scene, int32 sequence, uint flag, const char *what) {
		const Common::String out = clickOn(room, MmfwRoom::Region::kExit, scene, what);
		expect(out.contains(Common::String::format("sequence %d", sequence)), Common::String::format("%s didn't play %d", what, sequence));
		settle(room, what);
		expect(room.getLeaveScene() == scene && _gameState.flags[flag] == 1, Common::String::format("%s didn't leave for %d with flag %u", what, scene, flag));
		room.close();
		saveGen2Player();
	};

	// 1. A new player: Sign In's Play opens scene 3, and Spooktacular opens
	// scene 12.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	MmfwLevelScene levelScene;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "townie"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		const SignInPlay r = playSignIn(signIn, players, false);
		if (r.next >= 0)
			changeScene(r.next);
		made = r.created && _scene == kSceneLevel && levelScene.load(*_scripts, *this, sum);
	}
	if (made) {
		made = chooseLevel(levelScene, kLevel).fault.empty();
		changeScene(MmfwLevelScene::kNextScene);
	}
	debugC(3, kDebugGraphics, "town pass: %s clicks Spooktacular: scene %d, previous %d, slot %d, level %u", _playerName.c_str(), _scene, _previousScene,
	       _playerSlot, _gameState.slots[MmfwMystery::kSlotLevel]);
	expect(made && _scene == kSceneGameCenter && _playerSlot >= 0, "a new player's level click didn't open scene 12");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;

	// 2. The Game Center, its first arrival; its exit to 21: 65 the first
	// time (flag 7), and the room leaves for 21, which is built.
	{
		MmfwRoom center(*this, _gameState);
		if (!open(center, kSceneGameCenter, kSceneLevel, "the Game Center")) {
			finish();
			return;
		}
		settle(center, "the Game Center's arrival");
		const Common::String to21 = clickOn(center, MmfwRoom::Region::kExit, kSceneTown, "the Game Center's exit to 21");
		expect(to21.contains("sequence 65"), "the Game Center's first exit to 21 isn't 65");
		settle(center, "the Game Center's exit to 21");
		expect(center.getLeaveScene() == kSceneTown && isSceneBuilt(kSceneTown), "the Game Center didn't leave for scene 21, built");
		center.close();
		saveGen2Player();
		debugC(3, kDebugGraphics, "town pass: the Game Center leaves for scene %d, %s", center.getLeaveScene(),
		       isSceneBuilt(center.getLeaveScene()) ? "built: it opens" : "not built");
	}

	// 3. The Town after 12: the first arrival, 332 (tag 6), film 9, the music.
	{
		MmfwRoom room(*this, _gameState);
		if (!open(room, kSceneTown, kSceneGameCenter, "the Town")) {
			finish();
			return;
		}
		expect(room.getName() == kTown && room.getAvatarCount() == 5 && room.getMusic().value == 1139 && room.isMusicOn(),
		       "the room isn't the Town, with five avatars and Mummy.MMA 1139");
		expect(room.wasFirstArrival() && room.getArrivalSequence() == 332, "the first arrival isn't 332");
		settle(room, "the first arrival");
		filmIs(9, "the first arrival");
		expect(room.isMusicOn(), "the music isn't on after the first arrival");
		expect(mouthsRight, "the first arrival's lines didn't show the rule's mouths");

		// 4. Each of the gang: its answer.
		static const struct {
			int32 id;
			const char *name;
		} kGang[] = { { 1, "Scooby" }, { 2, "Fred" }, { 3, "Daphne" }, { 4, "Shaggy" }, { 5, "Velma" } };
		for (uint g = 0; g < ARRAYSIZE(kGang); g++) {
			const Common::String answer = clickOn(room, MmfwRoom::Region::kAvatar, kGang[g].id, kGang[g].name);
			expect((answer.contains(" says ") || answer.contains("fidgets")) && !answer.contains("sequence"), Common::String(kGang[g].name) + " didn't answer");
			settle(room, kGang[g].name);
		}

		// 5. The Pharaoh, the draw at the chance or above: labels 2, 3, 4, 2.
		const int32 chance = room.getChance();
		static const int16 kLabels[] = { 2, 3, 4, 2 };
		for (uint n = 0; n < ARRAYSIZE(kLabels); n++) {
			const int32 forced = chance + (int32)n * 20 > 100 ? 100 : chance + (int32)n * 20;
			debugC(3, kDebugGraphics, "town pass: the next draw forced to %d, the chance %d or above", forced, chance);
			room.forceNextDraw(forced);
			const Common::String did = clickOn(room, MmfwRoom::Region::kClickable, kPharaoh, "the Pharaoh");
			expect(did.hasSuffix(Common::String::format("; label %d", kLabels[n])), Common::String::format("the Pharaoh didn't play label %d", kLabels[n]));
			settle(room, "the Pharaoh");
		}

		// 6. The chance at each level: 5, 10 and 20.
		const uint32 level = _gameState.slots[MmfwMystery::kSlotLevel];
		static const int32 kChances[] = { 5, 10, 20 };
		for (uint32 l = 0; l < 3; l++) {
			_gameState.slots[MmfwMystery::kSlotLevel] = l;
			debugC(3, kDebugGraphics, "town pass: level %u (slot 3): the chance is %d", l, room.getChance());
			expect(room.getChance() == kChances[l], Common::String::format("the chance at level %u isn't %d", l, kChances[l]));
		}
		_gameState.slots[MmfwMystery::kSlotLevel] = level;

		// 7. The Pharaoh, the draw under the chance: 527. Op 6 sends the ghost,
		// shown by op 13, to label 20; then the gang to 244, GStownCenter, and
		// op 9 leaves for 12.
		debugC(3, kDebugGraphics, "town pass: the next draw forced to %d, under the chance %d", chance - 1, chance);
		room.forceNextDraw(chance - 1);
		const Common::String ghost = clickOn(room, MmfwRoom::Region::kClickable, kPharaoh, "the Pharaoh, the ghost");
		expect(ghost.contains("tag 7: sequence 0") && room.getSequence().getName() == "theTownCenterSequenceGhostScared",
		       "the Pharaoh under the chance didn't play 527");
		// A label shows once its frame runs: one tick.
		now += 10;
		room.update(now);
		drain(room, "the ghost");
		debugC(3, kDebugGraphics, "town pass: the ghost: animation %d %s, label %d; screen md5 %s", kGhost, room.isObjectShown(kGhost) ? "shown" : "hidden",
		       room.getAnimationLabel(kGhost), screen(room).c_str());
		expect(room.isObjectShown(kGhost) && room.getAnimationLabel(kGhost) == kGhostLabel, "the ghost isn't shown at label 20");
		// Up to the second wait (step 15, 1,300 ms), the gang's op 2s run.
		run(room, "the ghost", 16);
		now += 10;
		room.update(now);
		drain(room, "the ghost");
		Common::String labels;
		bool allScared = room.getAvatarCount() == 5;
		for (uint a = 0; a < room.getAvatarCount(); a++) {
			const int16 l = room.getAvatar(a).player->getLabel();
			labels += Common::String::format("%s%s %d", a ? ", " : "", room.getAvatar(a).name.c_str(), l);
			allScared = allScared && l == kScaredLabel;
		}
		debugC(3, kDebugGraphics, "town pass: the ghost at step %u: the gang's labels %s; screen md5 %s", room.getSequence().getStep(), labels.c_str(),
		       screen(room).c_str());
		expect(allScared, "the gang aren't at label 244");
		settle(room, "the ghost");
		bool animation = false;
		for (const Common::String &l : steps)
			animation = animation || l.contains("op 5, animation 503 GStownCenter");
		expect(animation, "527 didn't play GStownCenter");
		expect(room.getLeaveScene() == kSceneGameCenter && room.isMusicOn(), "527 didn't leave for scene 12 with the music on");
		room.close();
		saveGen2Player();
		steps.clear();
	}

	// 8. The Game Center after 21; its exit to 21 again; the Town after 12:
	// one of 334 to 338; an idle tick that draws a sequence.
	{
		MmfwRoom center(*this, _gameState);
		if (open(center, kSceneGameCenter, kSceneTown, "the Game Center after the ghost")) {
			settle(center, "the Game Center's entrance from 21");
			expect(clickOn(center, MmfwRoom::Region::kExit, kSceneTown, "the Game Center's exit to 21 again").contains("sequence 6"),
			       "the Game Center's exit to 21 again played no sequence");
			settle(center, "the Game Center's exit to 21 again");
			expect(center.getLeaveScene() == kSceneTown, "the Game Center didn't leave for scene 21 again");
			center.close();
			saveGen2Player();
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kSceneTown, kSceneGameCenter, "the Town again")) {
			const int32 in = room.getArrivalSequence();
			expect(!room.wasFirstArrival() && in >= 334 && in <= 338, "the Town again isn't one of 334 to 338");
			settle(room, "the Town again");
			ticks.clear();
			const uint32 kLimit = now + 61 * 60 * 1000;
			Common::String found;
			while (found.empty() && ticks.size() < 60 && now < kLimit) {
				now += 10;
				room.update(now);
				drain(room, "the idle timer");
				for (const Common::String &t : ticks) {
					if (found.empty() && t.contains(": sequence "))
						found = t;
				}
			}
			expect(!found.empty(), "no idle tick in 60 drew a sequence");
			settle(room, "the idle timer");

			// 9. The exit to 12: 345 the first time (flag 56); the Game
			// Center's entrance from 21.
			leave(room, kSceneGameCenter, 345, 56, "the exit to 12");
		}
	}
	{
		MmfwRoom center(*this, _gameState);
		if (open(center, kSceneGameCenter, kSceneTown, "the Game Center from the Town")) {
			settle(center, "the Game Center's entrance from 21");
			center.close();
			saveGen2Player();
		}
	}

	// 10. The exits to 22, 24 and 19, each from the Town after 12: 347
	// (flag 57), 349 (flag 58), and 352 (flag 55) with film 1; each then the
	// main menu (D2), but for 24, which WP-169 builds.
	static const struct {
		int scene;
		int32 sequence;
		uint flag;
		int film;
		const char *what;
	} kExits[] = {
		{ 22, 347, 57, -1, "the exit to 22" }, { 24, 349, 58, -1, "the exit to 24" }, { 19, 352, 55, 1, "the exit to 19" }
	};
	for (uint e = 0; e < ARRAYSIZE(kExits); e++) {
		MmfwRoom room(*this, _gameState);
		if (!open(room, kSceneTown, kSceneGameCenter, "the Town for an exit"))
			continue;
		settle(room, "the Town's entrance");
		films.clear();
		leave(room, kExits[e].scene, kExits[e].sequence, kExits[e].flag, kExits[e].what);
		if (kExits[e].film >= 0)
			filmIs(kExits[e].film, kExits[e].what);
		else
			expect(films.empty(), Common::String(kExits[e].what) + " played a film");
		if (kExits[e].scene == kScenePizzeria) {
			debugC(3, kDebugGraphics, "town pass: D2: scene %d is built (WP-169), so the Pizzeria would open, %s signed in; the mark for %d is %u",
			       kExits[e].scene, _playerName.c_str(), kSceneTown, _gameState.marks[kSceneTown]);
			expect(isSceneBuilt(kExits[e].scene), Common::String::format("scene %d isn't built", kExits[e].scene));
			continue;
		}
		debugC(3, kDebugGraphics, "town pass: D2: scene %d isn't built, so the main menu would come back, %s signed in; the mark for %d is %u",
		       kExits[e].scene, _playerName.c_str(), kSceneTown, _gameState.marks[kSceneTown]);
		expect(!isSceneBuilt(kExits[e].scene), Common::String::format("scene %d is built", kExits[e].scene));
	}
	expect(mouthsRight, "a line didn't show the rule's mouths");

	// 11. The save read back.
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	debugC(3, kDebugGraphics, "town pass: the save read back from slot %d: %s; mark %u, level %u, flags 7 %u, 55 %u, 56 %u, 57 %u, 58 %u", slot,
	       err.empty() ? "read" : err.c_str(), back.marks[kSceneTown], back.slots[MmfwMystery::kSlotLevel], back.flags[7], back.flags[55], back.flags[56],
	       back.flags[57], back.flags[58]);
	expect(err.empty() && back.marks[kSceneTown] == 1 && back.slots[MmfwMystery::kSlotLevel] == kLevel && back.flags[7] == 1 && back.flags[55] == 1 &&
	       back.flags[56] == 1 && back.flags[57] == 1 && back.flags[58] == 1, "the save doesn't keep the Town's mark, the level and the exits' flags");
	finish();
}

void TerraglyphEngine::runPizzeriaCheck() {
	// The Pizzeria with no window (WP-169), after WP-168's pass, on a clock of
	// its own, 10 ms a tick. A new player at Spooktacular, taken as having
	// been to the Game Center, walks from the Town's exit to 24. Neither item
	// 0 nor 1 held: the room without the Turnbuckles, 99 and film 4; each of
	// the three; the salt and pepper; an idle line and an idle sequence; the
	// napkin, 113; the exit to 21 and the Town's entrance from 24; 24 again,
	// the napkin gone; the exit to 26, then the main menu. Flag 84 set, as the
	// Redemption Game's scarab prize leaves it: still the room without them,
	// and the scarab given. With it held: the room with the Turnbuckles, 98
	// and film 5, Bob and Edna; the exit to 25, 103 and film 6. Slot 21 at 1,
	// as the bottle game leaves it: 107, the clue, Suspects and Clues and
	// back, no second clue. Flag 85 set: the sign, and what it leaves of the
	// exit. Item 0 alone. The save is read back and every player made is
	// deleted; the save folder must start empty.
	const int32 kSeed = 169;
	const int32 kNapkin = 6, kSign = 12, kNapkinItem = 5, kScarabHalf = 0, kScarab = 1;
	const uint kFlagNapkin = 88, kFlagScarabWon = 84, kFlagMachineBroken = 85, kSlotBottleGame = 21;
	const int kSceneBottleGame = 25, kSceneRedemptionGame = 26;
	const uint32 kLevel = 2; // Spooktacular, as Jeff's launch
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "pizzeria pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "pizzeria pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "pizzeria pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "pizzeria pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "pizzeria pass: closed, %u clicks, %u failed", clicks, failed);
	};

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	const auto holds = [&](int32 item) { return Common::find(_gameState.set.begin(), _gameState.set.end(), (uint32)item) != _gameState.set.end(); };
	const auto items = [&]() {
		Common::String s;
		for (uint32 i : _gameState.set)
			s += Common::String::format("%s%u", s.empty() ? "" : ", ", i);
		return s.empty() ? Common::String("none") : s;
	};
	const auto cluesIn = [&]() {
		uint n = 0;
		for (uint f = MmfwMystery::kFlagFirstClue; f <= MmfwMystery::kFlagFinalClue; f++)
			n += _gameState.flags[f] ? 1 : 0;
		return n;
	};
	// What the room has done since the last call, logged.
	bool mouthsRight = true;
	Common::Array<MmfwRoom::ShownFilm> films;
	Common::Array<Common::String> ticks;
	const auto drain = [&](MmfwRoom &room, const char *what) {
		for (const Common::String &s : room.takeStarted())
			debugC(3, kDebugGraphics, "pizzeria pass: %s: sequence %s started at %u ms", what, s.c_str(), now);
		for (const Common::String &l : room.getSequence().takeLog())
			debugC(3, kDebugGraphics, "pizzeria pass: %s: %s", what, l.c_str());
		for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
			const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
			mouthsRight = mouthsRight && same;
			debugC(3, kDebugGraphics, "pizzeria pass: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
		}
		for (const Common::String &t : room.takeIdleTicks()) {
			ticks.push_back(t);
			debugC(3, kDebugGraphics, "pizzeria pass: %s: %s at %u ms, screen md5 %s", what, t.c_str(), now, screen(room).c_str());
		}
		for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
			films.push_back(f);
			debugC(3, kDebugGraphics, "pizzeria pass: %s: %s", what, describeFilm(f).c_str());
		}
	};
	// Run the clock until the room is quiet, or leaves: each wait with the
	// screen's MD5.
	const auto settle = [&](MmfwRoom &room, const char *what) {
		const uint32 kLimit = now + 120 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		drain(room, what);
		while ((!room.isQuiet() || room.isToolbarMoving()) && room.getMode() != MmfwRoom::kModeLeave && now < kLimit) {
			now += 10;
			room.update(now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait))
				debugC(3, kDebugGraphics, "pizzeria pass: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, screen(room).c_str());
			lastStep = s.getStep();
			lastWait = wait;
			drain(room, what);
		}
		debugC(3, kDebugGraphics, "pizzeria pass: %s: %s at %u ms; music %s; screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       room.isQuiet() ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, room.isMusicOn() ? "on" : "off", screen(room).c_str());
		expect(room.isQuiet() || room.getMode() == MmfwRoom::kModeLeave, Common::String(what) + ": the room didn't come to rest");
	};
	// The room of @p scene, 21 or 24, after @p previous, silent.
	const auto open = [&](MmfwRoom &room, int scene, int previous, const char *what) {
		room.setSilent(true);
		Common::String why, summary;
		const int object = findGenericRoom(scene, why);
		debugC(3, kDebugGraphics, "pizzeria pass: %s: scene %d, %s", what, scene, why.c_str());
		if (object < 0 || !room.load(*_scripts, object, scene, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		_scene = scene;
		_previousScene = previous;
		films.clear();
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(kSeed);
		debugC(3, kDebugGraphics, "pizzeria pass: %s at %u ms: %s; after scene %d, %s; music %s; items %s; screen md5 %s", what, now, summary.c_str(),
		       previous, chose.c_str(), room.isMusicOn() ? "on" : "off", items().c_str(), screen(room).c_str());
		return true;
	};
	// Which of the two rooms it is: its gang and its music.
	const auto roomIs = [&](const MmfwRoom &room, bool with, const char *what) {
		expect(room.getName() == (with ? "thePizzeriaWithTurnbucklesCommonInfo" : "thePizzeriaWithoutTurnbucklesCommonInfo") &&
		       room.getAvatarCount() == (with ? 5U : 3U) && room.getMusic().value == 1151 && room.isMusicOn(),
		       Common::String::format("%s: the room isn't the one %s the Turnbuckles, with %u avatars and Mummy.MMA 1151", what, with ? "with" : "without",
		                              with ? 5 : 3));
	};
	// A point of the region of @p kind whose avatar ID, clickable index,
	// picture ID or exit scene is @p which.
	const auto pointOf = [&](const MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, Common::Point &p) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			const MmfwRoom::Region &r = regions[k];
			if (r.kind != kind)
				continue;
			const int32 target = kind == MmfwRoom::Region::kAvatar ? room.getAvatar(r.index).id : kind == MmfwRoom::Region::kClickable ? r.index :
			                     room.getRegionTarget(r);
			if (target == which && room.findPoint(k, p))
				return true;
		}
		return false;
	};
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, const char *what) {
		Common::Point p;
		if (!pointOf(room, kind, which, p)) {
			expect(false, Common::String(what) + ": no region to click");
			return Common::String();
		}
		clicks++;
		const uint32 cursor = room.getCursorAt(p);
		const Common::String did = room.click(p, now);
		debugC(3, kDebugGraphics, "pizzeria pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what, p.x, p.y, cursor, now, did.c_str());
		return did;
	};
	// One film, Mummy.MMF @p member, played to its end; -1 for none.
	const auto filmIs = [&](int member, const char *what) {
		if (member < 0)
			expect(films.empty(), Common::String(what) + " played a film");
		else
			expect(films.size() == 1 && films[0].name.hasPrefix(Common::String::format("Mummy.MMF %d ", member)) && filmRight(films[0]),
			       Common::String::format("%s: Mummy.MMF %d didn't play to its end, alone", what, member));
		films.clear();
	};
	// The exit to @p scene: one of @p first to @p last, then the leave state.
	const auto leave = [&](MmfwRoom &room, int scene, int32 first, int32 last, const char *what) {
		films.clear();
		const Common::String out = clickOn(room, MmfwRoom::Region::kExit, scene, what);
		bool found = false;
		for (int32 s = first; s <= last; s++)
			found = found || out.contains(Common::String::format("sequence %d", s));
		expect(found, Common::String::format("%s didn't play one of %d to %d", what, first, last));
		settle(room, what);
		expect(room.getLeaveScene() == scene, Common::String::format("%s didn't leave for %d", what, scene));
		room.close();
		saveGen2Player();
	};
	// An exit whose scene isn't built.
	const auto toMenu = [&](int scene) {
		debugC(3, kDebugGraphics, "pizzeria pass: scene %d isn't built, so the main menu would come back, %s signed in; the mark for %d is %u", scene,
		       _playerName.c_str(), kScenePizzeria, _gameState.marks[kScenePizzeria]);
		expect(!isSceneBuilt(scene) && _playerSlot >= 0 && !_playerName.empty(), Common::String::format("scene %d is built, or nobody is signed in", scene));
	};
	// The idle timer, run until a tick's text has @p want.
	const auto idleUntil = [&](MmfwRoom &room, const char *what, const char *want) {
		ticks.clear();
		const uint32 kLimit = now + 61 * 60 * 1000;
		bool found = false;
		while (!found && ticks.size() < 60 && now < kLimit) {
			now += 10;
			room.update(now);
			drain(room, what);
			for (const Common::String &t : ticks)
				found = found || t.contains(want);
		}
		expect(found, Common::String::format("%s: no idle tick in 60 has \"%s\"", what, want));
		settle(room, what);
	};

	// 1. A new player: Sign In's Play opens scene 3, and Spooktacular opens
	// scene 12, whose arrival WP-168's pass plays; here its mark is set.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	MmfwLevelScene levelScene;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "pizza"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		const SignInPlay r = playSignIn(signIn, players, false);
		if (r.next >= 0)
			changeScene(r.next);
		made = r.created && _scene == kSceneLevel && levelScene.load(*_scripts, *this, sum);
	}
	if (made) {
		made = chooseLevel(levelScene, kLevel).fault.empty();
		changeScene(MmfwLevelScene::kNextScene);
	}
	debugC(3, kDebugGraphics, "pizzeria pass: %s clicks Spooktacular: scene %d, previous %d, slot %d, level %u", _playerName.c_str(), _scene,
	       _previousScene, _playerSlot, _gameState.slots[MmfwMystery::kSlotLevel]);
	expect(made && _scene == kSceneGameCenter && _playerSlot >= 0, "a new player's level click didn't open scene 12");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	_gameState.marks[kSceneGameCenter] = 1;

	// 2. The Town, its first arrival; its exit to 24: 349 the first time.
	{
		MmfwRoom town(*this, _gameState);
		if (!open(town, kSceneTown, kSceneGameCenter, "the Town")) {
			finish();
			return;
		}
		settle(town, "the Town's arrival");
		leave(town, kScenePizzeria, 349, 349, "the Town's exit to 24");
		expect(isSceneBuilt(kScenePizzeria), "scene 24 isn't built");
	}

	// 3. 24 after 21, neither item held: the room without the Turnbuckles, 99
	// (flag 18) with film 4, the music; the napkin shown, the sign hidden.
	{
		MmfwRoom room(*this, _gameState);
		if (!open(room, kScenePizzeria, kSceneTown, "the Pizzeria")) {
			finish();
			return;
		}
		roomIs(room, false, "the Pizzeria");
		expect(room.getArrivalSequence() == 99 && _gameState.flags[18] == 1, "the first entrance isn't 99, with flag 18");
		settle(room, "the first entrance");
		filmIs(4, "the first entrance");
		expect(room.isMusicOn(), "the music isn't on after the first entrance");
		debugC(3, kDebugGraphics, "pizzeria pass: the napkin %s, the sign %s", room.isObjectShown(kNapkin) ? "shown" : "hidden",
		       room.isObjectShown(kSign) ? "shown" : "hidden");
		expect(room.isObjectShown(kNapkin) && !room.isObjectShown(kSign), "the napkin isn't shown, or the sign is");

		// 4. Each of the three: their answer.
		static const struct {
			int32 id;
			const char *name;
		} kGang[] = { { 1, "Scooby" }, { 4, "Shaggy" }, { 5, "Velma" } };
		for (uint g = 0; g < ARRAYSIZE(kGang); g++) {
			const Common::String answer = clickOn(room, MmfwRoom::Region::kAvatar, kGang[g].id, kGang[g].name);
			expect((answer.contains(" says ") || answer.contains("fidgets")) && !answer.contains("sequence"), Common::String(kGang[g].name) + " didn't answer");
			settle(room, kGang[g].name);
		}

		// 5. The salt and pepper: labels 2, 3, 2.
		static const int16 kLabels[] = { 2, 3, 2 };
		for (uint n = 0; n < ARRAYSIZE(kLabels); n++) {
			const Common::String did = clickOn(room, MmfwRoom::Region::kClickable, 0, "the salt and pepper");
			expect(did.hasSuffix(Common::String::format("; label %d", kLabels[n])), Common::String::format("the salt and pepper didn't play label %d", kLabels[n]));
			settle(room, "the salt and pepper");
		}

		// 6. The idle timer: a line, then a sequence.
		idleUntil(room, "the idle timer, a line", " says ");
		idleUntil(room, "the idle timer, a sequence", ": sequence ");

		// 7. The napkin: 113 gives item 5, which the toolbar shows, hides
		// picture 6 and sets flag 88.
		expect(clickOn(room, MmfwRoom::Region::kPicture, kNapkin, "the napkin").contains("sequence 113"), "the napkin didn't play 113");
		settle(room, "the napkin");
		bool inSlot = false;
		for (uint k = 0; k < 4; k++)
			inSlot = inSlot || room.getSlotItem(k) == kNapkinItem;
		debugC(3, kDebugGraphics, "pizzeria pass: the napkin %s; items %s; the toolbar %s, item %d %s; flag %u is %u",
		       room.isObjectShown(kNapkin) ? "shown" : "hidden", items().c_str(), room.isToolbarOpen() ? "open" : "shut", kNapkinItem,
		       inSlot ? "in a slot" : "in no slot", kFlagNapkin, _gameState.flags[kFlagNapkin]);
		expect(holds(kNapkinItem) && inSlot && room.isToolbarOpen() && !room.isObjectShown(kNapkin) && _gameState.flags[kFlagNapkin] == 1,
		       "the napkin isn't in the toolbar and gone from the table, with flag 88");
		Common::Point p;
		expect(!pointOf(room, MmfwRoom::Region::kPicture, kNapkin, p), "the napkin can still be clicked");

		// 8. The exit to 21: 108 or 109; the Town's entrance from 24, 342.
		leave(room, kSceneTown, 108, 109, "the exit to 21");
	}
	{
		MmfwRoom town(*this, _gameState);
		if (open(town, kSceneTown, kScenePizzeria, "the Town after 24")) {
			expect(town.getArrivalSequence() == 342, "the Town's entrance from 24 isn't 342");
			settle(town, "the Town's entrance from 24");
			leave(town, kScenePizzeria, 350, 351, "the Town's exit to 24 again");
		}
	}

	// 9. 24 again: 100 or 101, and the napkin still gone; the exit to 26: one
	// of 110 to 112, then the main menu.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePizzeria, kSceneTown, "the Pizzeria again")) {
			roomIs(room, false, "the Pizzeria again");
			expect(room.getArrivalSequence() == 100 || room.getArrivalSequence() == 101, "the Pizzeria again isn't 100 or 101");
			settle(room, "the Pizzeria again");
			filmIs(-1, "the Pizzeria again");
			expect(!room.isObjectShown(kNapkin) && _gameState.set.size() == 1, "the napkin is back, or was given twice");
			leave(room, kSceneRedemptionGame, 110, 112, "the exit to 26");
			toMenu(kSceneRedemptionGame);
		}
	}

	// 10. Flag 84 set, as the Redemption Game's scarab prize leaves it (its
	// state GetPrize, 0x457CC0), then 24 from 26: the room is picked first,
	// so it is still the one without them; 116 gives the scarab and clears
	// the flag.
	_gameState.flags[kFlagScarabWon] = 1;
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePizzeria, kSceneRedemptionGame, "the Pizzeria with the scarab won")) {
			roomIs(room, false, "the Pizzeria with the scarab won");
			expect(room.getArrivalSequence() == -1, "an entrance from 26 was played");
			settle(room, "the scarab won");
			debugC(3, kDebugGraphics, "pizzeria pass: the scarab won: items %s; flag %u is %u", items().c_str(), kFlagScarabWon,
			       _gameState.flags[kFlagScarabWon]);
			expect(holds(kScarab) && _gameState.flags[kFlagScarabWon] == 0, "the scarab isn't given, or flag 84 isn't cleared");
			leave(room, kSceneTown, 108, 109, "the exit to 21 with the scarab");
		}
	}

	// 11. 24 with the scarab held: the room with the Turnbuckles, 98 (flag 19)
	// with film 5; Bob and Edna each a line. The exit to 25: 103 (flag 20)
	// with film 6, then the main menu.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePizzeria, kSceneTown, "the Pizzeria with the Turnbuckles")) {
			roomIs(room, true, "the Pizzeria with the Turnbuckles");
			expect(room.getArrivalSequence() == 98 && _gameState.flags[19] == 1, "the first entrance with them isn't 98, with flag 19");
			settle(room, "the first entrance with them");
			filmIs(5, "the first entrance with them");
			static const struct {
				int32 id;
				const char *name;
			} kTurnbuckles[] = { { 10, "Bob" }, { 11, "Edna" } };
			for (uint g = 0; g < ARRAYSIZE(kTurnbuckles); g++) {
				const Common::String answer = clickOn(room, MmfwRoom::Region::kAvatar, kTurnbuckles[g].id, kTurnbuckles[g].name);
				expect(answer.contains(" says ") && !answer.contains("sequence"), Common::String(kTurnbuckles[g].name) + " didn't say a line");
				settle(room, kTurnbuckles[g].name);
			}
			leave(room, kSceneBottleGame, 103, 103, "the exit to 25");
			filmIs(6, "the exit to 25");
			expect(_gameState.flags[20] == 1, "the exit to 25 didn't set flag 20");
			toMenu(kSceneBottleGame);
		}
	}

	// 12. Slot 21 at 1, as the bottle game leaves it (its state SequenceDone,
	// 0x454ED0), then 24 from 25: 107, the next clue and scene 10; its vase
	// goes back to 24, with no second clue.
	_gameState.slots[kSlotBottleGame] = 1;
	const uint cluesBefore = cluesIn();
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePizzeria, kSceneBottleGame, "the Pizzeria after the bottle game")) {
			roomIs(room, true, "the Pizzeria after the bottle game");
			expect(room.getArrivalSequence() == 107, "the bottle game won didn't play 107");
			settle(room, "the bottle game won");
			debugC(3, kDebugGraphics, "pizzeria pass: the bottle game won: slot %u is %u; %u clues before, %u now; flag 77 is %u", kSlotBottleGame,
			       _gameState.slots[kSlotBottleGame], cluesBefore, cluesIn(), _gameState.flags[77]);
			expect(_gameState.slots[kSlotBottleGame] == 2 && cluesIn() == cluesBefore + 1 && _gameState.flags[77] == 1 &&
			       room.getLeaveScene() == kSceneSuspects, "107 didn't give one clue and leave for scene 10");
			room.close();
			saveGen2Player();
		}
	}
	{
		typedef MmfwSuspectsScene::Action Action;
		MmfwSuspectsScene suspects;
		Common::String summary;
		int to = -1;
		if (suspects.load(*_scripts, *this, _gameState, kScenePizzeria, summary)) {
			Action a = suspects.start(now);
			debugC(3, kDebugGraphics, "pizzeria pass: Suspects and Clues after scene %d: %s; %s", kScenePizzeria, summary.c_str(), a.what.c_str());
			// Each thing it says ends at the next tick; WP-160's pass times them.
			for (uint n = 0; n < 10; n++) {
				now += 10;
				a = suspects.update(now, false);
				if (!a.what.empty())
					debugC(3, kDebugGraphics, "pizzeria pass: Suspects and Clues: %s", a.what.c_str());
			}
			const int vase = suspects.findButton(0);
			Common::Point p;
			if (vase >= 0 && suspects.findPoint(vase, p)) {
				clicks++;
				suspects.mouseMove(p, false);
				suspects.mouseDown(p);
				const int clicked = suspects.mouseUp(p).clicked;
				if (clicked >= 0)
					a = suspects.click(clicked, now);
				to = a.kind == Action::kLeave ? a.scene : -1;
				debugC(3, kDebugGraphics, "pizzeria pass: click %u, the vase, at (%d, %d): %s", clicks, p.x, p.y, a.what.c_str());
			}
		}
		expect(to == kScenePizzeria, "Suspects and Clues doesn't go back to scene 24");
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePizzeria, kSceneSuspects, "the Pizzeria after Suspects and Clues")) {
			roomIs(room, true, "the Pizzeria after Suspects and Clues");
			settle(room, "the Pizzeria after Suspects and Clues");
			expect(room.getArrivalSequence() == -1 && cluesIn() == cluesBefore + 1, "a second clue was given, or an entrance was played");
			room.close();
			saveGen2Player();
		}
	}

	// 13. Flag 85 set, as the Redemption Game's last prize leaves it (its
	// state BreakDown, 0x457E70), then 24: the sign is shown over the exit to
	// 26, and a click on it takes no exit. What it leaves bare of the exit is
	// logged.
	_gameState.flags[kFlagMachineBroken] = 1;
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePizzeria, kSceneSuspects, "the Pizzeria with the sign")) {
			settle(room, "the Pizzeria with the sign");
			expect(room.isObjectShown(kSign), "the sign isn't shown with flag 85 set");
			const Common::String did = clickOn(room, MmfwRoom::Region::kPicture, kSign, "the sign");
			settle(room, "the sign");
			expect(did.contains("nothing") && room.getLeaveScene() < 0, "the sign's click did something");
			Common::Point bare;
			const bool found = pointOf(room, MmfwRoom::Region::kExit, kSceneRedemptionGame, bare);
			debugC(3, kDebugGraphics, "pizzeria pass: the exit to 26 under the sign: %s",
			       found ? Common::String::format("still there at (%d, %d)", bare.x, bare.y).c_str() : "no point left");
			room.close();
			saveGen2Player();
		}
	}

	// 14. Item 0, the scarab's left half, alone: the room with the Turnbuckles.
	_gameState.set.clear();
	_gameState.set.push_back((uint32)kScarabHalf);
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePizzeria, kSceneTown, "the Pizzeria with item 0")) {
			roomIs(room, true, "the Pizzeria with item 0");
			settle(room, "the Pizzeria with item 0");
			room.close();
			saveGen2Player();
		}
	}
	expect(mouthsRight, "a line didn't show the rule's mouths");

	// 15. The save read back.
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	const auto flag = [&back](uint f) { return (uint)back.flags[f]; };
	debugC(3, kDebugGraphics,
	       "pizzeria pass: the save read back from slot %d: %s; mark %u, level %u, %u item, slot 21 %u, flags 18 %u, 19 %u, 20 %u, 77 %u, 84 %u, 85 %u, 88 %u",
	       slot, err.empty() ? "read" : err.c_str(), back.marks[kScenePizzeria], back.slots[MmfwMystery::kSlotLevel], back.set.size(),
	       back.slots[kSlotBottleGame], flag(18), flag(19), flag(20), flag(77), flag(kFlagScarabWon), flag(kFlagMachineBroken), flag(kFlagNapkin));
	expect(err.empty() && back.marks[kScenePizzeria] == 1 && back.slots[MmfwMystery::kSlotLevel] == kLevel && back.set.size() == 1 &&
	       back.set[0] == (uint32)kScarabHalf && back.slots[kSlotBottleGame] == 2 && flag(18) == 1 && flag(19) == 1 && flag(20) == 1 && flag(77) == 1 &&
	       flag(kFlagScarabWon) == 0 && flag(kFlagMachineBroken) == 1 && flag(kFlagNapkin) == 1, "the save doesn't keep the Pizzeria's mark, items and flags");
	finish();
}

void TerraglyphEngine::runPyramidCenterCheck() {
	// The Pyramid Center and the Souvenir shop with no window (WP-170), after
	// WP-169's pass, on a clock of its own, 10 ms a tick. A new player at
	// Spooktacular, taken as having been to the Game Center, gives Scooby the
	// snack there and takes the exit to 14: 72, then 117. The gang, the sand,
	// an idle line and an idle sequence. The shop with Joseph: 308 and film 17
	// of Mummy_01.MMF, flag 76, which Suspects and Clues shows; back with no
	// second film; the six of them, the three clickables, the counter, the
	// first timeout's line. Out and in again. The flashlight with an item in
	// hand, a wrong item's line; then 317, film 18, and the shop from itself,
	// without Joseph, 307 giving item 4 once. Out, in and out; the Game
	// Center's entrance from 14; the exit to 15. The save
	// is read back and every player made is deleted; the save folder must
	// start empty.
	const int32 kSeed = 170;
	const int32 kFlashlight = 4, kCounter = 10, kJoseph = 9, kNapkinItem = 5, kFlashlightItem = 4;
	const uint kFlagGone = 86, kFlagGive = 40, kFlagJoseph = 76;
	const uint32 kLevel = 2; // Spooktacular, as Jeff's launch
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "pyramid center pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "pyramid center pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "pyramid center pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "pyramid center pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "pyramid center pass: closed, %u clicks, %u failed", clicks, failed);
	};

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	const auto holds = [&](int32 item) { return Common::find(_gameState.set.begin(), _gameState.set.end(), (uint32)item) != _gameState.set.end(); };
	const auto items = [&]() {
		Common::String s;
		for (uint32 i : _gameState.set)
			s += Common::String::format("%s%u", s.empty() ? "" : ", ", i);
		return s.empty() ? Common::String("none") : s;
	};
	// What the room has done since the last call, logged.
	bool mouthsRight = true;
	Common::Array<MmfwRoom::ShownFilm> films;
	Common::Array<Common::String> ticks;
	const auto drain = [&](MmfwRoom &room, const char *what) {
		for (const Common::String &s : room.takeStarted())
			debugC(3, kDebugGraphics, "pyramid center pass: %s: sequence %s started at %u ms", what, s.c_str(), now);
		for (const Common::String &l : room.getSequence().takeLog())
			debugC(3, kDebugGraphics, "pyramid center pass: %s: %s", what, l.c_str());
		for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
			const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
			mouthsRight = mouthsRight && same;
			debugC(3, kDebugGraphics, "pyramid center pass: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
		}
		for (const Common::String &t : room.takeIdleTicks()) {
			ticks.push_back(t);
			debugC(3, kDebugGraphics, "pyramid center pass: %s: %s at %u ms, screen md5 %s", what, t.c_str(), now, screen(room).c_str());
		}
		for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
			films.push_back(f);
			debugC(3, kDebugGraphics, "pyramid center pass: %s: %s", what, describeFilm(f).c_str());
		}
	};
	// Run the clock until the room is quiet, or leaves: each wait with the
	// screen's MD5.
	const auto settle = [&](MmfwRoom &room, const char *what) {
		const uint32 kLimit = now + 120 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		drain(room, what);
		while ((!room.isQuiet() || room.isToolbarMoving()) && room.getMode() != MmfwRoom::kModeLeave && now < kLimit) {
			now += 10;
			room.update(now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait))
				debugC(3, kDebugGraphics, "pyramid center pass: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, screen(room).c_str());
			lastStep = s.getStep();
			lastWait = wait;
			drain(room, what);
		}
		debugC(3, kDebugGraphics, "pyramid center pass: %s: %s at %u ms; music %s; screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       room.isQuiet() ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, room.isMusicOn() ? "on" : "off", screen(room).c_str());
		expect(room.isQuiet() || room.getMode() == MmfwRoom::kModeLeave, Common::String(what) + ": the room didn't come to rest");
	};
	// The room of @p scene, 12, 13 or 14, after @p previous, silent.
	const auto open = [&](MmfwRoom &room, int scene, int previous, const char *what) {
		room.setSilent(true);
		Common::String why = "the Game Center", summary;
		const int object = scene == kSceneGameCenter ? findGameCenterRoom() : findGenericRoom(scene, why);
		debugC(3, kDebugGraphics, "pyramid center pass: %s: scene %d, %s", what, scene, why.c_str());
		if (object < 0 || !room.load(*_scripts, object, scene, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		_scene = scene;
		_previousScene = previous;
		films.clear();
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(kSeed);
		debugC(3, kDebugGraphics, "pyramid center pass: %s at %u ms: %s; after scene %d, %s; music %s; items %s; screen md5 %s", what, now, summary.c_str(),
		       previous, chose.c_str(), room.isMusicOn() ? "on" : "off", items().c_str(), screen(room).c_str());
		return true;
	};
	// Which room it is: its name, its gang, its music, and whether Joseph and
	// the flashlight are there.
	const auto centerIs = [&](const MmfwRoom &room, const char *what) {
		expect(room.getObject() == 648 && room.getAvatarCount() == 5 && room.getMusic().value == 1144 && room.isMusicOn(),
		       Common::String(what) + ": the room isn't object 648, with 5 avatars and Mummy.MMA 1144");
	};
	const auto shopIs = [&](const MmfwRoom &room, bool with, const char *what) {
		expect(room.getObject() == (with ? 563 : 574) && room.getAvatarCount() == (with ? 6U : 5U) && room.getMusic().value == 1139 && room.isMusicOn() &&
		       (room.findAvatar(kJoseph) >= 0) == with && room.isObjectShown(kFlashlight) == with,
		       Common::String::format("%s: the room isn't object %d, %s Joseph and the flashlight, with %d avatars and Mummy.MMA 1139", what,
		                              with ? 563 : 574, with ? "with" : "without", with ? 6 : 5));
	};
	// A point of the region of @p kind whose avatar ID, clickable index,
	// picture ID, exit scene or toolbar button is @p which.
	const auto pointOf = [&](const MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, Common::Point &p) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			const MmfwRoom::Region &r = regions[k];
			if (r.kind != kind)
				continue;
			const int32 target = kind == MmfwRoom::Region::kAvatar ? room.getAvatar(r.index).id : kind == MmfwRoom::Region::kClickable || kind == MmfwRoom::Region::kToolbar ? r.index :
			                     room.getRegionTarget(r);
			if (target == which && room.findPoint(k, p))
				return true;
		}
		return false;
	};
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, const char *what) {
		Common::Point p;
		if (!pointOf(room, kind, which, p)) {
			expect(false, Common::String(what) + ": no region to click");
			return Common::String();
		}
		clicks++;
		const uint32 cursor = room.getCursorAt(p);
		const Common::String did = room.click(p, now);
		debugC(3, kDebugGraphics, "pyramid center pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what, p.x, p.y, cursor, now, did.c_str());
		return did;
	};
	// One film, Mummy_01.MMF @p member, played to its end; -1 for none.
	const auto filmIs = [&](int member, const char *what) {
		if (member < 0)
			expect(films.empty(), Common::String(what) + " played a film");
		else
			expect(films.size() == 1 && films[0].name.hasPrefix(Common::String::format("Mummy_01.MMF %d ", member)) && filmRight(films[0]),
			       Common::String::format("%s: Mummy_01.MMF %d didn't play to its end, alone", what, member));
		films.clear();
	};
	// The entrance: one of @p first to @p last, run to its end; -1 for none.
	const auto entrance = [&](MmfwRoom &room, int32 first, int32 last, const char *what) {
		const int32 s = room.getArrivalSequence();
		expect(s >= first && s <= last, Common::String::format("%s: the entrance %d isn't one of %d to %d", what, s, first, last));
		settle(room, what);
	};
	// The exit to @p scene: one of @p first to @p last, then the leave state.
	const auto leave = [&](MmfwRoom &room, int scene, int32 first, int32 last, const char *what) {
		films.clear();
		const Common::String out = clickOn(room, MmfwRoom::Region::kExit, scene, what);
		bool found = false;
		for (int32 s = first; s <= last; s++)
			found = found || out.contains(Common::String::format("sequence %d", s));
		expect(found, Common::String::format("%s didn't play one of %d to %d", what, first, last));
		settle(room, what);
		filmIs(-1, what);
		expect(room.getLeaveScene() == scene, Common::String::format("%s didn't leave for %d", what, scene));
		room.close();
		saveGen2Player();
	};
	// Each of the room's avatars: their answer.
	const auto gang = [&](MmfwRoom &room) {
		for (uint a = 0; a < room.getAvatarCount(); a++) {
			const Common::String who = room.getAvatar(a).name;
			const Common::String answer = clickOn(room, MmfwRoom::Region::kAvatar, room.getAvatar(a).id, who.c_str());
			expect((answer.contains(" says ") || answer.contains("fidgets")) && !answer.contains("sequence"), who + " didn't answer");
			settle(room, who.c_str());
		}
	};
	// Clickable @p index: its three click labels in turn, then the first.
	const auto clickable = [&](MmfwRoom &room, int32 index, const char *what) {
		static const int16 kLabels[] = { 2, 3, 4, 2 };
		for (uint n = 0; n < ARRAYSIZE(kLabels); n++) {
			const Common::String did = clickOn(room, MmfwRoom::Region::kClickable, index, what);
			expect(did.hasSuffix(Common::String::format("; label %d", kLabels[n])), Common::String::format("%s didn't play label %d", what, kLabels[n]));
			settle(room, what);
		}
	};
	const auto inSlot = [&](const MmfwRoom &room, int32 item) {
		uint n = 0;
		for (uint k = 0; k < 4; k++)
			n += room.getSlotItem(k) == item;
		return n;
	};
	const auto count = [&](int32 item) {
		uint n = 0;
		for (uint32 i : _gameState.set)
			n += i == (uint32)item;
		return n;
	};
	const auto openToolbar = [&](MmfwRoom &room) {
		if (room.isToolbarOpen())
			return;
		clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
		settle(room, "the toolbar opening");
	};
	// The idle timer, run until a tick's text has @p want.
	const auto idleUntil = [&](MmfwRoom &room, const char *what, const char *want) {
		ticks.clear();
		const uint32 kLimit = now + 61 * 60 * 1000;
		bool found = false;
		while (!found && ticks.size() < 60 && now < kLimit) {
			now += 10;
			room.update(now);
			drain(room, what);
			for (const Common::String &t : ticks)
				found = found || t.contains(want);
		}
		expect(found, Common::String::format("%s: no idle tick in 60 has \"%s\"", what, want));
		settle(room, what);
	};

	// 1. A new player: Sign In's Play opens scene 3, and Spooktacular opens
	// scene 12, whose arrival WP-157's pass plays; here its mark is set.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	MmfwLevelScene levelScene;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "pyramid"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		const SignInPlay r = playSignIn(signIn, players, false);
		if (r.next >= 0)
			changeScene(r.next);
		made = r.created && _scene == kSceneLevel && levelScene.load(*_scripts, *this, sum);
	}
	if (made) {
		made = chooseLevel(levelScene, kLevel).fault.empty();
		changeScene(MmfwLevelScene::kNextScene);
	}
	debugC(3, kDebugGraphics, "pyramid center pass: %s clicks Spooktacular: scene %d, previous %d, slot %d, level %u", _playerName.c_str(), _scene,
	       _previousScene, _playerSlot, _gameState.slots[MmfwMystery::kSlotLevel]);
	expect(made && _scene == kSceneGameCenter && _playerSlot >= 0, "a new player's level click didn't open scene 12");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	_gameState.marks[kSceneGameCenter] = 1;

	// 2. The Game Center: the snack to Scooby, flag 5; the exit to 14, 72 the
	// first time (flag 6).
	{
		MmfwRoom center(*this, _gameState);
		if (!open(center, kSceneGameCenter, kSceneLevel, "the Game Center")) {
			finish();
			return;
		}
		settle(center, "the Game Center");
		openToolbar(center);
		clickOn(center, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "the snack box");
		clickOn(center, MmfwRoom::Region::kAvatar, 1, "a snack on Scooby");
		settle(center, "a snack on Scooby");
		debugC(3, kDebugGraphics, "pyramid center pass: the snack: slot 0 is %u, flag 5 is %u", _gameState.slots[0], _gameState.flags[5]);
		expect(_gameState.slots[0] == 0 && _gameState.flags[5] == 1, "Scooby didn't eat the snack");
		leave(center, kScenePyramidCenter, 72, 72, "the Game Center's exit to 14");
		expect(_gameState.flags[6] == 1 && isSceneBuilt(kScenePyramidCenter), "flag 6 isn't set, or scene 14 isn't built");
	}

	// 3. 14 after 12: 117, the first arrival; the gang; the sand; the idle
	// timer, a line and a sequence; the exit to 13, 124 the first time.
	{
		MmfwRoom room(*this, _gameState);
		if (!open(room, kScenePyramidCenter, kSceneGameCenter, "the Pyramid Center")) {
			finish();
			return;
		}
		centerIs(room, "the Pyramid Center");
		entrance(room, 117, 117, "the first arrival");
		filmIs(-1, "the first arrival");
		gang(room);
		clickable(room, 0, "the sand");
		idleUntil(room, "the idle timer, a line", " says ");
		idleUntil(room, "the idle timer, a sequence", ": sequence ");
		leave(room, kSceneSouvenirShop, 124, 124, "the exit to 13");
		expect(_gameState.flags[23] == 1 && isSceneBuilt(kSceneSouvenirShop), "flag 23 isn't set, or scene 13 isn't built");
	}

	// 4. 13 after 14, flag 86 clear: the room with Joseph; 308 with film 17,
	// flag 76, and the music back on. Then the toolbar's Suspects and Clues.
	{
		MmfwRoom room(*this, _gameState);
		if (!open(room, kSceneSouvenirShop, kScenePyramidCenter, "the shop")) {
			finish();
			return;
		}
		entrance(room, 308, 308, "the shop's first arrival");
		filmIs(17, "the shop's first arrival");
		shopIs(room, true, "the shop");
		expect(_gameState.flags[kFlagJoseph] == 1, "308 didn't set flag 76");
		openToolbar(room);
		clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSuspects, "Suspects and Clues");
		settle(room, "Suspects and Clues");
		expect(room.getLeaveScene() == kSceneSuspects, "the toolbar's button didn't leave for scene 10");
		room.close();
		saveGen2Player();
	}
	{
		typedef MmfwSuspectsScene::Action Action;
		MmfwSuspectsScene suspects;
		Common::String summary;
		int to = -1;
		bool joseph = false;
		if (suspects.load(*_scripts, *this, _gameState, kSceneSouvenirShop, summary)) {
			Action a = suspects.start(now);
			debugC(3, kDebugGraphics, "pyramid center pass: Suspects and Clues after scene %d: %s; %s", kSceneSouvenirShop, summary.c_str(), a.what.c_str());
			// Each thing it says ends at the next tick; WP-160's pass times them.
			for (uint n = 0; n < 10; n++) {
				now += 10;
				a = suspects.update(now, false);
				if (!a.what.empty())
					debugC(3, kDebugGraphics, "pyramid center pass: Suspects and Clues: %s", a.what.c_str());
			}
			// Joseph is on the board: the same scene without flag 76 differs.
			suspects.compose(frame);
			const Common::String with = hashRgba(frame.rawSurface());
			MmfwSuspectsScene empty;
			Common::String none;
			_gameState.flags[kFlagJoseph] = 0;
			if (empty.load(*_scripts, *this, _gameState, kSceneSouvenirShop, none)) {
				empty.compose(frame);
				const Common::String without = hashRgba(frame.rawSurface());
				debugC(3, kDebugGraphics, "pyramid center pass: Suspects and Clues: screen md5 %s with Joseph, %s without flag 76", with.c_str(), without.c_str());
				joseph = summary.contains("suspects met: Joseph (flag 76);") && with != without;
			}
			_gameState.flags[kFlagJoseph] = 1;
			const int vase = suspects.findButton(0);
			Common::Point p;
			if (vase >= 0 && suspects.findPoint(vase, p)) {
				clicks++;
				suspects.mouseMove(p, false);
				suspects.mouseDown(p);
				const int clicked = suspects.mouseUp(p).clicked;
				if (clicked >= 0)
					a = suspects.click(clicked, now);
				to = a.kind == Action::kLeave ? a.scene : -1;
				debugC(3, kDebugGraphics, "pyramid center pass: click %u, the vase, at (%d, %d): %s", clicks, p.x, p.y, a.what.c_str());
			}
		}
		expect(joseph, "Suspects and Clues doesn't show Joseph");
		expect(to == kSceneSouvenirShop, "Suspects and Clues doesn't go back to scene 13");
	}

	// 5. Back in the shop, at rest, no second film; the first timeout's line,
	// tag 16's, then a later one that draws; Joseph and the gang; the three
	// clickables; the counter, which does nothing; the exit to 14, 313.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kSceneSouvenirShop, kSceneSuspects, "the shop after Suspects and Clues")) {
			shopIs(room, true, "the shop after Suspects and Clues");
			entrance(room, -1, -1, "the shop after Suspects and Clues");
			filmIs(-1, "the shop after Suspects and Clues");
			ticks.clear();
			idleUntil(room, "the first timeout", " says Mummy.MMA 453");
			expect(ticks.size() == 5 && ticks[4].contains(room.getAvatar(room.findAvatar(1)).name), "the first timeout isn't Scooby's Mummy.MMA 453");
			idleUntil(room, "a later timeout", ": sequence ");
			gang(room);
			clickable(room, 0, "the small pyramids");
			clickable(room, 1, "the bottles");
			clickable(room, 2, "the plant");
			const Common::String did = clickOn(room, MmfwRoom::Region::kPicture, kCounter, "the counter");
			settle(room, "the counter");
			expect(did.contains("nothing") && room.getLeaveScene() < 0, "the counter's click did something");
			leave(room, kScenePyramidCenter, 313, 313, "the shop's exit to 14");
			expect(_gameState.flags[39] == 1, "313 didn't set flag 39");
		}
	}
	const auto centerAndBack = [&](const char *what) {
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidCenter, kSceneSouvenirShop, what)) {
			centerIs(room, what);
			entrance(room, 119, 121, what);
			leave(room, kSceneSouvenirShop, 125, 126, "the exit to 13 again");
		}
	};
	centerAndBack("the Pyramid Center after 13");

	// 6. 13 again, 310 or 311. The napkin in hand on the flashlight: a wrong
	// item's line, and both stay. Then the flashlight: 317 and film 18, flags
	// 86 and 40, and op 9 to 13 from 13.
	_gameState.set.push_back((uint32)kNapkinItem);
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kSceneSouvenirShop, kScenePyramidCenter, "the shop again")) {
			shopIs(room, true, "the shop again");
			entrance(room, 310, 311, "the shop again");
			filmIs(-1, "the shop again");
			openToolbar(room);
			clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSlot0, "the first slot");
			expect(room.getHeldItem() == kNapkinItem, "item 5 isn't in hand");
			const Common::String used = clickOn(room, MmfwRoom::Region::kPicture, kFlashlight, "item 5 on the flashlight");
			settle(room, "item 5 on the flashlight");
			expect(used.contains("slot 17") && room.isObjectShown(kFlashlight) && room.getHeldItem() == -1 && count(kNapkinItem) == 1 &&
			       _gameState.flags[kFlagGone] == 0, "item 5 on the flashlight wasn't a wrong item's line");
			films.clear();
			expect(clickOn(room, MmfwRoom::Region::kPicture, kFlashlight, "the flashlight").contains("sequence 317"), "the flashlight didn't play 317");
			settle(room, "the flashlight");
			filmIs(18, "the flashlight");
			debugC(3, kDebugGraphics, "pyramid center pass: the flashlight: flag %u is %u, flag %u is %u, items %s", kFlagGone, _gameState.flags[kFlagGone],
			       kFlagGive, _gameState.flags[kFlagGive], items().c_str());
			expect(room.getLeaveScene() == kSceneSouvenirShop && _gameState.flags[kFlagGone] == 1 && _gameState.flags[kFlagGive] == 1 && !holds(kFlashlightItem),
			       "317 didn't set flags 86 and 40 and leave for 13");
			room.close();
			saveGen2Player();
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kSceneSouvenirShop, kSceneSouvenirShop, "the shop from itself")) {
			shopIs(room, false, "the shop from itself");
			entrance(room, -1, -1, "the shop from itself");
			filmIs(-1, "the shop from itself");
			debugC(3, kDebugGraphics, "pyramid center pass: the shop from itself: items %s, item %d in %u slot, flag %u is %u", items().c_str(), kFlashlightItem,
			       inSlot(room, kFlashlightItem), kFlagGive, _gameState.flags[kFlagGive]);
			expect(count(kFlashlightItem) == 1 && inSlot(room, kFlashlightItem) == 1 && _gameState.flags[kFlagGive] == 0,
			       "the flashlight isn't in the toolbar once, or flag 40 isn't cleared");
			gang(room);
			leave(room, kScenePyramidCenter, 314, 314, "the shop's exit to 14 again");
		}
	}

	// 7. Out, and in once more: 312, no second flashlight; then 14 to 12, 123.
	centerAndBack("the Pyramid Center with the flashlight");
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kSceneSouvenirShop, kScenePyramidCenter, "the shop without Joseph")) {
			shopIs(room, false, "the shop without Joseph");
			entrance(room, 312, 312, "the shop without Joseph");
			expect(count(kFlashlightItem) == 1 && inSlot(room, kFlashlightItem) == 1, "the flashlight isn't in the toolbar once");
			leave(room, kScenePyramidCenter, 314, 314, "the shop's exit to 14, the third time");
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidCenter, kSceneSouvenirShop, "the Pyramid Center, the fourth time")) {
			entrance(room, 119, 121, "the Pyramid Center, the fourth time");
			leave(room, kSceneGameCenter, 123, 123, "the exit to 12");
		}
	}

	// 8. The Game Center's entrance from 14, 57 to 59; its exit to 14 again,
	// 73; 118; the exit to 15, 128 the first time (flag 22), which WP-171
	// builds.
	{
		MmfwRoom center(*this, _gameState);
		if (open(center, kSceneGameCenter, kScenePyramidCenter, "the Game Center after 14")) {
			entrance(center, 57, 59, "the Game Center after 14");
			leave(center, kScenePyramidCenter, 73, 73, "the Game Center's exit to 14 again");
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidCenter, kSceneGameCenter, "the Pyramid Center after 12")) {
			entrance(room, 118, 118, "the Pyramid Center after 12");
			leave(room, kScenePyramidEntrance, 128, 128, "the exit to 15");
			debugC(3, kDebugGraphics, "pyramid center pass: scene %d is built (WP-171), so the Pyramid Entrance would open, %s signed in; the mark for %d is %u",
			       kScenePyramidEntrance, _playerName.c_str(), kScenePyramidCenter, _gameState.marks[kScenePyramidCenter]);
			expect(_gameState.flags[22] == 1 && isSceneBuilt(kScenePyramidEntrance) && _playerSlot >= 0 && !_playerName.empty(),
			       "flag 22 isn't set, scene 15 isn't built, or nobody is signed in");
		}
	}
	expect(mouthsRight, "a line didn't show the rule's mouths");

	// 9. The save read back.
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	const auto flag = [&back](uint f) { return (uint)back.flags[f]; };
	debugC(3, kDebugGraphics,
	       "pyramid center pass: the save read back from slot %d: %s; marks 13 %u, 14 %u, level %u, %u items, flags 5 %u, 6 %u, 22 %u, 23 %u, 39 %u, 40 %u, 76 %u, 86 %u",
	       slot, err.empty() ? "read" : err.c_str(), back.marks[kSceneSouvenirShop], back.marks[kScenePyramidCenter],
	       back.slots[MmfwMystery::kSlotLevel], back.set.size(), flag(5), flag(6), flag(22), flag(23), flag(39), flag(kFlagGive), flag(kFlagJoseph),
	       flag(kFlagGone));
	expect(err.empty() && back.marks[kSceneSouvenirShop] == 1 && back.marks[kScenePyramidCenter] == 1 && back.set.size() == 2 &&
	       Common::find(back.set.begin(), back.set.end(), (uint32)kFlashlightItem) != back.set.end() && flag(5) == 1 && flag(6) == 1 && flag(22) == 1 &&
	       flag(23) == 1 && flag(39) == 1 && flag(kFlagGive) == 0 && flag(kFlagJoseph) == 1 && flag(kFlagGone) == 1,
	       "the save doesn't keep the rooms' marks, items and flags");
	finish();
}

void TerraglyphEngine::runPyramidEntranceCheck() {
	// The Pyramid Entrance with no window (WP-171), after WP-170's pass, on a
	// clock of its own, 10 ms a tick. A new player at Spooktacular gives
	// Scooby the snack in the Game Center and goes through 14 to 15: 134. The
	// gang, the sky and the bush with the draw forced over the chance, an idle
	// line and an idle sequence; out to 14 and in again. The doorway: 169 and
	// its two films, then 170. Four snacks, given as the console's snack_give
	// gives them: one on Fred, a wrong item's line; one on Scooby while he
	// eats, not taken; then Scooby and Shaggy in turn, the toolbar open until
	// the fourth, and 171, 172 and 173 between. The doorway open: 174, for
	// 16; in from 16, and one of 175 to 179. A snack with none wanted.
	// The ghost, and the Game Center at rest. Then a player at Spooky, and two
	// at Spookier, the second with a snack eaten first, who gets Spooky's
	// film. The save is read back and every player made is deleted; the save
	// folder must start empty.
	const int32 kSeed = 171;
	const int32 kScooby = 1, kFred = 2, kShaggy = 4, kGhost = 34, kGhostLabel = 20, kScaredLabel = 244;
	const uint kSky = 0, kBush = 1, kFlagFilm = 24, kFlagWentIn = 25;
	const uint kWanted = MmfwRoom::kSlotPyramidSnacks;
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "pyramid entrance pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "pyramid entrance pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "pyramid entrance pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "pyramid entrance pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "pyramid entrance pass: closed, %u clicks, %u failed", clicks, failed);
	};

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	// What the room has done since the last call, logged.
	bool mouthsRight = true;
	Common::Array<MmfwRoom::ShownFilm> films;
	Common::Array<Common::String> ticks, steps;
	const auto drain = [&](MmfwRoom &room, const char *what) {
		for (const Common::String &s : room.takeStarted())
			debugC(3, kDebugGraphics, "pyramid entrance pass: %s: sequence %s started at %u ms", what, s.c_str(), now);
		for (const Common::String &l : room.getSequence().takeLog()) {
			steps.push_back(l);
			debugC(3, kDebugGraphics, "pyramid entrance pass: %s: %s", what, l.c_str());
		}
		for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
			const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
			mouthsRight = mouthsRight && same;
			debugC(3, kDebugGraphics, "pyramid entrance pass: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
		}
		for (const Common::String &t : room.takeIdleTicks()) {
			ticks.push_back(t);
			debugC(3, kDebugGraphics, "pyramid entrance pass: %s: %s at %u ms, screen md5 %s", what, t.c_str(), now, screen(room).c_str());
		}
		for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
			films.push_back(f);
			debugC(3, kDebugGraphics, "pyramid entrance pass: %s: %s", what, describeFilm(f).c_str());
		}
	};
	// Run the clock until the room is quiet, or leaves, or its sequence
	// reaches step @p stop (0: none): each wait with the screen's MD5.
	const auto run = [&](MmfwRoom &room, const char *what, uint stop) {
		const uint32 kLimit = now + 300 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		drain(room, what);
		while ((!room.isQuiet() || room.isToolbarMoving()) && room.getMode() != MmfwRoom::kModeLeave && now < kLimit &&
		       !(stop && room.getSequence().isRunning() && room.getSequence().getStep() >= stop)) {
			now += 10;
			room.update(now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait))
				debugC(3, kDebugGraphics, "pyramid entrance pass: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, screen(room).c_str());
			lastStep = s.getStep();
			lastWait = wait;
			drain(room, what);
		}
	};
	const auto settle = [&](MmfwRoom &room, const char *what) {
		run(room, what, 0);
		debugC(3, kDebugGraphics, "pyramid entrance pass: %s: %s at %u ms; music %s; toolbar %s; screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       room.isQuiet() ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, room.isMusicOn() ? "on" : "off", room.isToolbarOpen() ? "open" : "shut", screen(room).c_str());
		expect(room.isQuiet() || room.getMode() == MmfwRoom::kModeLeave, Common::String(what) + ": the room didn't come to rest");
	};
	// The room of @p scene, 12, 14 or 15, after @p previous, silent.
	const auto open = [&](MmfwRoom &room, int scene, int previous, const char *what) {
		room.setSilent(true);
		Common::String why = "the Game Center", summary;
		const int object = scene == kSceneGameCenter ? findGameCenterRoom() : findGenericRoom(scene, why);
		debugC(3, kDebugGraphics, "pyramid entrance pass: %s: scene %d, %s", what, scene, why.c_str());
		if (object < 0 || !room.load(*_scripts, object, scene, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		_scene = scene;
		_previousScene = previous;
		films.clear();
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(kSeed);
		debugC(3, kDebugGraphics, "pyramid entrance pass: %s at %u ms: %s; after scene %d, %s; music %s; screen md5 %s", what, now, summary.c_str(), previous,
		       chose.c_str(), room.isMusicOn() ? "on" : "off", screen(room).c_str());
		if (scene == kScenePyramidEntrance)
			expect(room.getObject() == 616 && room.getAvatarCount() == 5 && room.getClickableCount() == 2 && room.getMusic().value == 1144 && room.isMusicOn(),
			       Common::String(what) + ": the room isn't object 616, with 5 avatars, 2 clickables and Mummy.MMA 1144");
		return true;
	};
	// Click a point of the region of @p kind whose avatar ID, clickable or
	// toolbar index, or exit scene is @p which.
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, const char *what) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			const MmfwRoom::Region &r = regions[k];
			if (r.kind != kind)
				continue;
			const int32 target = kind == MmfwRoom::Region::kAvatar ? room.getAvatar(r.index).id :
			                     kind == MmfwRoom::Region::kClickable || kind == MmfwRoom::Region::kToolbar ? r.index : room.getRegionTarget(r);
			Common::Point p;
			if (target != which || !room.findPoint(k, p))
				continue;
			clicks++;
			const uint32 cursor = room.getCursorAt(p);
			const Common::String did = room.click(p, now);
			debugC(3, kDebugGraphics, "pyramid entrance pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what, p.x, p.y, cursor, now, did.c_str());
			return did;
		}
		expect(false, Common::String(what) + ": no region to click");
		return Common::String();
	};
	// The films since the last call: Mummy_01.MMF 7, then @p second, each to
	// its end; or none (-1).
	const auto filmsAre = [&](int second, const char *what) {
		if (second < 0)
			expect(films.empty(), Common::String(what) + " played a film");
		else
			expect(films.size() == 2 && films[0].name.hasPrefix("Mummy_01.MMF 7 ") && filmRight(films[0]) &&
			       films[1].name.hasPrefix(Common::String::format("Mummy_01.MMF %d ", second)) && filmRight(films[1]),
			       Common::String::format("%s: Mummy_01.MMF 7 and %d didn't play to their ends, alone", what, second));
		films.clear();
	};
	// The entrance: one of @p first to @p last, run to its end; -1 for none.
	const auto entrance = [&](MmfwRoom &room, int32 first, int32 last, const char *what) {
		const int32 s = room.getArrivalSequence();
		expect(s >= first && s <= last, Common::String::format("%s: the entrance %d isn't one of %d to %d", what, s, first, last));
		settle(room, what);
		filmsAre(-1, what);
	};
	const auto playedOneOf = [](const Common::String &did, int32 first, int32 last) {
		for (int32 s = first; s <= last; s++)
			if (did.contains(Common::String::format("sequence %d", s)))
				return true;
		return false;
	};
	// The exit to @p scene: one of @p first to @p last, then the leave state.
	const auto leave = [&](MmfwRoom &room, int scene, int32 first, int32 last, const char *what) {
		expect(playedOneOf(clickOn(room, MmfwRoom::Region::kExit, scene, what), first, last),
		       Common::String::format("%s didn't play one of %d to %d", what, first, last));
		settle(room, what);
		filmsAre(-1, what);
		expect(room.getLeaveScene() == scene, Common::String::format("%s didn't leave for %d", what, scene));
		room.close();
		saveGen2Player();
		expect(isSceneBuilt(scene), Common::String::format("scene %d isn't built", scene));
		if (scene == kScenePyramidInterior)
			debugC(3, kDebugGraphics, "pyramid entrance pass: scene %d is built (WP-172), so the Pyramid Interior would open, %s signed in", scene, _playerName.c_str());
	};
	// The doorway while snacks are wanted: @p sequence, the films, and the
	// room stays, op 10's snack box in the open toolbar.
	const auto asks = [&](MmfwRoom &room, int32 sequence, int film, const char *what) {
		expect(playedOneOf(clickOn(room, MmfwRoom::Region::kExit, kScenePyramidInterior, what), sequence, sequence),
		       Common::String::format("%s didn't play %d", what, sequence));
		settle(room, what);
		filmsAre(film, what);
		expect(room.getLeaveScene() < 0 && room.isMusicOn() && room.isToolbarOpen() && !room.isSnackCountShown(),
		       Common::String(what) + ": the room didn't stay, with the music on and the snack box in the open toolbar");
	};
	const auto openToolbar = [&](MmfwRoom &room) {
		if (room.isToolbarOpen())
			return;
		clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
		settle(room, "the toolbar opening");
	};
	const auto give = [&](MmfwRoom &room, uint count) {
		debugC(3, kDebugGraphics, "pyramid entrance pass: snack_give %u: %s", count, room.giveSnacks(count).c_str());
		settle(room, "the snacks given");
	};
	// A snack to avatar @p id: slot 0 and slot @p wanted after it, and
	// whether the toolbar stays open.
	const auto feed = [&](MmfwRoom &room, int32 id, uint32 snacks, uint32 wanted, bool stays, const char *what) {
		const uint8 flag5 = _gameState.flags[5];
		clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "the snack box");
		expect(room.getMode() == MmfwRoom::kModeSnack, Common::String(what) + ": the snack box gave no snack");
		clickOn(room, MmfwRoom::Region::kAvatar, id, what);
		settle(room, what);
		debugC(3, kDebugGraphics, "pyramid entrance pass: %s: slot 0 is %u, slot %u is %u, flag 5 is %u", what, _gameState.slots[0], kWanted,
		       _gameState.slots[kWanted], _gameState.flags[5]);
		expect(_gameState.slots[0] == snacks && _gameState.slots[kWanted] == wanted && _gameState.flags[5] == flag5,
		       Common::String::format("%s: slot 0 isn't %u, slot %u isn't %u, or flag 5 changed", what, snacks, kWanted, wanted));
		expect(room.isToolbarOpen() == stays && (!stays || room.isSnackCountShown()),
		       Common::String::format("%s: the toolbar isn't %s", what, stays ? "open, its count shown" : "shut"));
	};
	// Clickable @p index, the draw at the chance or above: its @p count click
	// labels in turn, then the first.
	const auto clickable = [&](MmfwRoom &room, uint index, int count, const char *what) {
		for (int n = 0; n <= count; n++) {
			const int label = 2 + n % count;
			room.forceNextDraw(MIN<int32>(100, room.getChance() + n * 20));
			expect(clickOn(room, MmfwRoom::Region::kClickable, index, what).hasSuffix(Common::String::format("; label %d", label)),
			       Common::String::format("%s didn't play label %d", what, label));
			settle(room, what);
		}
	};
	// The idle timer, run until a tick's text has @p want.
	const auto idleUntil = [&](MmfwRoom &room, const char *what, const char *want) {
		ticks.clear();
		const uint32 kLimit = now + 61 * 60 * 1000;
		bool found = false;
		while (!found && ticks.size() < 60 && now < kLimit) {
			now += 10;
			room.update(now);
			drain(room, what);
			for (const Common::String &t : ticks)
				found = found || t.contains(want);
		}
		expect(found, Common::String::format("%s: no idle tick in 60 has \"%s\"", what, want));
		settle(room, what);
	};
	// A new player at @p level, by Sign In's Play and the Level scene.
	const auto newPlayer = [&](const char *name, uint32 level) {
		_scene = _previousScene = 0;
		changeScene(kSceneMainMenu);
		changeScene(kSceneSignIn);
		MmfwSignInScene signIn;
		MmfwLevelScene levelScene;
		Common::String sum;
		listGen2Players(players);
		bool made = signIn.load(*_scripts, *this, sum);
		if (made) {
			signIn.setPlayers(playerNames(players));
			_firstSignIn = false;
			for (const char *c = name; *c; c++) {
				uint32 id;
				if (signIn.mapCharacter(*c, id))
					signIn.edit(id);
			}
			const SignInPlay r = playSignIn(signIn, players, false);
			if (r.next >= 0)
				changeScene(r.next);
			made = r.created && _scene == kSceneLevel && levelScene.load(*_scripts, *this, sum);
		}
		if (made) {
			made = chooseLevel(levelScene, level).fault.empty();
			changeScene(MmfwLevelScene::kNextScene);
		}
		debugC(3, kDebugGraphics, "pyramid entrance pass: %s clicks level %u: scene %d, previous %d, slot %d, level %u, slot 0 is %u, slot %u is %u", _playerName.c_str(),
		       level, _scene, _previousScene, _playerSlot, _gameState.slots[MmfwMystery::kSlotLevel], _gameState.slots[0], kWanted, _gameState.slots[kWanted]);
		made = made && _scene == kSceneGameCenter && _playerSlot >= 0;
		expect(made && _gameState.slots[0] == 1 && _gameState.slots[kWanted] == level + 2,
		       Common::String::format("%s isn't a new player with 1 snack, the doorway wanting %u", name, level + 2));
		// Its arrival, which WP-157's pass plays, is taken as done.
		_gameState.marks[kSceneGameCenter] = 1;
		return made;
	};

	// 1. Spooktacular. The Game Center: the snack to Scooby, which the
	// doorway doesn't count; the exits to 14, then 15: 128 (flag 22).
	if (!newPlayer("entrance", 2)) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	{
		MmfwRoom center(*this, _gameState);
		if (!open(center, kSceneGameCenter, kSceneLevel, "the Game Center")) {
			finish();
			return;
		}
		settle(center, "the Game Center");
		openToolbar(center);
		clickOn(center, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "the snack box");
		clickOn(center, MmfwRoom::Region::kAvatar, kScooby, "a snack on Scooby in the Game Center");
		settle(center, "a snack on Scooby in the Game Center");
		expect(_gameState.slots[0] == 0 && _gameState.slots[kWanted] == 4 && _gameState.flags[5] == 1 && !center.isToolbarOpen(),
		       "the Game Center's snack isn't slot 0 less one and flag 5, the doorway's 4 as they were");
		leave(center, kScenePyramidCenter, 72, 72, "the Game Center's exit to 14");
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidCenter, kSceneGameCenter, "the Pyramid Center")) {
			entrance(room, 117, 117, "the Pyramid Center");
			leave(room, kScenePyramidEntrance, 128, 128, "the Pyramid Center's exit to 15");
			expect(_gameState.flags[22] == 1 && isSceneBuilt(kScenePyramidEntrance), "flag 22 isn't set, or scene 15 isn't built");
		}
	}

	// 2. 15 after 14: 134, the first arrival; the gang, the sky and the bush;
	// the idle timer; the exit to 14.
	{
		MmfwRoom room(*this, _gameState);
		if (!open(room, kScenePyramidEntrance, kScenePyramidCenter, "the Pyramid Entrance")) {
			finish();
			return;
		}
		entrance(room, 134, 134, "the first arrival");
		for (uint a = 0; a < room.getAvatarCount(); a++) {
			const Common::String who = room.getAvatar(a).name;
			const Common::String answer = clickOn(room, MmfwRoom::Region::kAvatar, room.getAvatar(a).id, who.c_str());
			expect((answer.contains(" says ") || answer.contains("fidgets")) && !answer.contains("sequence"), who + " didn't answer");
			settle(room, who.c_str());
		}
		clickable(room, kSky, 2, "the sky");
		clickable(room, kBush, 3, "the bush");
		idleUntil(room, "the idle timer, a line", " says ");
		idleUntil(room, "the idle timer, a sequence", ": sequence ");
		leave(room, kScenePyramidCenter, 181, 182, "the exit to 14");
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidCenter, kScenePyramidEntrance, "the Pyramid Center after 15")) {
			entrance(room, 122, 122, "the Pyramid Center after 15");
			leave(room, kScenePyramidEntrance, 129, 133, "the Pyramid Center's exit to 15 again");
		}
	}

	// 3. The doorway, 4 snacks wanted: 169, then 170. No snack; then 4 given.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidEntrance, kScenePyramidCenter, "the Pyramid Entrance again")) {
			entrance(room, 135, 135, "the Pyramid Entrance again");
			asks(room, 169, 9, "the doorway, 4 wanted");
			expect(_gameState.flags[kFlagFilm] == 1, "169 didn't set flag 24");
			asks(room, 170, -1, "the doorway again, 4 wanted");
			expect(clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "the snack box, empty").contains("slot 0 is 0: line"),
			       "the snack box with no snack isn't Scrappy's line");
			settle(room, "the snack box, empty");
			give(room, 4);
			expect(_gameState.slots[0] == 4 && room.isToolbarOpen() && room.isSnackCountShown() && room.getSnackCount() == 4, "snack_give didn't show 4 snacks");
			clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "the snack box");
			expect(clickOn(room, MmfwRoom::Region::kAvatar, kFred, "a snack on Fred").contains("slot 17"), "a snack on Fred isn't a wrong item's line");
			settle(room, "a snack on Fred");
			expect(_gameState.slots[0] == 4 && _gameState.slots[kWanted] == 4, "Fred took a snack");

			// Scooby, and at once another, while he eats: not taken.
			clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "the snack box");
			clickOn(room, MmfwRoom::Region::kAvatar, kScooby, "the first snack, on Scooby");
			clickOn(room, MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "the snack box at once");
			expect(clickOn(room, MmfwRoom::Region::kAvatar, kScooby, "a snack on Scooby, eating").contains("busy"), "Scooby isn't busy as he eats");
			settle(room, "the first snack, on Scooby");
			debugC(3, kDebugGraphics, "pyramid entrance pass: the first snack: slot 0 is %u, slot %u is %u", _gameState.slots[0], kWanted, _gameState.slots[kWanted]);
			expect(_gameState.slots[0] == 3 && _gameState.slots[kWanted] == 3 && room.isToolbarOpen() && room.isSnackCountShown(),
			       "the first snack isn't one less of each, the toolbar open");
			asks(room, 171, -1, "the doorway, 3 wanted");
			feed(room, kShaggy, 2, 2, true, "the second snack, on Shaggy");
			asks(room, 172, -1, "the doorway, 2 wanted");
			feed(room, kScooby, 1, 1, true, "the third snack, on Scooby");
			asks(room, 173, -1, "the doorway, 1 wanted");
			feed(room, kShaggy, 0, 0, false, "the fourth snack, on Shaggy");

			// 4. None wanted: 174 the first time (flag 25), for 16.
			leave(room, kScenePyramidInterior, 174, 174, "the doorway, open");
			expect(_gameState.flags[kFlagWentIn] == 1, "174 didn't set flag 25");
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidEntrance, kScenePyramidInterior, "the Pyramid Entrance after 16")) {
			entrance(room, 180, 180, "the Pyramid Entrance after 16");
			leave(room, kScenePyramidInterior, 175, 179, "the doorway again, open");
		}
	}

	// 5. A snack with none wanted: slot 18 stays 0 and the toolbar shuts. The
	// bush, the draw under the chance: the ghost at label 20, the gang at 244,
	// GSpyramidEntrance, and op 9 leaves for 12.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidEntrance, kScenePyramidInterior, "the Pyramid Entrance, for the ghost")) {
			entrance(room, 180, 180, "the Pyramid Entrance, for the ghost");
			give(room, 1);
			feed(room, kScooby, 0, 0, false, "a snack with none wanted, on Scooby");
			steps.clear();
			debugC(3, kDebugGraphics, "pyramid entrance pass: the next draw forced to %d, under the chance %d", room.getChance() - 1, room.getChance());
			room.forceNextDraw(room.getChance() - 1);
			const Common::String did = clickOn(room, MmfwRoom::Region::kClickable, kBush, "the bush, the ghost");
			expect(did.contains("tag 7: sequence 0") && room.getSequence().getName() == "thePyramidEntranceGhostScareSequence",
			       "the bush under the chance didn't play sequence 0");
			// A label shows once its frame runs: one tick.
			now += 10;
			room.update(now);
			drain(room, "the ghost");
			debugC(3, kDebugGraphics, "pyramid entrance pass: the ghost: animation %d %s, label %d; screen md5 %s", kGhost,
			       room.isObjectShown(kGhost) ? "shown" : "hidden", room.getAnimationLabel(kGhost), screen(room).c_str());
			expect(room.isObjectShown(kGhost) && room.getAnimationLabel(kGhost) == kGhostLabel, "the ghost isn't shown at label 20");
			// Up to the second wait (step 15, 1,300 ms), the gang's op 2s run.
			run(room, "the ghost", 16);
			now += 10;
			room.update(now);
			drain(room, "the ghost");
			bool allScared = room.getAvatarCount() == 5;
			for (uint a = 0; a < room.getAvatarCount(); a++)
				allScared = allScared && room.getAvatar(a).player->getLabel() == kScaredLabel;
			debugC(3, kDebugGraphics, "pyramid entrance pass: the ghost at step %u: the gang %s at label %d; screen md5 %s", room.getSequence().getStep(),
			       allScared ? "all" : "not all", kScaredLabel, screen(room).c_str());
			expect(allScared, "the gang aren't at label 244");
			settle(room, "the ghost");
			bool animation = false;
			for (const Common::String &l : steps)
				animation = animation || l.contains("op 5, animation 392 GSpyramidEntrance");
			expect(animation, "the ghost's sequence didn't play GSpyramidEntrance");
			expect(room.getLeaveScene() == kSceneGameCenter && room.isMusicOn(), "the ghost's sequence didn't leave for scene 12 with the music on");
			room.close();
			saveGen2Player();
		}
	}
	{
		MmfwRoom center(*this, _gameState);
		if (open(center, kSceneGameCenter, kScenePyramidEntrance, "the Game Center after the ghost")) {
			entrance(center, -1, -1, "the Game Center after the ghost");
			center.close();
			saveGen2Player();
		}
	}

	// 6. The save read back.
	{
		MmfwGameState back;
		const Common::String err = readGen2Save(slot, back);
		debugC(3, kDebugGraphics, "pyramid entrance pass: the save read back from slot %d: %s; mark 15 %u, level %u, slot 0 %u, slot %u %u, flags 5 %u, 22 %u, 24 %u, 25 %u",
		       slot, err.empty() ? "read" : err.c_str(), back.marks[kScenePyramidEntrance], back.slots[MmfwMystery::kSlotLevel], back.slots[0], kWanted,
		       back.slots[kWanted], back.flags[5], back.flags[22], back.flags[kFlagFilm], back.flags[kFlagWentIn]);
		expect(err.empty() && back.marks[kScenePyramidEntrance] == 1 && back.slots[0] == 0 && back.slots[kWanted] == 0 && back.flags[5] == 1 &&
		       back.flags[22] == 1 && back.flags[kFlagFilm] == 1 && back.flags[kFlagWentIn] == 1, "the save doesn't keep the room's mark, slots and flags");
	}

	// 7. The first click at the other levels: the film is by the snacks still
	// wanted, so one eaten first at Spookier plays Spooky's.
	static const struct {
		const char *name;
		uint32 level;
		bool eats;
		int32 sequence;
		int film;
	} kDoors[] = { { "spooky", 0, false, 167, 10 }, { "spookier", 1, false, 168, 8 }, { "eatsfirst", 1, true, 167, 10 } };
	for (uint d = 0; d < ARRAYSIZE(kDoors); d++) {
		if (!newPlayer(kDoors[d].name, kDoors[d].level))
			break;
		MmfwRoom room(*this, _gameState);
		if (!open(room, kScenePyramidEntrance, kScenePyramidCenter, kDoors[d].name))
			break;
		entrance(room, 134, 134, kDoors[d].name);
		if (kDoors[d].eats) {
			openToolbar(room);
			feed(room, kScooby, 0, kDoors[d].level + 1, true, "a snack before the first click, on Scooby");
		}
		asks(room, kDoors[d].sequence, kDoors[d].film, "the doorway's first click");
		expect(_gameState.flags[kFlagFilm] == 1, "the first click didn't set flag 24");
		room.close();
		saveGen2Player();
	}
	expect(mouthsRight, "a line didn't show the rule's mouths");
	finish();
}

void TerraglyphEngine::runPyramidInteriorCheck() {
	// The Pyramid Interior with no window (WP-172), after WP-171's pass, on a
	// clock of its own, 10 ms a tick. A new player without the ushabti comes
	// from 15: 184 and film 12, the hall dark, a click where the torch would
	// be; the gang, the carving, an idle line and an idle sequence; the strip
	// the exits to 15 and 18 share. Out by each exit and in again: 15, the
	// Servants Chamber with Daphne, and 20, which isn't built. With item 7 the
	// torch burns and the lit hall, at layer 1, covers the background at 0.
	// The torch: 186, film 11, and scene 16 again from 16, now without Daphne:
	// the carving, an idle sequence, the exit to 15 that keeps them there, the
	// Servants Chamber without her, and 20 twice. The save is read back and
	// the player deleted; the save folder must start empty.
	const int32 kSeed = 172;
	const int32 kTorch = 29, kHall = 22, kUshabti = 7;
	const uint32 kDarkPicture = 27, kLitPicture = 28;
	const uint kFlagArrived = 27, kFlagLost = 78;
	const Common::Point kTorchPlace(315, 190); // on its flame, clear of the gang
	const Common::Point kStrip(90, 311);       // in both exits, (34, 300)-(151, 322)
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "pyramid interior pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "pyramid interior pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "pyramid interior pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "pyramid interior pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "pyramid interior pass: closed, %u clicks, %u failed", clicks, failed);
	};

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](const MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	// What the room has done since the last call, logged.
	bool mouthsRight = true;
	Common::Array<MmfwRoom::ShownFilm> films;
	Common::Array<Common::String> ticks;
	const auto drain = [&](MmfwRoom &room, const char *what) {
		for (const Common::String &s : room.takeStarted())
			debugC(3, kDebugGraphics, "pyramid interior pass: %s: sequence %s started at %u ms", what, s.c_str(), now);
		for (const Common::String &l : room.getSequence().takeLog())
			debugC(3, kDebugGraphics, "pyramid interior pass: %s: %s", what, l.c_str());
		for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
			const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
			mouthsRight = mouthsRight && same;
			debugC(3, kDebugGraphics, "pyramid interior pass: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
		}
		for (const Common::String &t : room.takeIdleTicks()) {
			ticks.push_back(t);
			debugC(3, kDebugGraphics, "pyramid interior pass: %s: %s at %u ms, screen md5 %s", what, t.c_str(), now, screen(room).c_str());
		}
		for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
			films.push_back(f);
			debugC(3, kDebugGraphics, "pyramid interior pass: %s: %s", what, describeFilm(f).c_str());
		}
	};
	// Run the clock until the room is quiet, or leaves, or its sequence
	// reaches step @p stop (0: none): each wait with the screen's MD5.
	const auto run = [&](MmfwRoom &room, const char *what, uint stop) {
		const uint32 kLimit = now + 300 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		drain(room, what);
		while ((!room.isQuiet() || room.isToolbarMoving()) && room.getMode() != MmfwRoom::kModeLeave && now < kLimit &&
		       !(stop && room.getSequence().isRunning() && room.getSequence().getStep() >= stop)) {
			now += 10;
			room.update(now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait))
				debugC(3, kDebugGraphics, "pyramid interior pass: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, screen(room).c_str());
			lastStep = s.getStep();
			lastWait = wait;
			drain(room, what);
		}
	};
	const auto settle = [&](MmfwRoom &room, const char *what) {
		run(room, what, 0);
		debugC(3, kDebugGraphics, "pyramid interior pass: %s: %s at %u ms; music %s; toolbar %s; screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       room.isQuiet() ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, room.isMusicOn() ? "on" : "off", room.isToolbarOpen() ? "open" : "shut", screen(room).c_str());
		expect(room.isQuiet() || room.getMode() == MmfwRoom::kModeLeave, Common::String(what) + ": the room didn't come to rest");
	};
	// The room of @p scene, 15, 16 or 18, after @p previous, silent: scene 16's
	// is 705 with Daphne, or 677 without.
	const auto open = [&](MmfwRoom &room, int scene, int previous, const char *what) {
		room.setSilent(true);
		Common::String why, summary;
		const int object = findGenericRoom(scene, why);
		debugC(3, kDebugGraphics, "pyramid interior pass: %s: scene %d, %s", what, scene, why.c_str());
		if (object < 0 || !room.load(*_scripts, object, scene, summary)) {
			expect(false, Common::String(what) + ": the room isn't built");
			return false;
		}
		_scene = scene;
		_previousScene = previous;
		films.clear();
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(kSeed);
		debugC(3, kDebugGraphics, "pyramid interior pass: %s at %u ms: %s; after scene %d, %s; music %s; screen md5 %s", what, now, summary.c_str(), previous,
		       chose.c_str(), room.isMusicOn() ? "on" : "off", screen(room).c_str());
		if (scene == kScenePyramidInterior) {
			const bool lost = _gameState.flags[kFlagLost] != 0;
			expect(room.getObject() == (lost ? 677 : 705) && room.getAvatarCount() == (lost ? 4 : 5) && (room.findAvatar(3) < 0) == lost &&
			       room.getClickableCount() == 1 && room.getMusic().value == 1147 && room.isMusicOn(),
			       Common::String::format("%s: the room isn't object %d, with %d avatars, a clickable and Mummy.MMA 1147", what, lost ? 677 : 705, lost ? 4 : 5));
		}
		return true;
	};
	// Click a point of the region of @p kind whose avatar ID, clickable or
	// toolbar index, or exit scene is @p which.
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int32 which, const char *what) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			const MmfwRoom::Region &r = regions[k];
			if (r.kind != kind)
				continue;
			const int32 target = kind == MmfwRoom::Region::kAvatar ? room.getAvatar(r.index).id :
			                     kind == MmfwRoom::Region::kClickable || kind == MmfwRoom::Region::kToolbar ? r.index : room.getRegionTarget(r);
			Common::Point p;
			if (target != which || !room.findPoint(k, p))
				continue;
			clicks++;
			const uint32 cursor = room.getCursorAt(p);
			const Common::String did = room.click(p, now);
			debugC(3, kDebugGraphics, "pyramid interior pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what, p.x, p.y, cursor, now, did.c_str());
			return did;
		}
		expect(false, Common::String(what) + ": no region to click");
		return Common::String();
	};
	// Click the point @p p, wherever it lands.
	const auto clickAt = [&](MmfwRoom &room, const Common::Point &p, const char *what) {
		clicks++;
		const uint32 cursor = room.getCursorAt(p);
		const Common::String did = room.click(p, now);
		debugC(3, kDebugGraphics, "pyramid interior pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what, p.x, p.y, cursor, now, did.c_str());
		return did;
	};
	// The films since the last call: Mummy_01.MMF @p member to its end, alone;
	// or none (-1).
	const auto filmIs = [&](int member, const char *what) {
		if (member < 0)
			expect(films.empty(), Common::String(what) + " played a film");
		else
			expect(films.size() == 1 && films[0].name.hasPrefix(Common::String::format("Mummy_01.MMF %d ", member)) && filmRight(films[0]),
			       Common::String::format("%s: Mummy_01.MMF %d didn't play to its end, alone", what, member));
		films.clear();
	};
	// The entrance: one of @p first to @p last, run to its end with film
	// @p film; -1 for none.
	const auto entrance = [&](MmfwRoom &room, int32 first, int32 last, int film, const char *what) {
		const int32 s = room.getArrivalSequence();
		expect(s >= first && s <= last, Common::String::format("%s: the entrance %d isn't one of %d to %d", what, s, first, last));
		settle(room, what);
		filmIs(film, what);
	};
	const auto playedOneOf = [](const Common::String &did, int32 first, int32 last) {
		for (int32 s = first; s <= last; s++)
			if (did.contains(Common::String::format("sequence %d", s)))
				return true;
		return false;
	};
	// The exit to @p scene: one of @p first to @p last, then the leave state.
	const auto leave = [&](MmfwRoom &room, int scene, int32 first, int32 last, const char *what) {
		expect(playedOneOf(clickOn(room, MmfwRoom::Region::kExit, scene, what), first, last),
		       Common::String::format("%s didn't play one of %d to %d", what, first, last));
		settle(room, what);
		filmIs(-1, what);
		expect(room.getLeaveScene() == scene, Common::String::format("%s didn't leave for %d", what, scene));
		room.close();
		saveGen2Player();
		if (!isSceneBuilt(scene))
			debugC(3, kDebugGraphics, "pyramid interior pass: scene %d isn't built, so the main menu would come back, %s signed in", scene, _playerName.c_str());
	};
	// The exit to 20, the King's Chamber, isn't built.
	const auto leaveForMenu = [&](MmfwRoom &room, int32 sequence, const char *what) {
		leave(room, kSceneKingsChamber, sequence, sequence, what);
		expect(!isSceneBuilt(kSceneKingsChamber) && _playerSlot >= 0, Common::String(what) + ": scene 20 is built, or nobody is signed in");
	};
	// The rows above the gang, pixel by pixel, but for the torch's box, whose
	// glow blends into the wall: how many are picture 28's, the lit hall, and
	// how many 27's, the background.
	const auto hall = [&](MmfwRoom &room, bool lit, const char *what) {
		Common::SharedPtr<Graphics::ManagedSurface> dark, bright;
		bool blend;
		MmfwScripts::Resource r;
		r.value = kDarkPicture;
		Common::String wrong = decodeScenePicture(*this, r, dark, blend);
		r.value = kLitPicture;
		wrong += decodeScenePicture(*this, r, bright, blend);
		if (!wrong.empty()) {
			expect(false, Common::String(what) + ": " + wrong);
			return;
		}
		room.compose(frame);
		Common::Rect glow;
		for (const MmfwRoom::Region &region : room.getRegions()) {
			if (region.kind == MmfwRoom::Region::kAnimation)
				glow = region.rect;
		}
		uint isDark = 0, isBright = 0, both = 0, neither = 0;
		const auto same = [](const Graphics::ManagedSurface &a, const Graphics::ManagedSurface &b, int x, int y) {
			byte r1, g1, b1, r2, g2, b2;
			a.format.colorToRGB(a.getPixel(x, y), r1, g1, b1);
			b.format.colorToRGB(b.getPixel(x, y), r2, g2, b2);
			return r1 == r2 && g1 == g2 && b1 == b2;
		};
		for (int y = 0; y < 110; y++) {
			for (int x = 0; x < frame.w; x++) {
				if (glow.contains(x, y))
					continue;
				const bool d = same(frame, *dark, x, y), l = same(frame, *bright, x, y);
				(d && l ? both : d ? isDark : l ? isBright : neither)++;
			}
		}
		debugC(3, kDebugGraphics, "pyramid interior pass: %s: the hall's rows 0 to 109: %u pixels are picture %u's alone, %u picture %u's alone, %u both's, %u neither's",
		       what, isBright, kLitPicture, isDark, kDarkPicture, both, neither);
		expect(neither == 0 && (lit ? isDark == 0 && isBright > 0 : isBright == 0 && isDark > 0),
		       Common::String::format("%s: the hall isn't %s", what, lit ? "the lit one, picture 28" : "the dark one, picture 27"));
	};
	// The torch and the lit hall: both shown, the torch at label 1, or both
	// hidden, the torch never run, so its crackle was never played.
	const auto torch = [&](MmfwRoom &room, bool burns, const char *what) {
		debugC(3, kDebugGraphics, "pyramid interior pass: %s: the torch %s, label %d; the lit hall %s", what, room.isObjectShown(kTorch) ? "shown" : "hidden",
		       room.getAnimationLabel(kTorch), room.isObjectShown(kHall) ? "shown" : "hidden");
		expect(room.isObjectShown(kTorch) == burns && room.isObjectShown(kHall) == burns && room.getAnimationLabel(kTorch) == (burns ? 1 : 0),
		       Common::String(what) + (burns ? ": the torch and the lit hall aren't shown" : ": the torch or the lit hall is shown, or the torch ran"));
		hall(room, burns, what);
	};
	// Clickable @p index: its @p count click labels in turn, then the first.
	// The room has no tag 7, so no draw is taken.
	const auto clickable = [&](MmfwRoom &room, uint index, int count, const char *what) {
		for (int n = 0; n <= count; n++) {
			const int label = 2 + n % count;
			expect(clickOn(room, MmfwRoom::Region::kClickable, index, what).hasSuffix(Common::String::format("; label %d", label)),
			       Common::String::format("%s didn't play label %d", what, label));
			settle(room, what);
		}
	};
	// The idle timer, run until a tick's text has @p want.
	const auto idleUntil = [&](MmfwRoom &room, const char *what, const char *want) {
		ticks.clear();
		const uint32 kLimit = now + 61 * 60 * 1000;
		bool found = false;
		while (!found && ticks.size() < 60 && now < kLimit) {
			now += 10;
			room.update(now);
			drain(room, what);
			for (const Common::String &t : ticks)
				found = found || t.contains(want);
		}
		expect(found, Common::String::format("%s: no idle tick in 60 has \"%s\"", what, want));
		settle(room, what);
	};
	// A new player at @p level, by Sign In's Play and the Level scene.
	const auto newPlayer = [&](const char *name, uint32 level) {
		_scene = _previousScene = 0;
		changeScene(kSceneMainMenu);
		changeScene(kSceneSignIn);
		MmfwSignInScene signIn;
		MmfwLevelScene levelScene;
		Common::String sum;
		listGen2Players(players);
		bool made = signIn.load(*_scripts, *this, sum);
		if (made) {
			signIn.setPlayers(playerNames(players));
			_firstSignIn = false;
			for (const char *c = name; *c; c++) {
				uint32 id;
				if (signIn.mapCharacter(*c, id))
					signIn.edit(id);
			}
			const SignInPlay r = playSignIn(signIn, players, false);
			if (r.next >= 0)
				changeScene(r.next);
			made = r.created && _scene == kSceneLevel && levelScene.load(*_scripts, *this, sum);
		}
		if (made) {
			made = chooseLevel(levelScene, level).fault.empty();
			changeScene(MmfwLevelScene::kNextScene);
		}
		debugC(3, kDebugGraphics, "pyramid interior pass: %s clicks level %u: scene %d, previous %d, slot %d, level %u", _playerName.c_str(),
		       level, _scene, _previousScene, _playerSlot, _gameState.slots[MmfwMystery::kSlotLevel]);
		made = made && _scene == kSceneGameCenter && _playerSlot >= 0;
		expect(made, Common::String(name) + " isn't a new player at the Game Center");
		// Its arrival, which WP-157's pass plays, is taken as done.
		_gameState.marks[kSceneGameCenter] = 1;
		return made;
	};

	// 1. 16 after 15 without the ushabti: 184 and film 12 (flag 27), the hall
	// dark, and nothing where the torch would be. The gang, the carving, the
	// idle timer, the exits' strip; out to 15, 203.
	if (!newPlayer("interior", 0)) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	// The Pyramid Entrance's first arrival, which WP-171's pass plays, is
	// taken as done.
	_gameState.marks[kScenePyramidEntrance] = 1;
	{
		MmfwRoom room(*this, _gameState);
		if (!open(room, kScenePyramidInterior, kScenePyramidEntrance, "the hall, dark")) {
			finish();
			return;
		}
		entrance(room, 184, 184, 12, "the hall, dark");
		expect(_gameState.flags[kFlagArrived] == 1, "184 didn't set flag 27");
		torch(room, false, "the hall, dark");
		const Common::String none = clickAt(room, kTorchPlace, "where the torch would be");
		expect(none == "the background: nothing" && room.isQuiet(), "a click where the torch would be did something");
		for (uint a = 0; a < room.getAvatarCount(); a++) {
			const Common::String who = room.getAvatar(a).name;
			const Common::String answer = clickOn(room, MmfwRoom::Region::kAvatar, room.getAvatar(a).id, who.c_str());
			expect((answer.contains(" says ") || answer.contains("fidgets")) && !answer.contains("sequence"), who + " didn't answer");
			settle(room, who.c_str());
		}
		clickable(room, 0, 3, "the carving");
		idleUntil(room, "the idle timer, a line", " says ");
		idleUntil(room, "the idle timer, a sequence", ": sequence ");
		const int k = room.hitTest(kStrip);
		const int32 strip = k >= 0 ? room.getRegionTarget(room.getRegions()[k]) : -1;
		debugC(3, kDebugGraphics, "pyramid interior pass: (%d, %d), in the exits to %d and %d, is %s", kStrip.x, kStrip.y, kScenePyramidEntrance, kSceneServantsChamber,
		       room.describeClick(kStrip).c_str());
		expect(strip == kSceneServantsChamber, "the strip the exits share isn't the exit to 18's");
		leave(room, kScenePyramidEntrance, 203, 203, "the exit to 15");
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidEntrance, kScenePyramidInterior, "the Pyramid Entrance after 16")) {
			entrance(room, 180, 180, -1, "the Pyramid Entrance after 16");
			room.close();
			saveGen2Player();
		}
	}

	// 2. In again by 185; the exit to 18, 197 (flag 30), and the Servants
	// Chamber with Daphne, by its first entrance from 16.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kScenePyramidEntrance, "the hall again, from 15")) {
			entrance(room, 185, 185, -1, "the hall again, from 15");
			leave(room, kSceneServantsChamber, 197, 197, "the exit to 18");
			expect(_gameState.flags[30] == 1, "197 didn't set flag 30");
		}
	}
	const auto servants = [&](int32 first, int32 last, int32 outFirst, int32 outLast, uint avatars, const char *what) {
		MmfwRoom room(*this, _gameState);
		if (open(room, kSceneServantsChamber, kScenePyramidInterior, what)) {
			expect(room.getAvatarCount() == avatars, Common::String::format("%s: not %u avatars", what, avatars));
			entrance(room, first, last, -1, what);
			leave(room, kScenePyramidInterior, outFirst, outLast, "the Servants Chamber's exit to 16");
		}
	};
	servants(222, 222, 243, 244, 2, "the Servants Chamber with Daphne");

	// 3. In from 18, 201; the exit to 20, 199 (flag 29), and the main menu.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kSceneServantsChamber, "the hall from 18")) {
			entrance(room, 201, 201, -1, "the hall from 18");
			leaveForMenu(room, 199, "the exit to 20");
			expect(_gameState.flags[29] == 1, "199 didn't set flag 29");
		}
	}

	// 4. Item 7 given: the hall stays dark until it opens again. Then the
	// torch burns, and the frame is the lit hall's.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kSceneKingsChamber, "the hall from 20")) {
			entrance(room, 202, 202, -1, "the hall from 20");
			debugC(3, kDebugGraphics, "pyramid interior pass: item %d given: %s", kUshabti, room.giveItem(kUshabti).c_str());
			settle(room, "the ushabti given");
			torch(room, false, "the ushabti given");
			leave(room, kSceneServantsChamber, 198, 198, "the exit to 18 again");
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kSceneServantsChamber, "the hall, lit")) {
			entrance(room, 201, 201, -1, "the hall, lit");
			torch(room, true, "the hall, lit");

			// 5. The torch: 186, flag 78, film 11, and op 9 to 16 from 16.
			expect(clickAt(room, kTorchPlace, "the torch").contains("sequence 186"), "the torch didn't play 186");
			settle(room, "the torch");
			filmIs(11, "the torch");
			expect(_gameState.flags[kFlagLost] == 1 && !room.isObjectShown(kTorch) && room.isMusicOn() && room.getLeaveScene() == kScenePyramidInterior,
			       "186 didn't set flag 78, hide the torch and leave for 16 with the music on");
			room.close();
			saveGen2Player();
		}
	}

	// 6. Without Daphne: no entrance; the carving, the idle timer; they won't
	// leave by 15 (188); out to 18, 190 (flag 32).
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kScenePyramidInterior, "the hall without Daphne")) {
			entrance(room, -1, -1, -1, "the hall without Daphne");
			hall(room, false, "the hall without Daphne");
			clickable(room, 0, 3, "the carving without Daphne");
			ticks.clear();
			idleUntil(room, "the idle timer without Daphne", ": sequence ");
			expect(!ticks.empty() && playedOneOf(ticks.back(), 187, 189), "the idle sequence without Daphne isn't one of 187 to 189");
			expect(playedOneOf(clickOn(room, MmfwRoom::Region::kExit, kScenePyramidEntrance, "the exit to 15 without Daphne"), 188, 188),
			       "the exit to 15 without Daphne didn't play 188");
			settle(room, "the exit to 15 without Daphne");
			expect(room.getLeaveScene() < 0 && room.isQuiet(), "they left by 15 without Daphne");
			leave(room, kSceneServantsChamber, 190, 190, "the exit to 18 without Daphne");
			expect(_gameState.flags[32] == 1, "190 didn't set flag 32");
		}
	}
	servants(216, 217, 221, 221, 1, "the Servants Chamber without Daphne");
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kSceneServantsChamber, "the hall without Daphne, from 18")) {
			entrance(room, 201, 201, -1, "the hall without Daphne, from 18");
			leave(room, kSceneServantsChamber, 191, 191, "the exit to 18 again without Daphne");
		}
	}

	// 7. The exit to 20, 192 (flag 31), then 193.
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kSceneServantsChamber, "the hall without Daphne, for 20")) {
			entrance(room, 201, 201, -1, "the hall without Daphne, for 20");
			leaveForMenu(room, 192, "the exit to 20 without Daphne");
			expect(_gameState.flags[31] == 1, "192 didn't set flag 31");
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room, kScenePyramidInterior, kSceneKingsChamber, "the hall without Daphne, from 20")) {
			entrance(room, 202, 202, -1, "the hall without Daphne, from 20");
			leaveForMenu(room, 193, "the exit to 20 again without Daphne");
		}
	}

	// 8. The save read back.
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	debugC(3, kDebugGraphics, "pyramid interior pass: the save read back from slot %d: %s; mark 16 %u, %u items, flags 27 %u, 29 %u, 30 %u, 31 %u, 32 %u, 78 %u", slot,
	       err.empty() ? "read" : err.c_str(), back.marks[kScenePyramidInterior], back.set.size(), back.flags[27], back.flags[29], back.flags[30], back.flags[31],
	       back.flags[32], back.flags[kFlagLost]);
	expect(err.empty() && back.marks[kScenePyramidInterior] == 1 && Common::find(back.set.begin(), back.set.end(), (uint32)kUshabti) != back.set.end() &&
	       back.flags[27] == 1 && back.flags[29] == 1 && back.flags[30] == 1 && back.flags[31] == 1 && back.flags[32] == 1 && back.flags[kFlagLost] == 1,
	       "the save doesn't keep the room's mark, item 7 and the flags");
	expect(mouthsRight, "a line didn't show the rule's mouths");
	finish();
}

void TerraglyphEngine::runLabelStopCheck() {
	// What a label played by 0x4064F0 cuts (WP-173), after WP-172's pass, in
	// the Game Center at rest, silent, on a clock of its own, 10 ms a tick; a
	// new room for each part, so the idle timer never comes due. The gang but
	// Scooby: a label during label 20's sound, a line during it, and a label
	// during the line; then label 20 to its end, whose key 0 (0x4418A0) stops
	// nothing. Scooby: a label his class queues, and one it doesn't. The
	// toolbar: the Mystery Machine as the bar comes to rest; the snack box
	// refreshed during its shake, and the shake to its key 0. No player.
	const uint32 kNone = 0xFFFFFFFF;
	const uint32 kLine = 0x27100006; // HD.MMA 6, Fred's wrong item line
	const int16 kSoundLabel = 20, kOtherLabel = 4;
	uint failed = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "label stop pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	const auto finish = [&]() {
		_gameState.reset();
		debugC(3, kDebugGraphics, "label stop pass: closed, %u failed", failed);
	};
	const int roomObject = _scripts ? findGameCenterRoom() : -1;
	uint32 now = 0;
	const auto open = [&](MmfwRoom &room) {
		_gameState.reset();
		_gameState.marks[kSceneGameCenter] = 1;
		room.setSilent(true);
		Common::String summary;
		if (roomObject < 0 || !room.load(*_scripts, roomObject, kSceneGameCenter, summary)) {
			expect(false, "the Game Center isn't built");
			return false;
		}
		room.arrive(kSceneLevel, now);
		room.seedRandom(173);
		return true;
	};
	const auto run = [&](MmfwRoom &room, uint32 ms) {
		for (const uint32 until = now + ms; now < until;) {
			now += 10;
			room.update(now);
		}
	};
	const auto sound = [&](uint32 value) { return value == kNone ? Common::String("none") : describeResource(value, false); };
	// A channel's sound and the sprites before a label, for check() after it:
	// the sprites are still there until the next frame.
	struct Held {
		uint32 sound;
		Common::String sprites;
	};
	const auto hold = [](const MmfwAnimPlayer &player, uint channel) {
		Held h;
		h.sound = player.getChannelSound(channel);
		h.sprites = player.describeSprites();
		return h;
	};
	const auto check = [&](const MmfwAnimPlayer &player, uint channel, const Held &held, bool cut, const Common::String &what) {
		const uint32 before = held.sound, after = player.getChannelSound(channel);
		const bool kept = player.describeSprites() == held.sprites;
		debugC(3, kDebugGraphics, "label stop pass: %s: channel %u held %s, then %s; the sprites %s until the next frame", what.c_str(), channel,
		       sound(before).c_str(), sound(after).c_str(), kept ? "stay" : "change");
		expect(before != kNone && after == (cut ? kNone : before), what + (cut ? ": the sound wasn't stopped" : ": the sound was stopped"));
		expect(kept, what + ": the sprites changed before the next frame");
	};

	for (int32 id = 2; id <= 5; id++) {
		MmfwRoom room(*this, _gameState);
		if (!open(room))
			break;
		const int k = room.findAvatar(id);
		if (k < 0) {
			expect(false, Common::String::format("avatar %d isn't in the Game Center", id));
			continue;
		}
		const MmfwRoom::Avatar &a = room.getAvatar(k);
		run(room, 100);
		room.playLabel(id, kSoundLabel, now);
		run(room, 600);
		const Held atLabel = hold(*a.player, 0);
		room.playLabel(id, kOtherLabel, now);
		check(*a.player, 0, atLabel, true, a.name + ", a label");
		room.playLabel(id, kSoundLabel, now);
		run(room, 600);
		MmfwScripts::Resource line;
		line.value = kLine;
		const Held atLine = hold(*a.player, 0);
		room.say(id, line, now);
		check(*a.player, 0, atLine, true, a.name + ", a line");
		run(room, 300);
		const bool talked = a.talking;
		room.playLabel(id, kSoundLabel, now);
		debugC(3, kDebugGraphics, "label stop pass: %s, a label 300 ms into the line: talking %d, then %d", a.name.c_str(), talked, a.talking);
		expect(talked && !a.talking, a.name + ": the label didn't cut the line");
		// Label 20 to its end: key 0 sends it to rest by 0x4064C0.
		for (const uint32 limit = now + 3200; now < limit && a.player->getLabel() != a.restLabel;)
			run(room, 10);
		debugC(3, kDebugGraphics, "label stop pass: %s, label %d to its end: label %d, channel 0 given %s", a.name.c_str(), kSoundLabel, a.player->getLabel(),
		       sound(a.player->getChannelSound(0)).c_str());
		expect(a.player->getLabel() == a.restLabel && a.player->getChannelSound(0) != kNone, a.name + ": key 0's return to rest stopped the channel");
		room.close();
	}
	{
		MmfwRoom room(*this, _gameState);
		const int k = open(room) ? room.findAvatar(1) : -1;
		expect(k >= 0, "Scooby isn't in the Game Center");
		if (k >= 0) {
			const MmfwRoom::Avatar &a = room.getAvatar(k);
			run(room, 100);
			room.playLabel(1, 3, now);
			run(room, 1000);
			const Held atQueued = hold(*a.player, 0);
			room.playLabel(1, 71, now);
			check(*a.player, 0, atQueued, false, a.name + ", label 71, which the game queues");
			const Held atUnqueued = hold(*a.player, 0);
			room.playLabel(1, 74, now);
			check(*a.player, 0, atUnqueued, true, a.name + ", label 74, which it doesn't");
			room.close();
		}
	}
	{
		MmfwRoom room(*this, _gameState);
		if (open(room) && room.getVan() && room.getSnackBox()) {
			// Op 10 with the bar shut: it opens, then the box shakes.
			run(room, 100);
			room.showSnackBox();
			run(room, 500);
			const uint32 driving = room.getVan()->getChannelSound(1);
			for (const uint32 limit = now + 3000; now < limit && room.isToolbarMoving();)
				run(room, 10);
			const uint32 parked = room.getVan()->getChannelSound(1);
			debugC(3, kDebugGraphics, "label stop pass: the Mystery Machine: channel 1 held %s as the bar slid, then %s", sound(driving).c_str(), sound(parked).c_str());
			expect(room.isToolbarOpen() && driving != kNone && parked == kNone, "the bar's rest didn't stop the Mystery Machine's channel");
			run(room, 300);
			const Held atRefresh = hold(*room.getSnackBox(), 1);
			room.refreshToolbar();
			check(*room.getSnackBox(), 1, atRefresh, true, "the snack box, a refresh during its shake");
			run(room, 100);
			room.showSnackBox();
			run(room, 300);
			const uint32 shaking = room.getSnackBox()->getChannelSound(1);
			run(room, 900);
			const uint32 still = room.getSnackBox()->getChannelSound(1);
			debugC(3, kDebugGraphics, "label stop pass: the snack box: channel 1 held %s in the shake, then %s after its key 0; the box is %s, label %d",
			       sound(shaking).c_str(), sound(still).c_str(), room.isSnackBoxShown() ? "shown" : "hidden", room.getSnackBox()->getLabel());
			expect(shaking != kNone && still == kNone && room.isSnackBoxShown() && room.getSnackBox()->getLabel() == 231, "the shake's key 0 didn't stop its channel");
			room.close();
		} else {
			expect(false, "the Game Center has no toolbar");
		}
	}
	finish();
}

void TerraglyphEngine::runGameCenterCheck() {
	// The Game Center with no window (WP-157): a new player's level click
	// opens scene 12, and the first arrival runs on a clock of its own: each
	// step logged by the player, each wait with the screen's MD5, each line's
	// mouths against the rule's over the whole sound. The visit is saved and
	// read back. Then a second visit from Sign In, with no sequence, and two
	// from scene 21 (pre-flight F2): its first entrance, then one of the
	// others. The players are saves in the self-test's own save folder, which
	// must start empty; each one made is deleted.
	uint failed = 0, visits = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "game center: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "game center: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "game center: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "game center: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "game center: closed, %u visits, %u failed", visits, failed);
	};

	// 1. A new player: Sign In's Play opens scene 3, and Spooky opens scene 12.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	MmfwLevelScene level;
	Common::String sum;
	bool opened = signIn.load(*_scripts, *this, sum);
	if (opened) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "visitor"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		const SignInPlay r = playSignIn(signIn, players, false);
		if (r.next >= 0)
			changeScene(r.next);
		opened = r.created && _scene == kSceneLevel && level.load(*_scripts, *this, sum);
	}
	if (opened) {
		const MmfwMystery::Result m = chooseLevel(level, 0);
		opened = m.fault.empty();
		changeScene(MmfwLevelScene::kNextScene);
	}
	debugC(3, kDebugGraphics, "game center: %s clicks spooky: scene %d, previous %d, slot %d", _playerName.empty() ? "nobody" : _playerName.c_str(),
	       _scene, _previousScene, _playerSlot);
	expect(opened && _scene == kSceneGameCenter && _previousScene == kSceneLevel, "a new player's level click didn't open scene 12");
	if (!opened) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	const int roomObject = findGameCenterRoom();

	struct Visit {
		bool built = false;
		bool done = false;
		bool first = false;
		int32 sequence = -1;
		int mode = -1, pick = -1;
		uint32 endedAt = 0;
		Common::Array<MmfwRoom::ShownFilm> films;
		Common::Array<MmfwRoom::SaidLine> said;
	};
	// A visit after @p previous: the room built silently and its arrival run
	// on its own clock, 10 ms a tick, until nothing plays.
	const auto visit = [&](int previous, const char *what) {
		Visit v;
		visits++;
		MmfwRoom room(*this, _gameState);
		room.setSilent(true);
		Common::String summary;
		if (!room.load(*_scripts, roomObject, kSceneGameCenter, summary)) {
			debugC(3, kDebugGraphics, "game center: %s: FAIL, not built", what);
			return v;
		}
		v.built = true;
		Graphics::ManagedSurface frame;
		room.compose(frame);
		debugC(3, kDebugGraphics, "game center: %s: %s; screen md5 %s", what, summary.c_str(), hashRgba(frame.rawSurface()).c_str());
		uint32 now = 0;
		const Common::String chose = room.arrive(previous, now);
		v.first = room.wasFirstArrival();
		v.sequence = room.getArrivalSequence();
		v.mode = room.getEntranceMode();
		v.pick = room.getEntrancePick();
		debugC(3, kDebugGraphics, "game center: %s: after scene %d, %s", what, previous, chose.c_str());
		const uint32 kLimit = 30 * 60 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		const auto report = [&]() {
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait)) {
				room.compose(frame);
				debugC(3, kDebugGraphics, "game center: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, hashRgba(frame.rawSurface()).c_str());
			}
			lastStep = s.getStep();
			lastWait = wait;
			for (const MmfwRoom::ShownFilm &f : room.takeFilms()) {
				debugC(3, kDebugGraphics, "game center: %s: %s", what, describeFilm(f).c_str());
				v.films.push_back(f);
			}
			for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
				debugC(3, kDebugGraphics, "game center: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(),
				       l.probe.hasSuffix(" " + l.shown) ? "the same" : "different");
				v.said.push_back(l);
			}
		};
		report();
		while (room.isBusy() && now < kLimit) {
			now += 10;
			room.update(now);
			report();
		}
		v.done = !room.isBusy();
		v.endedAt = now;
		room.compose(frame);
		uint skipped = 0;
		for (const MmfwRoom::ShownFilm &f : v.films)
			skipped += f.frames == 0;
		debugC(3, kDebugGraphics, "game center: %s: %s at %u ms, %u films skipped, %u lines; screen md5 %s", what,
		       v.done ? "the arrival done" : "FAIL, the arrival still playing", now, skipped, v.said.size(), hashRgba(frame.rawSurface()).c_str());
		room.close();
		return v;
	};
	const auto saidRight = [&](const Visit &v) {
		bool ok = true;
		for (const MmfwRoom::SaidLine &l : v.said)
			ok = ok && !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
		return ok;
	};
	const auto readBack = [&](const char *what, uint flag) {
		saveGen2Player();
		MmfwGameState back;
		const Common::String err = readGen2Save(slot, back);
		const bool same = err.empty() && back.marks[kSceneGameCenter] == _gameState.marks[kSceneGameCenter] &&
		                  memcmp(back.flags, _gameState.flags, MmfwGameState::kFlags) == 0;
		debugC(3, kDebugGraphics, "game center: %s: the save read back from slot %d: %s; mark %u, flag %u is %u", what, slot,
		       !err.empty() ? err.c_str() : same ? "the mark and flags the same" : "the mark or flags differ", err.empty() ? back.marks[kSceneGameCenter] : 0,
		       flag, err.empty() ? back.flags[flag] : 0);
		return same && back.marks[kSceneGameCenter] == 1;
	};

	// 2. The first visit: the first arrival, its six films (WP-161), Fred's
	// and Shaggy's lines with their mouths; then the mark, saved.
	const Visit first = visit(_previousScene, "first visit");
	expect(first.built && first.first && first.sequence == 50, "the first visit didn't play the first arrival, sequence 50");
	expect(first.done, "the first arrival didn't end");
	bool filmsRight = first.films.size() == 6;
	for (const MmfwRoom::ShownFilm &f : first.films)
		filmsRight = filmsRight && filmRight(f);
	expect(filmsRight, Common::String::format("the first arrival's 6 films didn't each play to the end (%u shown)", first.films.size()));
	expect(first.said.size() == 2 && saidRight(first), "the first arrival's two lines didn't show the rule's mouths");
	expect(readBack("first visit", 0), "the first visit's mark isn't in the save");

	// 3. Again from Sign In (5): no first arrival, and no entrance from 5.
	_previousScene = kSceneSignIn;
	const Visit again = visit(kSceneSignIn, "from sign in");
	expect(again.built && !again.first && again.sequence < 0, "a second visit from Sign In played a sequence");

	// 4. From scene 21 (pre-flight F2): its first entrance, then another.
	_previousScene = 21;
	const Visit from21 = visit(21, "from scene 21");
	expect(from21.built && !from21.first && from21.mode == 0 && from21.pick == 0 && from21.sequence >= 0 && from21.done,
	       "the first entrance from scene 21 isn't its first sequence");
	expect(saidRight(from21), "an entrance's line didn't show the rule's mouths");
	const Visit next21 = visit(21, "from scene 21 again");
	expect(next21.built && next21.mode == 1 && next21.pick >= 1 && next21.sequence >= 0 && next21.done,
	       "the second entrance from scene 21 isn't one of the others");
	expect(saidRight(next21), "an entrance's line didn't show the rule's mouths");
	expect(readBack("from scene 21", 9), "the visits' flags aren't in the save");
	finish();
}

void TerraglyphEngine::runGameCenterClicksCheck() {
	// The Game Center's clicks with no window (WP-158), after WP-157's pass,
	// on a clock of its own, 10 ms a tick, the room's generator seeded with
	// kSeed. A new player, its Game Center mark set, so the room opens at
	// rest. Each avatar and clickable clicked twice; the ushabti, then where
	// it was; the exits to 34, 14 and 34 with flag 5 at 0; the exit to 21,
	// then D1's save read back; the room opened again; the exit to 21 again.
	// The idle timer's ticks run in a room of their own, from kSeed, so
	// tools/Get-MmfwScript.ps1 -Idle <kSeed>,<kTicks> prints the same picks.
	// Each player made is deleted; the save folder must start empty.
	const int32 kSeed = 147;
	const uint kTicks = 10;
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "game center clicks: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "game center clicks: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "game center clicks: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "game center clicks: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "game center clicks: closed, %u clicks, %u failed", clicks, failed);
	};

	// 1. A new player, made as Sign In's Play makes one, its mark for the
	// Game Center set.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "clicker"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		made = playSignIn(signIn, players, false).created;
	}
	expect(made && _playerSlot >= 0, "no new player");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	_gameState.marks[kSceneGameCenter] = 1;
	_scene = kSceneGameCenter;
	_previousScene = kSceneLevel;
	const int roomObject = findGameCenterRoom();

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	// Open a room after @p previous, silent, at rest once its arrival ends.
	const auto open = [&](MmfwRoom &room, int previous, const char *what) {
		room.setSilent(true);
		Common::String summary;
		if (!room.load(*_scripts, roomObject, kSceneGameCenter, summary)) {
			debugC(3, kDebugGraphics, "game center clicks: %s: FAIL, not built", what);
			return false;
		}
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(kSeed);
		room.compose(frame);
		debugC(3, kDebugGraphics, "game center clicks: %s at %u ms: %s; after scene %d, %s; screen md5 %s", what, now, summary.c_str(), previous,
		       chose.c_str(), hashRgba(frame.rawSurface()).c_str());
		return true;
	};
	// Run the clock until the room is quiet: each sequence's waits with the
	// screen's MD5, each line's mouths against the rule's.
	bool mouthsRight = true;
	const auto settle = [&](MmfwRoom &room, const char *what) {
		const uint32 kLimit = now + 120 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		do {
			now += 10;
			room.update(now);
			for (const Common::String &s : room.takeStarted())
				debugC(3, kDebugGraphics, "game center clicks: %s: sequence %s started at %u ms", what, s.c_str(), now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait)) {
				room.compose(frame);
				debugC(3, kDebugGraphics, "game center clicks: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, hashRgba(frame.rawSurface()).c_str());
			}
			lastStep = s.getStep();
			lastWait = wait;
			for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
				const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
				mouthsRight = mouthsRight && same;
				debugC(3, kDebugGraphics, "game center clicks: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
			}
			for (const Common::String &t : room.takeIdleTicks())
				debugC(3, kDebugGraphics, "game center clicks: %s: %s at %u ms", what, t.c_str(), now);
		} while (!room.isQuiet() && room.getMode() != MmfwRoom::kModeLeave && now < kLimit);
		room.compose(frame);
		debugC(3, kDebugGraphics, "game center clicks: %s: %s at %u ms, screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       room.isQuiet() ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, hashRgba(frame.rawSurface()).c_str());
		return room.isQuiet() || room.getMode() == MmfwRoom::kModeLeave;
	};
	// Click the region of @p kind whose index (or exit scene, or ID) is @p which.
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int which, const char *what, Common::Point *at) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			if (regions[k].kind != kind || regions[k].index != which)
				continue;
			Common::Point p;
			if (!room.findPoint(k, p))
				break;
			if (at)
				*at = p;
			clicks++;
			const Common::String did = room.click(p, now);
			debugC(3, kDebugGraphics, "game center clicks: click %u, %s, at (%d, %d), %u ms: %s", clicks, what, p.x, p.y, now, did.c_str());
			return did;
		}
		debugC(3, kDebugGraphics, "game center clicks: FAIL, %s: no region to click", what);
		failed++;
		return Common::String();
	};
	const auto findExit = [&](MmfwRoom &room, int scene) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			if (regions[k].kind == MmfwRoom::Region::kExit && room.getRegionTarget(regions[k]) == scene)
				return regions[k].index;
		}
		return -1;
	};

	MmfwRoom room(*this, _gameState);
	if (!open(room, kSceneLevel, "the room")) {
		failed++;
		finish();
		return;
	}
	expect(room.getMode() == MmfwRoom::kModeNormal && room.getArrivalSequence() < 0, "the room didn't open at rest");
	expect(settle(room, "the room"), "the room didn't come to rest");

	// 2. Each avatar twice: its answer (0x42FBF0).
	for (uint a = 0; a < room.getAvatarCount(); a++) {
		for (uint n = 0; n < 2; n++) {
			const Common::String did = clickOn(room, MmfwRoom::Region::kAvatar, a, room.getAvatar(a).name.c_str(), nullptr);
			expect(did.contains("fidgets, label") || did.contains(" says "), room.getAvatar(a).name + " didn't answer");
			expect(settle(room, room.getAvatar(a).name.c_str()), room.getAvatar(a).name + "'s answer didn't end");
		}
	}
	expect(mouthsRight, "an avatar's line didn't show the rule's mouths");

	// 3. Each clickable twice: its labels from 2, in turn (0x431CF0).
	for (uint c = 0; c < room.getClickableCount(); c++) {
		for (uint n = 0; n < 2; n++) {
			const int16 label = room.getNextClickLabel(c);
			const Common::String did = clickOn(room, MmfwRoom::Region::kClickable, c, "a clickable", nullptr);
			expect(label == (int16)(2 + n) && did.hasSuffix(Common::String::format("; label %d", 2 + n)), Common::String::format("clickable %u didn't play label %d", c, 2 + n));
			expect(settle(room, "a clickable"), "a clickable's label didn't end");
			expect(room.getClickableLabel(c) == 1, Common::String::format("clickable %u didn't go back to its rest label 1", c));
		}
	}

	// 4. The ushabti (picture 5): sequence 64, item 7, 5 and 35 hidden, flag
	// 87; then a click where it was.
	int picture = -1;
	for (uint k = 0; k < room.getRegions().size(); k++) {
		const MmfwRoom::Region &r = room.getRegions()[k];
		if (r.kind == MmfwRoom::Region::kPicture && room.getRegionTarget(r) == 5)
			picture = r.index;
	}
	Common::Point where;
	const Common::String grab = clickOn(room, MmfwRoom::Region::kPicture, picture, "the ushabti", &where);
	expect(grab.contains("sequence 64"), "the ushabti didn't play sequence 64");
	settle(room, "the ushabti");
	const bool hasItem = Common::find(_gameState.set.begin(), _gameState.set.end(), 7u) != _gameState.set.end();
	debugC(3, kDebugGraphics, "game center clicks: the ushabti: item 7 %s, picture 5 %s, animation 35 %s, flag 87 is %u", hasItem ? "held" : "not held",
	       room.isObjectShown(5) ? "shown" : "hidden", room.isObjectShown(35) ? "shown" : "hidden", _gameState.flags[87]);
	expect(hasItem && !room.isObjectShown(5) && !room.isObjectShown(35) && _gameState.flags[87] == 1, "the ushabti isn't taken");
	clicks++;
	const Common::String after = room.click(where, now);
	debugC(3, kDebugGraphics, "game center clicks: click %u, where the ushabti was, at (%d, %d), %u ms: %s", clicks, where.x, where.y, now, after.c_str());
	expect(!after.contains("picture 5") && !after.contains("animation 35"), "a click where the ushabti was still reaches it");
	settle(room, "where the ushabti was");

	// 5. The exits to 34, 14 and 34, flag 5 at 0: 75, 76, 77, the room stays.
	static const int kSnackExits[] = { 34, 14, 34 };
	static const int32 kSnacks[] = { 75, 76, 77 };
	for (uint k = 0; k < ARRAYSIZE(kSnackExits); k++) {
		const Common::String did = clickOn(room, MmfwRoom::Region::kExit, findExit(room, kSnackExits[k]), "an exit", nullptr);
		expect(did.contains(Common::String::format("sequence %d; the room stays", kSnacks[k])),
		       Common::String::format("the exit to %d didn't play %d", kSnackExits[k], kSnacks[k]));
		settle(room, "a Scooby Snack line");
		expect(room.getMode() == MmfwRoom::kModeNormal, "the room didn't stay after a Scooby Snack line");
	}

	// 6. The idle timer in a room of its own, from kSeed: its ticks are what
	// -Idle prints.
	{
		MmfwRoom idle(*this, _gameState);
		if (open(idle, kSceneLevel, "the idle room")) {
			uint ticks = 0;
			const uint32 kLimit = now + 10 * 60 * 1000;
			while (ticks < kTicks && now < kLimit) {
				now += 10;
				idle.update(now);
				for (const Common::String &t : idle.takeIdleTicks()) {
					ticks++;
					idle.compose(frame);
					debugC(3, kDebugGraphics, "game center clicks: %s at %u ms, screen md5 %s", t.c_str(), now, hashRgba(frame.rawSurface()).c_str());
				}
				for (const Common::String &s : idle.takeStarted())
					debugC(3, kDebugGraphics, "game center clicks: the idle room: sequence %s started at %u ms", s.c_str(), now);
				for (const MmfwRoom::SaidLine &l : idle.takeSaidLines()) {
					const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
					mouthsRight = mouthsRight && same;
					debugC(3, kDebugGraphics, "game center clicks: the idle room: %s; shown %s, %s", l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
				}
			}
			expect(ticks == kTicks, Common::String::format("%u idle ticks, not %u", ticks, kTicks));
			expect(mouthsRight, "an idle line didn't show the rule's mouths");
			idle.close();
		} else {
			failed++;
		}
	}

	// 7. The exit to 21: sequence 65 the first time (flag 7), then D1.
	const Common::String to21 = clickOn(room, MmfwRoom::Region::kExit, findExit(room, 21), "the exit to 21", nullptr);
	expect(to21.contains("the first time (flag 7)") && to21.contains("sequence 65"), "the first exit to 21 isn't sequence 65");
	settle(room, "the exit to 21");
	expect(room.getLeaveScene() == 21 && _gameState.flags[7] == 1, "the exit to 21 didn't leave for scene 21");
	room.close();
	saveGen2Player();
	if (isSceneBuilt(kSceneTown))
		debugC(3, kDebugGraphics, "game center clicks: D1: scene 21 is built (WP-168), so the Town would open, %s signed in", _playerName.c_str());
	else
		debugC(3, kDebugGraphics, "game center clicks: D1: scene 21 isn't built, so the main menu would come back, %s signed in", _playerName.c_str());

	// 8. The save read back: the mark, item 7, flags 7 and 87.
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	const bool item = err.empty() && Common::find(back.set.begin(), back.set.end(), 7u) != back.set.end();
	debugC(3, kDebugGraphics, "game center clicks: the save read back from slot %d: %s; mark %u, items %u, item 7 %s, flag 7 is %u, flag 87 is %u", slot,
	       err.empty() ? "read" : err.c_str(), err.empty() ? back.marks[kSceneGameCenter] : 0, err.empty() ? back.set.size() : 0,
	       item ? "held" : "not held", err.empty() ? back.flags[7] : 0, err.empty() ? back.flags[87] : 0);
	expect(err.empty() && back.marks[kSceneGameCenter] == 1 && item && back.flags[7] == 1 && back.flags[87] == 1, "the save lacks the mark, item 7 or flag 7 or 87");

	// 9. The room again, from Sign In, as Play brings the player back: the
	// startup pool hides the ushabti.
	MmfwRoom again(*this, _gameState);
	if (open(again, kSceneSignIn, "the room again")) {
		expect(!again.isObjectShown(5) && !again.isObjectShown(35), "the startup pool didn't hide the ushabti");
		// 10. The exit to 21 again: one of the others, 66 to 68.
		const Common::String to21b = clickOn(again, MmfwRoom::Region::kExit, findExit(again, 21), "the exit to 21 again", nullptr);
		expect(to21b.contains("again (flag 7 set)") && (to21b.contains("sequence 66") || to21b.contains("sequence 67") || to21b.contains("sequence 68")),
		       "the second exit to 21 isn't one of 66 to 68");
		settle(again, "the exit to 21 again");
		expect(again.getLeaveScene() == 21, "the second exit to 21 didn't leave");
		again.close();
	} else {
		failed++;
	}
	finish();
}

void TerraglyphEngine::runToolbarCheck() {
	// The Game Center's toolbar with no window (WP-159), after WP-158's pass,
	// on a clock of its own, 10 ms a tick, the room's generator seeded with
	// kSeed. A new player, its Game Center mark set, so the room opens at
	// rest. The Mystery Machine; the ushabti into the first slot, then used
	// on Fred, the beetle, the exit to 34 and the toolbar; the snack box with
	// none, twice; help on each exit and gang member; the Diary (D1; Suspects
	// and Clues, which WP-160 built, is in its own pass); two snacks, to Fred and to Scooby; the exit to 34; the
	// room again, its main menu button, and the save read back. Each player
	// made is deleted; the save folder must start empty.
	const int32 kSeed = 159;
	uint failed = 0, clicks = 0;
	const auto expect = [&failed](bool ok, const Common::String &what) {
		if (!ok) {
			debugC(3, kDebugGraphics, "toolbar pass: FAIL, %s", what.c_str());
			failed++;
		}
	};
	if (!_scripts) {
		debugC(3, kDebugGraphics, "toolbar pass: FAIL, no scripts");
		return;
	}
	Common::Array<Gen2Player> players;
	listGen2Players(players);
	if (!players.empty()) {
		debugC(3, kDebugGraphics, "toolbar pass: FAIL, the save folder already holds %u players; the pass needs an empty one", players.size());
		return;
	}
	const bool wasFirst = _firstSignIn;
	const auto finish = [&]() {
		listGen2Players(players);
		for (const Gen2Player &p : players) {
			debugC(3, kDebugGraphics, "toolbar pass: delete %s, slot %d", p.name.c_str(), p.slot);
			deletePlayer(p.slot);
		}
		_firstSignIn = wasFirst;
		_gameState.reset();
		debugC(3, kDebugGraphics, "toolbar pass: closed, %u clicks, %u failed", clicks, failed);
	};

	// 1. A new player, made as Sign In's Play makes one, its mark for the
	// Game Center set.
	_scene = _previousScene = 0;
	changeScene(kSceneMainMenu);
	changeScene(kSceneSignIn);
	MmfwSignInScene signIn;
	Common::String sum;
	bool made = signIn.load(*_scripts, *this, sum);
	if (made) {
		signIn.setPlayers(playerNames(players));
		_firstSignIn = false;
		for (const char *c = "toolbar"; *c; c++) {
			uint32 id;
			if (signIn.mapCharacter(*c, id))
				signIn.edit(id);
		}
		made = playSignIn(signIn, players, false).created;
	}
	expect(made && _playerSlot >= 0, "no new player");
	if (!made || _playerSlot < 0) {
		finish();
		return;
	}
	const int slot = _playerSlot;
	_gameState.marks[kSceneGameCenter] = 1;
	_scene = kSceneGameCenter;
	_previousScene = kSceneLevel;
	const int roomObject = findGameCenterRoom();

	uint32 now = 0;
	Graphics::ManagedSurface frame;
	const auto screen = [&](MmfwRoom &room) {
		room.compose(frame);
		return hashRgba(frame.rawSurface());
	};
	const auto open = [&](MmfwRoom &room, int previous, const char *what) {
		room.setSilent(true);
		Common::String summary;
		if (!room.load(*_scripts, roomObject, kSceneGameCenter, summary)) {
			debugC(3, kDebugGraphics, "toolbar pass: %s: FAIL, not built", what);
			return false;
		}
		const Common::String chose = room.arrive(previous, now);
		room.seedRandom(kSeed);
		debugC(3, kDebugGraphics, "toolbar pass: %s at %u ms: %s; after scene %d, %s; screen md5 %s", what, now, summary.c_str(), previous, chose.c_str(),
		       screen(room).c_str());
		return true;
	};
	// Run the clock until the room is quiet and the toolbar still: each
	// sequence's waits with the screen's MD5, each line's mouths against the
	// rule's.
	bool mouthsRight = true;
	const auto settle = [&](MmfwRoom &room, const char *what) {
		const uint32 kLimit = now + 120 * 1000;
		uint lastStep = 0xFFFFFFFF;
		Common::String lastWait;
		do {
			now += 10;
			room.update(now);
			for (const Common::String &s : room.takeStarted())
				debugC(3, kDebugGraphics, "toolbar pass: %s: sequence %s started at %u ms", what, s.c_str(), now);
			const MmfwSequencePlayer &s = room.getSequence();
			const Common::String wait = s.isRunning() ? s.getWait() : Common::String();
			if (!wait.empty() && (s.getStep() != lastStep || wait != lastWait))
				debugC(3, kDebugGraphics, "toolbar pass: %s: %s, step %u of %u waits for the %s at %u ms, screen md5 %s", what, s.getName().c_str(),
				       s.getStep(), s.getStepCount(), wait.c_str(), now, screen(room).c_str());
			lastStep = s.getStep();
			lastWait = wait;
			for (const MmfwRoom::SaidLine &l : room.takeSaidLines()) {
				const bool same = !l.shown.empty() && l.probe.hasSuffix(" " + l.shown);
				mouthsRight = mouthsRight && same;
				debugC(3, kDebugGraphics, "toolbar pass: %s: %s; shown %s, %s", what, l.probe.c_str(), l.shown.c_str(), same ? "the same" : "different");
			}
			room.takeIdleTicks();
		} while ((!room.isQuiet() || room.isToolbarMoving()) && room.getMode() != MmfwRoom::kModeLeave && now < kLimit);
		const bool rest = (room.isQuiet() && !room.isToolbarMoving()) || room.getMode() == MmfwRoom::kModeLeave;
		debugC(3, kDebugGraphics, "toolbar pass: %s: %s at %u ms, the toolbar %s at x %d, screen md5 %s", what,
		       room.getMode() == MmfwRoom::kModeLeave ? Common::String::format("leaving for scene %d", room.getLeaveScene()).c_str() :
		       rest ? "at rest" : ("FAIL, still playing: " + room.describeUnquiet()).c_str(),
		       now, room.isToolbarOpen() ? "open" : "shut", room.getToolbarX(), screen(room).c_str());
		return rest;
	};
	// Click the region of @p kind whose index (or ID) is @p which.
	const auto clickOn = [&](MmfwRoom &room, MmfwRoom::Region::Kind kind, int which, const Common::String &what) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			if (regions[k].kind != kind || regions[k].index != which)
				continue;
			Common::Point p;
			if (!room.findPoint(k, p))
				break;
			clicks++;
			const uint32 cursor = room.getCursorAt(p);
			const Common::String did = room.click(p, now);
			debugC(3, kDebugGraphics, "toolbar pass: click %u, %s, at (%d, %d), cursor %u, %u ms: %s", clicks, what.c_str(), p.x, p.y, cursor, now, did.c_str());
			return did;
		}
		debugC(3, kDebugGraphics, "toolbar pass: FAIL, %s: no region to click", what.c_str());
		failed++;
		return Common::String();
	};
	const auto button = [&](MmfwRoom &room, int32 id, const char *what) {
		return clickOn(room, MmfwRoom::Region::kToolbar, id, what);
	};
	const auto findExit = [&](MmfwRoom &room, int scene) {
		for (const MmfwRoom::Region &r : room.getRegions()) {
			if (r.kind == MmfwRoom::Region::kExit && room.getRegionTarget(r) == scene)
				return r.index;
		}
		return -1;
	};
	const auto findAvatar = [&](MmfwRoom &room, const char *name) {
		for (uint a = 0; a < room.getAvatarCount(); a++) {
			if (room.getAvatar(a).name.hasPrefix(name))
				return (int)a;
		}
		return -1;
	};
	const auto findClickable = [&](MmfwRoom &room, const char *name) {
		const Common::Array<MmfwRoom::Region> &regions = room.getRegions();
		for (uint k = 0; k < regions.size(); k++) {
			Common::Point p;
			if (regions[k].kind == MmfwRoom::Region::kClickable && room.findPoint(k, p) && room.describeClick(p).contains(name))
				return regions[k].index;
		}
		return -1;
	};
	const auto open1 = [&](MmfwRoom &room, const char *what) {
		if (room.isToolbarOpen())
			return;
		button(room, MmfwRoom::kIdMysteryMachine, what);
		settle(room, what);
	};

	MmfwRoom room(*this, _gameState);
	if (!open(room, kSceneLevel, "the room")) {
		failed++;
		finish();
		return;
	}
	expect(room.hasToolbar() && !room.isToolbarOpen() && room.getToolbarX() == -520, "the room has no toolbar shut at -520");
	expect(room.getScrappy() != nullptr, "the toolbar has no Scrappy");
	expect(settle(room, "the room"), "the room didn't come to rest");

	// 2. The Mystery Machine opens the toolbar, then shuts it.
	const Common::String opens = button(room, MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
	expect(opens.contains("so it opens"), "the Mystery Machine didn't open the toolbar");
	settle(room, "the toolbar opening");
	expect(room.isToolbarOpen(), "the toolbar isn't open");
	const Common::String shuts = button(room, MmfwRoom::kIdMysteryMachine, "the Mystery Machine");
	expect(shuts.contains("so it shuts"), "the Mystery Machine didn't shut the toolbar");
	settle(room, "the toolbar shutting");
	expect(!room.isToolbarOpen() && room.getToolbarX() == -520, "the toolbar isn't shut at -520");

	// 3. The ushabti: op 7's item 7 opens the toolbar into the first slot.
	int picture = -1;
	for (const MmfwRoom::Region &r : room.getRegions()) {
		if (r.kind == MmfwRoom::Region::kPicture && room.getRegionTarget(r) == 5)
			picture = r.index;
	}
	const Common::String grab = clickOn(room, MmfwRoom::Region::kPicture, picture, "the ushabti");
	expect(grab.contains("sequence 64"), "the ushabti didn't play sequence 64");
	settle(room, "the ushabti");
	debugC(3, kDebugGraphics, "toolbar pass: the ushabti: slots %d %d %d %d, the toolbar %s", room.getSlotItem(0), room.getSlotItem(1), room.getSlotItem(2),
	       room.getSlotItem(3), room.isToolbarOpen() ? "open" : "shut");
	expect(room.getSlotItem(0) == 7 && room.isToolbarOpen(), "item 7 isn't in the first slot of an open toolbar");

	// 4. Item 7 on Fred, the beetle, the exit to 34 and the toolbar: tag
	// 12's four lines in turn, the item back each time.
	const int fred = findAvatar(room, "fred"), scooby = findAvatar(room, "scooby");
	const int beetle = findClickable(room, "GCclickBeetle");
	struct Use {
		MmfwRoom::Region::Kind kind;
		int which;
		const char *what;
	};
	const Use uses[] = { { MmfwRoom::Region::kAvatar, fred, "item 7 on Fred" },
	                     { MmfwRoom::Region::kClickable, beetle, "item 7 on the beetle" },
	                     { MmfwRoom::Region::kExit, findExit(room, 34), "item 7 on the exit to 34" },
	                     { MmfwRoom::Region::kToolbar, MmfwRoom::kIdSnackBox, "item 7 on the toolbar's snack box" } };
	for (uint u = 0; u < ARRAYSIZE(uses); u++) {
		const Common::String up = button(room, MmfwRoom::kIdSlot0, "the first slot");
		expect(up.contains("item 7 picked up") && room.getHeldItem() == 7 && room.getSlotItem(0) == MmfwRoom::kNoItem &&
		       room.getCursorAt(Common::Point(320, 240)) == 145, "item 7 isn't held as cursor 145 with its slot empty");
		const Common::String used = clickOn(room, uses[u].kind, uses[u].which, uses[u].what);
		expect(used.contains(Common::String::format("tag 12's line %u: ", u)), Common::String::format("%s didn't say tag 12's line %u", uses[u].what, u));
		settle(room, uses[u].what);
		expect(room.getMode() == MmfwRoom::kModeNormal && room.getSlotItem(0) == 7, Common::String(uses[u].what) + ": item 7 didn't go back");
	}
	expect(mouthsRight, "a wrong item's line didn't show the rule's mouths");

	// 5. The snack box with no snacks, twice: Scrappy's two lines in turn. A
	// new player has one (0x401130), so slot 0 is emptied first.
	debugC(3, kDebugGraphics, "toolbar pass: slot 0 is %u, a new player's; set to 0", _gameState.slots[0]);
	expect(_gameState.slots[0] == 1, "a new player's slot 0 isn't 1");
	_gameState.slots[0] = 0;
	room.refreshToolbar();
	for (uint n = 0; n < 2; n++) {
		const Common::String none = button(room, MmfwRoom::kIdSnackBox, "the snack box");
		expect(none.contains(Common::String::format("slot 0 is 0: line %u: ", n)) && none.contains(" says "),
		       Common::String::format("the snack box didn't say Scrappy's no-snack line %u", n));
		settle(room, "the no-snack line");
	}

	// 6. Help on each exit and each gang member.
	const Common::Array<MmfwRoom::Region> regions = room.getRegions();
	for (const MmfwRoom::Region &r : regions) {
		if (r.kind != MmfwRoom::Region::kExit && r.kind != MmfwRoom::Region::kAvatar)
			continue;
		const Common::String help = button(room, MmfwRoom::kIdScrappy, "Scrappy");
		expect(help.contains("the help state") && room.getMode() == MmfwRoom::kModeHelp, "Scrappy didn't start help");
		const bool hint = room.getRegionHint(r) != -1;
		const Common::String what = r.kind == MmfwRoom::Region::kExit ? Common::String::format("help on the exit to %d", room.getRegionTarget(r)) :
		                            "help on " + room.getAvatar(r.index).name;
		const Common::String said = clickOn(room, r.kind, r.index, what);
		expect(!hint || said.contains(" says "), what + ": Scrappy didn't say its hint");
		settle(room, what.c_str());
		expect(room.getMode() == MmfwRoom::kModeNormal, what + ": not back in the normal state");
	}
	expect(mouthsRight, "Scrappy's line didn't show the rule's mouths");

	// 7. The Diary (op 12 shows it). Its click leaves the room since WP-163,
	// so the Diary's pass makes it.
	const Common::String diary = room.showDiary();
	debugC(3, kDebugGraphics, "toolbar pass: op 12's handler: %s", diary.c_str());
	settle(room, "the Diary shown");
	expect(room.isDiaryShown() && _gameState.flags[4] == 1, "the Diary isn't shown with flag 4");

	// 8. Two snacks: one to Fred, the wrong item's line; one to Scooby.
	_gameState.slots[0] = 2;
	room.refreshToolbar();
	debugC(3, kDebugGraphics, "toolbar pass: slot 0 set to 2: the count %s %u, screen md5 %s", room.isSnackCountShown() ? "shown," : "hidden,",
	       room.getSnackCount(), screen(room).c_str());
	expect(room.isSnackCountShown() && room.getSnackCount() == 2, "the snack box doesn't show 2");
	// The count on the screen, not only its flag: another count, with nothing
	// else moved, has to change the picture.
	const Common::String with2 = screen(room);
	_gameState.slots[0] = 1;
	room.refreshToolbar();
	const Common::String with1 = screen(room);
	expect(with1 != with2, "the snack count isn't drawn: 1 and 2 give the same screen");
	_gameState.slots[0] = 2;
	room.refreshToolbar();
	expect(screen(room) == with2, "the snack count 2 doesn't draw as before");
	const Common::String snack1 = button(room, MmfwRoom::kIdSnackBox, "the snack box");
	expect(snack1.contains("the snack state") && room.getCursorAt(Common::Point(320, 240)) == 150, "the snack box didn't start the snack state, cursor 150");
	const Common::String toFred = clickOn(room, MmfwRoom::Region::kAvatar, fred, "a snack on Fred");
	expect(toFred.contains("slot 17") && _gameState.slots[0] == 2 && _gameState.flags[5] == 0, "the snack to Fred wasn't the wrong item's line");
	settle(room, "a snack on Fred");
	open1(room, "the toolbar opening");
	const Common::String snack2 = button(room, MmfwRoom::kIdSnackBox, "the snack box");
	expect(snack2.contains("the snack state"), "the snack box didn't start the snack state again");
	const Common::String toScooby = clickOn(room, MmfwRoom::Region::kAvatar, scooby, "a snack on Scooby");
	expect(toScooby.contains("label 199") && _gameState.flags[5] == 1 && _gameState.slots[0] == 1, "Scooby didn't eat the snack");
	// His eating on the screen: label 199 still runs 600 ms on, of its 1245.
	for (uint32 until = now + 600; now < until;) {
		now += 10;
		room.update(now);
	}
	const int16 eating = room.getAvatar(scooby).player->getLabel();
	debugC(3, kDebugGraphics, "toolbar pass: 600 ms after the snack Scooby runs label %d, screen md5 %s", eating, screen(room).c_str());
	expect(eating == 199, "Scooby doesn't run label 199 600 ms after the snack");
	settle(room, "a snack on Scooby");
	expect(!room.isToolbarOpen(), "the toolbar didn't shut after the snack");
	// Op 10 (0x402270) with the toolbar open, as the Scooby Snack lines end:
	// the count hidden and the shake (label 232), which no refresh follows.
	// Its key 0 (0x4428E0) brings the box back at label 231 with its count.
	// Two seconds is past the shake's ten frames.
	open1(room, "the toolbar opening");
	const Common::String op10 = room.showSnackBox();
	expect(!room.isSnackCountShown(), "op 10 didn't hide the snack count");
	for (uint32 until = now + 2000; now < until;) {
		now += 10;
		room.update(now);
	}
	debugC(3, kDebugGraphics, "toolbar pass: op 10's handler: %s; 2 s later the snack box is %s, the count %s %u, screen md5 %s", op10.c_str(),
	       room.isSnackBoxShown() ? "shown" : "hidden", room.isSnackCountShown() ? "shown," : "hidden,", room.getSnackCount(), screen(room).c_str());
	expect(room.isSnackBoxShown() && room.isSnackCountShown() && room.getSnackCount() == 1, "the snack box didn't come back showing 1 after op 10's shake");

	// 9. The exit to 34 leaves now, flag 5 set (WP-158 D1).
	const Common::String to34 = clickOn(room, MmfwRoom::Region::kExit, findExit(room, 34), "the exit to 34");
	expect(!to34.contains("Scooby Snack line"), "the exit to 34 still plays a Scooby Snack line");
	settle(room, "the exit to 34");
	expect(room.getLeaveScene() == 34, "the exit to 34 didn't leave");
	room.close();
	saveGen2Player();

	// 10. The room again, from Sign In: its main menu button, the main menu
	// signed in, and the save read back.
	MmfwRoom again(*this, _gameState);
	if (open(again, kSceneSignIn, "the room again")) {
		settle(again, "the room again");
		expect(again.getSlotItem(0) == 7, "item 7 isn't in the first slot again");
		open1(again, "the toolbar opening");
		const Common::String menu = button(again, MmfwRoom::kIdMainMenu, "the main menu");
		expect(menu.contains("Mummy.MMA 961") || menu.contains("Mummy.MMA 0x"), "the main menu button didn't play Mummy.MMA 961");
		settle(again, "the main menu");
		expect(again.getLeaveScene() == kSceneMainMenu, "the main menu button didn't leave for scene 8");
		again.close();
		saveGen2Player();
		debugC(3, kDebugGraphics, "toolbar pass: the main menu comes back with %s signed in", _playerName.c_str());
		expect(!_playerName.empty(), "nobody is signed in");
	} else {
		failed++;
	}
	MmfwGameState back;
	const Common::String err = readGen2Save(slot, back);
	const bool item = err.empty() && Common::find(back.set.begin(), back.set.end(), 7u) != back.set.end();
	debugC(3, kDebugGraphics, "toolbar pass: the save read back from slot %d: %s; items %u, item 7 %s, slot 0 is %u, flag 4 is %u, flag 5 is %u", slot,
	       err.empty() ? "read" : err.c_str(), err.empty() ? back.set.size() : 0, item ? "held" : "not held", err.empty() ? back.slots[0] : 0,
	       err.empty() ? back.flags[4] : 0, err.empty() ? back.flags[5] : 0);
	expect(err.empty() && item && back.slots[0] == 1 && back.flags[5] == 1, "the save lacks item 7, slot 0 = 1 or flag 5");
	finish();
}

Common::Error TerraglyphEngine::run() {
	// The original games draw 640x480: Gen 1's art is RGB565, Gen 2's 32-bit.
	const Graphics::PixelFormat format = getGeneration() == kGen2 ? Graphics::PixelFormat::createFormatRGBA32() : Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0);
	initGraphics(640, 480, &format);
	if (_system->getScreenFormat() != format)
		return Common::kUnsupportedColorMode;

	setDebugger(new Console());
	debugC(1, kDebugResource, "Starting %s (generation %d)", getGameId().c_str(), getGeneration());

	// Gen 2 has its archives, pictures and sounds, nothing more yet. Detection
	// marks Gen 3 unsupported, so it should not get here.
	if (getGeneration() == kGen2)
		return runGen2();
	if (getGeneration() != kGen1)
		return Common::kUnsupportedGameidError;

	_art = new ArtArchive();
	if (!_art->open("TGIFILE.ART"))
		return Common::Error(Common::kNoGameDataFoundError, "TGIFILE.ART");
	syncSoundSettings();

	if (!_objectIni.loadFromFile("object.ini"))
		return Common::Error(Common::kNoGameDataFoundError, "object.ini");
	_currentRoom = new Room(*_art, _objectIni);

	_sound = new Sound(_mixer);
	if (!_sound->open())
		return Common::Error(Common::kNoGameDataFoundError, "Sfx.dat, Voice.dat or Music.dat");
	_script = new RoomScript(*_currentRoom, *_sound, _objectIni);
	// A click calls the ghost 1 time in 30 (0x401440). A "ghost_chance" key
	// in the game's config domain changes the odds, for testing; 0 turns
	// the ghost off.
	_script->setGhostChance(&_randomSource, ConfMan.hasKey("ghost_chance") ? (uint)ConfMan.getInt("ghost_chance") : 30);
	_script->setRandom(&_randomSource);
	_music = new Music(*_sound);
	// The inventory lasts the whole game; the toolbar is built in each room.
	_inventory = new Inventory(*_currentRoom, *_sound, *_script, _objectIni);
	_inventory->setRandom(&_randomSource);

	// The self-test's sound runs on its own clock, one tick of samples a
	// game tick, so its clips end at the same tick on every machine (WP-166).
	const bool selfTest = debugChannelSet(3, kDebugGraphics) || debugChannelSet(3, kDebugAudio) || debugChannelSet(3, kDebugScript);
	_sound->setTickClock(selfTest);
	if (debugChannelSet(3, kDebugGraphics)) {
		checkAllCels(*_art);
		checkAllRooms();
	}
	if (debugChannelSet(3, kDebugAudio))
		_sound->checkAllClips();
	if (debugChannelSet(3, kDebugScript)) {
		typedef void (TerraglyphEngine::*Check)();
		static const Check checks[] = {
			&TerraglyphEngine::checkRoomSetup,
			&TerraglyphEngine::checkTownCenter,
			&TerraglyphEngine::checkStreets,
			&TerraglyphEngine::checkClues,
			&TerraglyphEngine::checkStreet1,
			&TerraglyphEngine::checkAllExits,
			&TerraglyphEngine::checkAllClickables,
			&TerraglyphEngine::checkAllInventory,
			&TerraglyphEngine::checkAllHints,
			&TerraglyphEngine::checkProfile,
			&TerraglyphEngine::checkMenus,
			&TerraglyphEngine::checkSignIn,
			&TerraglyphEngine::checkOptionsCredits,
			&TerraglyphEngine::checkAccusation,
			&TerraglyphEngine::checkMusicFade,
			&TerraglyphEngine::checkChases,
			&TerraglyphEngine::checkIdles,
			&TerraglyphEngine::checkAllMovies,
			&TerraglyphEngine::checkDebugTools,
			&TerraglyphEngine::checkMagnetCore,
			&TerraglyphEngine::checkMagnetRooms,
			&TerraglyphEngine::checkMagnetAdapter,
			&TerraglyphEngine::checkMagnetInput
		};
		for (uint i = 0; i < ARRAYSIZE(checks); i++) {
			// Each check starts in silence, so its first voice line finds
			// no stream busy with a clip the check before left playing.
			_sound->stop();
			(this->*checks[i])();
		}
		// The end of the self-test, for tools/Invoke-SelfTest.ps1 (WP-147):
		// a run that logs this line ran every check. Keep it last.
		debugC(3, kDebugScript, "self-test done");
	}
	_sound->setTickClock(false);
	// The characters' idles draw from the game's random source. The checks
	// above run without them, as they run without the ghost, but the idle
	// check, which gives them a source of its own.
	_script->setIdleRandom(&_randomSource);

	// Hotspot Magnet (WP-162): with Hotspot Assist on, its keymaps are up
	// (initKeymaps()) and the game starts in Magnet mode.
	_magnetOn = isHotspotAssistOn(_targetName.c_str());
	if (_magnetOn)
		setMagnetMode(HotspotMagnet::kModeMagnet, "the game starts");

	// The game starts in Scooby.ini's WesternStartRoom (Phantom:
	// MedievalStartRoom), ROOM_Title_Screen by default. A "start_room" key in
	// the game's config domain picks another, for testing; the console's
	// "room" command switches rooms.
	Common::String room = _art->getRoomName(0);
	for (uint i = 0; i < _art->getRoomCount(); i++) {
		if (_art->getRoomName(i) == "ROOM_Title_Screen")
			room = _art->getRoomName(i);
	}
	if (ConfMan.hasKey("start_room"))
		room = ConfMan.get("start_room");
	showRoom(room);
	// A save picked in the launcher (kSupportsLoadingDuringStartup).
	if (ConfMan.hasKey("save_slot"))
		loadGameState(ConfMan.getInt("save_slot"));
	// "start_profile" reads a profile in the original's INI form, for
	// testing; it goes to its StartRoom.
	if (ConfMan.hasKey("start_profile")) {
		Common::FSNode node(ConfMan.getPath("start_profile"));
		Common::SeekableReadStream *in = node.createReadStream();
		Common::INIFile profile;
		if (!in || !profile.loadFromStream(*in) || !loadProfile(profile))
			warning("Cannot start from the profile %s", node.getPath().toString().c_str());
		delete in;
	}
	// Likewise "start_sound" plays one clip, for testing; the console's
	// sound_play does the same.
	if (ConfMan.hasKey("start_sound"))
		_sound->play(ConfMan.get("start_sound"));
	// "start_items" puts inventory objects in the slots (comma-separated
	// OBJ names), for testing; the console's inv_add does the same.
	if (ConfMan.hasKey("start_items")) {
		Common::String list = ConfMan.get("start_items");
		for (Common::String::size_type start = 0; start < list.size();) {
			Common::String::size_type end = list.findFirstOf(',', start);
			if (end == Common::String::npos)
				end = list.size();
			Common::String item(list.c_str() + start, end - start);
			item.trim();
			if (!item.empty())
				_inventory->addItem(item);
			start = end + 1;
		}
	}
	// And "start_movie" plays one movie first, then draws the room again.
	if (ConfMan.hasKey("start_movie")) {
		playMovie(ConfMan.getInt("start_movie"));
		drawRoom();
	}

#ifdef USE_IMGUI
	// The debug panel (debug_panel.cpp) draws only while the "imgui" debug
	// channel is on (--debugflags=imgui, or the console's debugflag_enable
	// imgui); with it off, no render callback is set.
	ImGuiCallbacks callbacks;
	bool drawImGui = debugChannelSet(-1, kDebugImGui);
	callbacks.init = onImGuiInit;
	callbacks.render = drawImGui ? onImGuiRender : nullptr;
	callbacks.cleanup = onImGuiCleanup;
	_system->setImGuiCallbacks(callbacks);
#endif

	Common::Event e;
	Graphics::FrameLimiter limiter(g_system, 60, false);
	uint32 lastLog = 0;
	uint32 soundLog = 0;
	bool soundWasPlaying = false;
	while (!shouldQuit()) {
		// Report playback once a second, and when a clip ends.
		if (_sound->isPlaying()) {
			const uint32 played = _sound->getElapsedMillis();
			if (!soundWasPlaying)
				soundLog = 0;
			if (played >= soundLog + 1000) {
				soundLog = played - played % 1000;
				debugC(1, kDebugAudio, "sound %s: %u ms played at %u ms", _sound->getPlayingName().c_str(), played, _system->getMillis());
			}
			soundWasPlaying = true;
		} else if (soundWasPlaying) {
			debugC(1, kDebugAudio, "sound %s ended at %u ms", _sound->getPlayingName().c_str(), _system->getMillis());
			soundWasPlaying = false;
		}

		bool changed = runTestScript();
		changed = runDebugRequests() || changed;
		while (g_system->getEventManager()->pollEvent(e))
			changed = handleEvent(e) || changed;

		// 0x435BC0: the game owes elapsed_ms * 36 / 1000 ticks since the
		// room started; run them all, then draw once. A room change ends the
		// run, as it does in the original.
		const uint32 elapsed = _system->getMillis() - _tickBase;
		const uint32 owed = (uint32)((uint64)elapsed * Room::kTicksPerSecond / 1000) - _ticksDone;
		Common::String nextRoom;
		int movie = -1;
		for (uint32 i = 0; i < owed; i++) {
			changed = _currentRoom->tick() || changed;
			_inventory->tickObjects();
			_script->tick();
			_inventory->tickGame();
			if (_roomClass) {
				_roomClass->tick();
				changed = true;
			}
			_music->tick();
			_sound->tickMusicFade();
			changed = tickMagnet() || changed;
			changed = changed || _script->isBusy() || _inventory->getState() != Inventory::kStateParked ||
			          _inventory->isScrappyTalking();
			if (!_requestedRoom.empty()) {
				nextRoom = _requestedRoom;
				movie = _requestedMovie;
				_requestedRoom.clear();
				break;
			}
			if (_requestedLoad >= 0)
				break;
			if (_script->getNextRoom(nextRoom, movie) || _inventory->getNextRoom(nextRoom, movie))
				break;
		}
		_ticksDone += owed;
		// Sign In loads a saved player's profile (game +0x58), which goes to
		// its StartRoom.
		if (_requestedLoad >= 0) {
			const int slot = _requestedLoad;
			_requestedLoad = -1;
			const Common::Error err = loadGameState(slot);
			if (err.getCode() != Common::kNoError)
				warning("Cannot load the player in slot %d: %s", slot, err.getDesc().c_str());
			updateHover(_mousePos.x, _mousePos.y);
			nextRoom.clear();
			changed = false;
		}
		// The cursor follows the game's (0x4098B0), and is out while input is
		// held, unless the room's class sets it every tick.
		if (owed && nextRoom.empty()) {
			if (!_script->isBusy() || (_roomClass && _roomClass->setsCursor()))
				updateHover(_mousePos.x, _mousePos.y);
			else if (_script->hidesCursor())
				_currentRoom->setCursor("");
		}
		if (!nextRoom.empty()) {
			// 0x42DE10: ids outside 0-74 mean no movie. The movie plays
			// before the next room loads.
			if (movie >= 0 && movie <= 74)
				playMovie(movie);
			const Common::String from = _currentRoom->getName();
			if (!showRoom(nextRoom)) {
				warning("Cannot go to %s; staying in %s", nextRoom.c_str(), from.c_str());
				showRoom(from);
			}
			updateHover(_mousePos.x, _mousePos.y);
			changed = false;
		}
		if (changed)
			drawRoom();
		// ScummVM's show-all display of the targets (Hotspot Magnet 6.5): it
		// lists them again only when hotspotDirty() says so.
		drawHotspots();

		if (elapsed - lastLog >= 1000) {
			lastLog = elapsed - elapsed % 1000;
			debugC(1, kDebugGraphics, "room %s: %u ticks after %u ms", _currentRoom->getName().c_str(), _ticksDone, elapsed);
		}

#ifdef USE_IMGUI
		if (debugChannelSet(-1, kDebugImGui) != drawImGui) {
			drawImGui = !drawImGui;
			callbacks.render = drawImGui ? onImGuiRender : nullptr;
			_system->setImGuiCallbacks(callbacks);
		}
#endif
		limiter.delayBeforeSwap();
		g_system->updateScreen();
		limiter.startFrame();
	}

#ifdef USE_IMGUI
	_system->setImGuiCallbacks(ImGuiCallbacks());
#endif
	return Common::kNoError;
}

static Common::String hashSurface(const Graphics::Surface &s) {
	// Hash the pixels row by row, so the surface's pitch doesn't matter.
	Common::Array<byte> rows;
	rows.resize(s.w * s.h * 2);
	for (int y = 0; y < s.h; y++) {
		const uint16 *src = (const uint16 *)s.getBasePtr(0, y);
		for (int x = 0; x < s.w; x++)
			WRITE_LE_UINT16(&rows[(y * s.w + x) * 2], src[x]);
	}
	Common::MemoryReadStream stream(rows.data(), rows.size());
	return Common::computeStreamMD5AsString(stream);
}

bool TerraglyphEngine::handleEvent(const Common::Event &e) {
	// Hotspot Magnet's actions, from its keymaps (WP-162).
	if ((e.type == Common::EVENT_CUSTOM_ENGINE_ACTION_START || e.type == Common::EVENT_CUSTOM_ENGINE_ACTION_END) &&
	    e.customType >= kMagnetActionUp && e.customType <= kMagnetActionOk)
		return magnetAction((HotspotMagnet::Action)(e.customType - kMagnetActionUp), e.type == Common::EVENT_CUSTOM_ENGINE_ACTION_START);
	bool changed = false;
	if (e.type == Common::EVENT_MOUSEMOVE || e.type == Common::EVENT_LBUTTONDOWN)
		changed = handleMouse(e.type == Common::EVENT_LBUTTONDOWN, e.mouse);
	if (e.type == Common::EVENT_LBUTTONDOWN) {
		_mouseDown = true;
	} else if (e.type == Common::EVENT_LBUTTONUP) {
		_mouseDown = false;
		changed = handleRelease(e.mouse) || changed;
	} else if (e.type == Common::EVENT_KEYDOWN && !(_roomClass && _roomClass->key(e.kbd.ascii, e.kbd.keycode)) &&
	         (e.kbd.keycode == Common::KEYCODE_ESCAPE || e.kbd.keycode == Common::KEYCODE_SPACE)) {
		// The room's class first (the title), then the scene playing and the
		// opening (input slot 5).
		if (!(_roomClass && _roomClass->skip()))
			changed = _script->skip() || changed;
	}
	return changed;
}

bool TerraglyphEngine::handleRelease(const Common::Point &p) {
	// Game +0x20 bit 4 (0x4359C0), with the sprite under the mouse (+0x08):
	// read by the sprites of the rooms that take the button coming up (Maria's
	// items, 0x427CD0). Not while input is held.
	_mousePos = p;
	if (!_roomClass || _script->isBusy() || _inventory->isInputBlocked() || _roomClass->isBusy())
		return false;
	return _roomClass->release(_currentRoom->hitTest(p.x, p.y));
}

bool TerraglyphEngine::handleMouse(bool click, const Common::Point &p) {
	// While a scene or an exit runs, the cursor is hidden and clicks are
	// ignored (game +0x24).
	_mousePos = p;
	if (!click) {
		if (_script->isBusy() && !(_roomClass && _roomClass->setsCursor())) {
			_currentRoom->setCursorPosition(p.x, p.y);
			if (_script->hidesCursor())
				_currentRoom->setCursor("");
			return false;
		}
		updateHover(p.x, p.y);
		return true;
	}
	if (_script->isBusy() || _inventory->isInputBlocked())
		return false;
	// A room class holding input takes a click as its skip key (the title).
	if (_roomClass && _roomClass->isBusy()) {
		_roomClass->skip();
		return false;
	}
	updateHover(p.x, p.y);
	debugC(1, kDebugInput, "click at %d,%d on %s", p.x, p.y, _hover >= 0 ? _currentRoom->getLabel(_hover).c_str() : "-");
	// A character's own update sees a click with the arrow on it (0x404B70),
	// whatever the room's class then does with the click.
	if (_hover >= 0 && _inventory->isDefaultCursor())
		_script->clickCharacter(_hover);
	// A room class's own objects (the menus' buttons) first.
	if (_roomClass && _roomClass->click(_hover))
		return true;
	// The toolbar, inventory and requires objects take the click on the next
	// tick, and so does the game's update (0x4098B0).
	_inventory->click(_hover);
	// With a hint showing, an exit or a character has Scrappy say it
	// (0x402130, 0x404B70). Else exits and clickables answer only the arrow
	// (0x402130, 0x401440).
	if (_inventory->clickHint(_hover)) {
		debugC(1, kDebugInput, "hint for %s", _currentRoom->getLabel(_hover).c_str());
	} else if (_inventory->isDefaultCursor()) {
		if (_hover >= 0 && !_currentRoom->getDestination(_hover).empty())
			clickExit(_hover);
		// A clickable's update takes the click on the next tick, while the
		// cursor shows its rollover (0x401440).
		else if (_hover >= 0 && _currentRoom->isClickable(_hover))
			_script->clickClickable(_hover);
	}
	return true;
}

bool TerraglyphEngine::runTestScript() {
	// A "test_script" key in the game's config domain plays input for a live
	// test without the host's mouse: steps separated by ';', each "move x y",
	// "click x y", "down x y", "up x y", "wait ms", "shot name" (the screen as name.bmp in the
	// "test_shots" folder), "type word" (its letters as key presses, '_' for
	// a space), "key code" (one keycode: 8, 13, 27, 127...) or "quit". The
	// debug tools' verbs (runDebugCommand(), debug_tools.cpp) set state
	// through their operations: "room ROOM_name", "game Key value",
	// "give OBJ_name", "take OBJ_name", "clue SUSPECT", "hits on|off"; and
	// "sound Section.Clip", "sound_stop" and "movie id" play as the console's
	// sound_play, sound_stop and movie do.
	if (_testSteps.empty() && !_testLoaded) {
		_testLoaded = true;
		if (!ConfMan.hasKey("test_script"))
			return false;
		Common::String all = ConfMan.get("test_script");
		for (Common::String::size_type start = 0; start < all.size();) {
			Common::String::size_type end = all.findFirstOf(';', start);
			if (end == Common::String::npos)
				end = all.size();
			Common::String step(all.c_str() + start, end - start);
			step.trim();
			if (!step.empty())
				_testSteps.push_back(step);
			start = end + 1;
		}
		_testNext = _system->getMillis();
	}
	bool changed = false;
	while (_testStep < _testSteps.size() && _system->getMillis() >= _testNext) {
		const Common::String &step = _testSteps[_testStep++];
		char verb[16] = { 0 }, name[64] = { 0 };
		int a = 0, b = 0;
		if (sscanf(step.c_str(), "%15s %d %d", verb, &a, &b) < 1)
			continue;
		debugC(1, kDebugInput, "test step %u: %s", _testStep, step.c_str());
		// The debug tools' verbs, as the debug panel sends them too, then
		// Hotspot Magnet's.
		bool known = false;
		bool done = runDebugCommand(step, known);
		if (!known)
			done = runMagnetVerb(step, known);
		if (known) {
			if (!done)
				warning("test step %u refused: %s", _testStep, step.c_str());
			changed = true;
		} else if (!strcmp(verb, "move") || !strcmp(verb, "click")) {
			changed = handleMouse(false, Common::Point(a, b)) || changed;
			if (!strcmp(verb, "click")) {
				// A click is the press and the release on one spot.
				changed = handleMouse(true, Common::Point(a, b)) || changed;
				changed = handleRelease(Common::Point(a, b)) || changed;
			}
		} else if (!strcmp(verb, "wait")) {
			_testNext = _system->getMillis() + a;
		} else if (!strcmp(verb, "shot") && sscanf(step.c_str(), "%*s %63s", name) == 1) {
			Graphics::Surface *screen = _system->lockScreen();
			Common::DumpFile out;
			const Common::Path path = ConfMan.getPath("test_shots").appendComponent(Common::String(name) + ".bmp");
			if (screen && out.open(path))
				Image::writeBMP(out, *screen);
			_system->unlockScreen();
			debugC(1, kDebugInput, "test shot %s", name);
		} else if (!strcmp(verb, "save")) {
			const Common::Error err = saveGameState(a, Common::String::format("test %d", a));
			debugC(1, kDebugInput, "test save %d: %s", a, err.getDesc().c_str());
		} else if (!strcmp(verb, "load")) {
			const Common::Error err = loadGameState(a);
			debugC(1, kDebugInput, "test load %d: %s", a, err.getDesc().c_str());
			changed = true;
		} else if (!strcmp(verb, "type") && sscanf(step.c_str(), "%*s %63s", name) == 1) {
			for (const char *c = name; *c; c++) {
				Common::Event k;
				k.type = Common::EVENT_KEYDOWN;
				const char ch = *c == '_' ? ' ' : *c;
				k.kbd = Common::KeyState((Common::KeyCode)tolower((byte)ch), (byte)ch);
				g_system->getEventManager()->pushEvent(k);
			}
		} else if (!strcmp(verb, "down") || !strcmp(verb, "up")) {
			// The button going down or up at (x, y), as the host sends it.
			Common::Event m;
			m.type = !strcmp(verb, "down") ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP;
			m.mouse = Common::Point(a, b);
			g_system->getEventManager()->pushEvent(m);
		} else if (!strcmp(verb, "key")) {
			Common::Event k;
			k.type = Common::EVENT_KEYDOWN;
			k.kbd = Common::KeyState((Common::KeyCode)a, a < 0x80 ? a : 0);
			g_system->getEventManager()->pushEvent(k);
		} else if (!strcmp(verb, "quit")) {
			quitGame();
		}
	}
	return changed;
}

void TerraglyphEngine::drawRoom() {
	_currentRoom->draw(_room);
	// The debug tools' hit overlay goes on a copy, so the room's own pixels
	// are unchanged.
	if (_hitOverlay) {
		buildHitOverlay(_room, _hitFrame);
		_system->copyRectToScreen(_hitFrame.getPixels(), _hitFrame.pitch, 0, 0, _hitFrame.w, _hitFrame.h);
		return;
	}
	// Rooms wider than the screen (1920 pixels) show their left edge until
	// scrolling exists.
	_system->copyRectToScreen(_room.getPixels(), _room.pitch, 0, 0, MIN<int>(_room.w, 640), MIN<int>(_room.h, 480));
}

void TerraglyphEngine::updateHover(int x, int y) {
	// The cursor shows the hovered object's rollover (vtable +0x18), or the
	// default arrow.
	_hover = _currentRoom->hitTest(x, y);
	_currentRoom->setCursorPosition(x, y);
	// A room class holding input hides the cursor (0x435150), and so does
	// one that hides it alone.
	if (_roomClass && (_roomClass->isBusy() || _roomClass->hidesCursor())) {
		_currentRoom->setCursor("");
		return;
	}
	// The hovered object's rollover for the game's cursor (vtable +0x18),
	// else the game's cursor (0x4098B0).
	const Common::String cursorName = _inventory->getCursorFor(_hover);
	_inventory->cursorShown(cursorName);
	const char *cursor = cursorName.c_str();
	_currentRoom->setCursorPosition(x, y);
	if (_hover != _lastHover) {
		_lastHover = _hover;
		debugC(1, kDebugInput, "hover %s, cursor %s", _hover >= 0 ? _currentRoom->getLabel(_hover).c_str() : "-", cursor);
	}
	_currentRoom->setCursor(cursor);
}

void TerraglyphEngine::clickExit(int sprite) {
	// 0x402130: the exit's keys go to the room's handler (vtable +0x24,
	// 0x40C1E0 by default). The scene plays only the first time.
	RoomScript::Exit exit = _script->readExit(_currentRoom->getObjectName(sprite));
	if (_takenExits.contains(exit.object))
		exit.scene.clear();
	_takenExits[exit.object] = true;
	debugC(1, kDebugInput, "exit %s clicked: going to %s", _currentRoom->getLabel(sprite).c_str(), exit.destination.c_str());

	_currentRoom->setCursor("");
	_script->takeExit(exit);
}

RoomClass *TerraglyphEngine::getRoomClass(const Common::String &room) {
	RoomClass *c;
	if (!_roomClasses.tryGetVal(room, c)) {
		c = createRoomClass(*this, room);
		_roomClasses[room] = c;
	}
	return c;
}

Common::Array<RoomClass *> TerraglyphEngine::getAllRoomClasses() {
	Common::Array<RoomClass *> all;
	for (uint i = 0; i < _art->getRoomCount(); i++) {
		RoomClass *c = getRoomClass(_art->getRoomName(i));
		if (c)
			all.push_back(c);
	}
	return all;
}

void TerraglyphEngine::requestRoom(const Common::String &room, int movie) {
	_requestedRoom = room;
	_requestedMovie = movie;
}

void TerraglyphEngine::exitTo(const Common::String &room, int movie) {
	// The base exit handler (0x40C1E0) with an exit that names only its
	// room (and maybe a movie): the cursor fades, input stops, and with no
	// scene and no gang to walk off, the room changes.
	RoomScript::Exit exit;
	exit.destination = room;
	exit.movie = movie;
	_currentRoom->setCursor("");
	_script->startExit(exit);
}

void TerraglyphEngine::requestQuit() {
	if (_checking) {
		debugC(1, kDebugScript, "quit asked for (not during the checks)");
		return;
	}
	quitGame();
}

bool TerraglyphEngine::tickOnce(Common::String &nextRoom, int &movie) {
	_currentRoom->tick();
	_inventory->tickObjects();
	_script->tick();
	_inventory->tickGame();
	if (_roomClass)
		_roomClass->tick();
	_music->tick();
	_sound->tickMusicFade();
	_sound->tickClock();
	tickMagnet();
	if (!_requestedRoom.empty()) {
		nextRoom = _requestedRoom;
		movie = _requestedMovie;
		_requestedRoom.clear();
		return true;
	}
	if (_requestedLoad >= 0)
		return true;
	return _script->getNextRoom(nextRoom, movie) || _inventory->getNextRoom(nextRoom, movie);
}

void TerraglyphEngine::checkMenus() {
	// The front end, driven through the engine: the title's steps, pan and
	// countdown; each menu button's frames, hit test, sound and room; both
	// answers on the quit screen. Hover and the mouse button are set
	// directly.
	_checking = true;
	const uint kMaxTicks = 2000;
	Common::String next;
	int movie;
	// A game room to open the menus from.
	const Common::String game = getFirstGameRoom();
	struct Fresh {
		TerraglyphEngine &e;
		void room(const Common::String &name) {
			RoomClass *c;
			if (e._roomClasses.tryGetVal(name, c)) {
				if (e._roomClass == c)
					e._roomClass = nullptr;
				delete c;
				e._roomClasses.erase(name);
			}
		}
	} fresh = { *this };

	// The title from the start of a game: its steps ask for movies, then it
	// shows.
	fresh.room("ROOM_Title_Screen");
	for (int visit = 1; visit <= 4; visit++) {
		showRoom("ROOM_Title_Screen");
		debugC(3, kDebugScript, "menu check title visit %d: asks for %s, movie %d", visit,
		       _requestedRoom.empty() ? "-" : _requestedRoom.c_str(), _requestedRoom.empty() ? -1 : _requestedMovie);
		if (_requestedRoom.empty())
			break;
	}
	const int layer = _currentRoom->getLayerSprite(0);
	Common::String pans;
	uint t = 0;
	while (t < kMaxTicks) {
		t++;
		next.clear();
		const bool asks = tickOnce(next, movie);
		if (t <= 3 || (t >= 318 && t <= 324))
			pans += Common::String::format("%u:%d ", t, layer >= 0 ? _currentRoom->getX(layer) : 0);
		if (asks)
			break;
	}
	debugC(3, kDebugScript, "menu check title: busy %d, layer 0 x [%s], to %s after %u ticks", _roomClass && _roomClass->isBusy(),
	       pans.c_str(), next.c_str(), t);

	// Each menu's buttons, one fresh visit per button: the frames under the
	// mouse and pressed, the sound, and where the click goes.
	static const char *const kMenus[] = { "ROOM_Main_Menu", "ROOM_Difficulty" };
	for (uint m = 0; m < ARRAYSIZE(kMenus); m++) {
		for (uint b = 0;; b++) {
			fresh.room(kMenus[m]);
			showRoom(game);
			showRoom(kMenus[m]);
			ButtonRoom *menu = static_cast<ButtonRoom *>(_roomClass);
			if (!menu || b >= menu->getButtonCount())
				break;
			const int s = menu->getButtonSprite(b);
			_mouseDown = false;
			_hover = -1;
			tickOnce(next, movie);
			const uint32 rest = _currentRoom->getStep(s);
			_sound->stop();
			_hover = s;
			tickOnce(next, movie);
			const uint32 over = _currentRoom->getStep(s);
			const Common::String heard = _sound->isPlaying() ? _sound->getPlayingName() : Common::String("-");
			_mouseDown = true;
			tickOnce(next, movie);
			const uint32 pressed = _currentRoom->getStep(s);
			_mouseDown = false;
			menu->click(s);
			next.clear();
			movie = -1;
			t = 0;
			while (t < kMaxTicks && !tickOnce(next, movie))
				t++;
			debugC(3, kDebugScript, "menu check %s %s: hit %d, steps %u, frames %u %u %u, hears %s, to %s movie %d after %u ticks%s",
			       kMenus[m], _currentRoom->getObjectName(s).c_str(), _currentRoom->hasStepPolygon(s) ? 2 : 1, _currentRoom->getStepCount(s),
			       rest, over, pressed, heard.c_str(), next.c_str(), movie, t,
			       m == 1 ? Common::String::format(", level %d", _difficulty).c_str() : "");
			_sound->stop();
		}
	}

	// Play from the title goes to Sign In.
	fresh.room("ROOM_Main_Menu");
	fresh.room("ROOM_Title_Screen");
	showRoom("ROOM_Title_Screen");
	showRoom("ROOM_Main_Menu");
	debugC(3, kDebugScript, "menu check main menu from the title: Play goes to %s",
	       static_cast<MainMenuRoom *>(_roomClass)->getReturnRoom() == "ROOM_Title_Screen" ? "ROOM_Sign_In" : "?");

	// The quit screen, opened from the menu: the eyes follow, then each
	// answer's line and where it ends.
	for (int yes = 0; yes <= 1; yes++) {
		fresh.room("ROOM_Main_Menu");
		fresh.room("ROOM_Quit");
		showRoom(game);
		showRoom("ROOM_Main_Menu");
		showRoom("ROOM_Quit");
		QuitRoom *quit = static_cast<QuitRoom *>(_roomClass);
		const int button = quit->getButtonSprite(yes ? 0 : 1);
		_hover = button;
		tickOnce(next, movie);
		const int eyes = _currentRoom->getStep(quit->getEyesSprite());
		_hover = -1;
		quit->click(button);
		const Common::String line = _sound->isPlaying() ? _sound->getPlayingName() : Common::String("-");
		_sound->stop();
		next.clear();
		t = 0;
		while (t < kMaxTicks && !tickOnce(next, movie) && !(quit->isQuitting() && quit->isDone()))
			t++;
		debugC(3, kDebugScript, "menu check quit %s: eyes step %d, Scooby says %s, then %s", yes ? "yes" : "no", eyes, line.c_str(),
		       quit->isQuitting() ? "quit" : next.c_str());
	}
	_sound->stop();
	_checking = false;
	debugC(3, kDebugScript, "menu check: done");
}

void TerraglyphEngine::checkSignIn() {
	// Sign In, driven through the engine: where its fields and buttons are,
	// how a name lays out, what keys and buttons type, the prompt's and the
	// idle line's ticks, the list's rows, hover, arrows and delete, and
	// where Play and Quit go, with the new game's values.
	_checking = true;
	const uint kMaxTicks = 3000;
	Common::String next;
	int movie;
	SignInRoom *si = nullptr;
	const Common::Array<Common::String> none;
	const Common::Array<int> noSlots;
	auto fresh = [&]() {
		RoomClass *c;
		if (_roomClasses.tryGetVal("ROOM_Sign_In", c)) {
			if (_roomClass == c)
				_roomClass = nullptr;
			delete c;
			_roomClasses.erase("ROOM_Sign_In");
		}
		_sound->stop();
		showRoom("ROOM_Sign_In");
		si = static_cast<SignInRoom *>(_roomClass);
		si->setPlayers(none, noSlots);
		_hover = -1;
		_mouseDown = false;
		_mousePos = Common::Point(0, 0);
	};
	auto typeKeys = [&](const char *keys) {
		for (const char *k = keys; *k; k++)
			si->key((byte)*k, 0);
		tickOnce(next, movie);
	};
	auto shown = [&](const char *keys) {
		Common::String s;
		for (const char *k = keys; *k; k++)
			s += *k == '\b' ? Common::String("<BS>") : *k == '\r' ? Common::String("<CR>") : Common::String(*k);
		return s;
	};
	auto clear = [&]() {
		typeKeys("\b\b\b\b\b\b\b\b\b\b\b");
	};
	auto hidden = [&](int sprite) { return sprite < 0 || _currentRoom->isHidden(sprite); };

	// The room as it starts.
	fresh();
	static const char *const kButtons[] = { "OBJ_SIGN_IN_PLAY", "OBJ_SIGN_IN_QUIT", "OBJ_SIGN_IN_U_ARROW", "OBJ_SIGN_IN_D_ARROW",
		"OBJ_SIGN_IN_R_ARROW", "OBJ_SIGN_IN_L_ARROW" };
	Common::String found;
	for (uint i = 0; i < ARRAYSIZE(kButtons); i++)
		found += si->findButtonFor(kButtons[i], "") >= 0 ? "y" : "n";
	debugC(3, kDebugScript, "sign in check entry: list %d,%d, name %d,%d, letters %s, buttons %s, countdown %d, idle %d",
	       si->getListX(), si->getListY(), si->getFieldX(), si->getFieldY(), si->getLetters().c_str(), found.c_str(),
	       si->getCountdown(), si->getIdle());

	// The prompt, typing and the idle line, with no input.
	int typingAt = -1, promptAt = -1, idleAt = -1;
	Common::String idleLine = "-";
	for (int t = 1; t <= 1100; t++) {
		const int idle = si->getIdle();
		tickOnce(next, movie);
		if (typingAt < 0 && si->isTyping())
			typingAt = t;
		if (promptAt < 0 && si->getCountdown() == 0)
			promptAt = t;
		if (idleAt < 0 && si->getIdle() > idle) {
			idleAt = t;
			if (_sound->isClipPlaying("Sign_In.SHAGGY.Type_Name_Idle"))
				idleLine = "Sign_In.SHAGGY.Type_Name_Idle";
		}
	}
	debugC(3, kDebugScript, "sign in check timers: typing at %d, prompt at %d, idle at %d says %s", typingAt, promptAt, idleAt,
	       idleLine.c_str());

	// Names laid out in the typed field: each letter's step and place.
	static const char *const kTexts[] = { "A", "SCOOBY DOO", "W1 M", "0123456789", "IIIII" };
	for (uint i = 0; i < ARRAYSIZE(kTexts); i++) {
		fresh();
		si->skip();
		clear();
		typeKeys(kTexts[i]);
		Common::String out;
		const int box = si->getFieldBox(-1);
		for (uint c = 0; c < si->getName().size(); c++) {
			const int s = si->getFieldChar(-1, c);
			if (_currentRoom->isHidden(s))
				out += " -";
			else
				out += Common::String::format(" %u@%d,%d", _currentRoom->getStep(s), _currentRoom->getX(s) - _currentRoom->getX(box),
				                              _currentRoom->getY(s) - _currentRoom->getY(box));
		}
		debugC(3, kDebugScript, "sign in check text '%s':%s", si->getName().c_str(), out.c_str());
	}

	// What keys type.
	static const char *const kKeys[] = { "scooby", " a  b ", "abcdefghijkl", "ab\bc", "a!?-z", "doo\r" };
	for (uint i = 0; i < ARRAYSIZE(kKeys); i++) {
		fresh();
		si->skip();
		typeKeys(kKeys[i]);
		debugC(3, kDebugScript, "sign in check keys '%s': name '%s', leaving %s", shown(kKeys[i]).c_str(), si->getName().c_str(),
		       si->getLeavingLine().empty() ? "-" : si->getLeavingLine().c_str());
	}
	// Keys before typing starts are lost.
	fresh();
	typeKeys("abc");
	debugC(3, kDebugScript, "sign in check keys before the prompt: name '%s'", si->getName().c_str());

	// The buttons: a letter, space twice, another letter, back three times;
	// then every letter in turn.
	fresh();
	si->skip();
	const Common::String letters = si->getLetters();
	const int right = si->findButtonFor("OBJ_SIGN_IN_R_ARROW", ""), left = si->findButtonFor("OBJ_SIGN_IN_L_ARROW", "");
	Common::String names;
	if (letters.size() >= 2) {
		const int b0 = si->findButtonFor("OBJ_SIGN_IN_CHARACTERS", Common::String());
		int b1 = -1;
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
			if (_currentRoom->getObjectName(s) == "OBJ_SIGN_IN_CHARACTERS" && (int)s != b0) {
				b1 = s;
				break;
			}
		}
		const int seq[] = { b0, right, right, b1, left, left, left };
		for (uint i = 0; i < ARRAYSIZE(seq); i++) {
			si->click(seq[i]);
			tickOnce(next, movie);
			names += Common::String::format(" '%s'", si->getName().c_str());
		}
	}
	debugC(3, kDebugScript, "sign in check buttons:%s", names.c_str());
	clear();
	for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
		if (_currentRoom->getObjectName(s) == "OBJ_SIGN_IN_CHARACTERS")
			si->click(s);
	}
	tickOnce(next, movie);
	debugC(3, kDebugScript, "sign in check every letter: name '%s'", si->getName().c_str());

	// The list: six players.
	static const char *const kPlayers[] = { "ALPHA", "BRAVO", "CHARLIE", "DELTA", "ECHO", "FOXTROT" };
	Common::Array<Common::String> players;
	Common::Array<int> slots;
	for (uint i = 0; i < ARRAYSIZE(kPlayers); i++) {
		players.push_back(kPlayers[i]);
		slots.push_back(i + 1);
	}
	auto rows = [&]() {
		Common::String r;
		for (int i = 0; i < (int)SignInRoom::kRows; i++)
			r += Common::String::format("%s%s", i ? "|" : "", si->getFieldText(i).c_str());
		return Common::String::format("rows [%s] selected %d scroll %d up %d down %d", r.c_str(), si->getSelected(), si->getScroll(),
		                              !hidden(si->getArrowSprite(true)), !hidden(si->getArrowSprite(false)));
	};
	fresh();
	si->setPlayers(players, slots);
	tickOnce(next, movie);
	debugC(3, kDebugScript, "sign in check list: %s", rows().c_str());
	const int lx = si->getListX(), ly = si->getListY();
	static const int kPoints[][2] = { { 5, 0 }, { 5, 1 }, { 5, 29 }, { 5, 30 }, { 5, 31 }, { 239, 119 }, { 240, 50 }, { -1, 50 }, { 5, 120 } };
	Common::String hovers;
	for (uint i = 0; i < ARRAYSIZE(kPoints); i++) {
		si->mouseOnList(lx + kPoints[i][0], ly + kPoints[i][1], false);
		hovers += Common::String::format(" %d,%d:%d", kPoints[i][0], kPoints[i][1], si->getHovered());
	}
	debugC(3, kDebugScript, "sign in check hover:%s", hovers.c_str());
	// The arrows, from the first row selected; a hidden arrow can't be
	// clicked.
	si->mouseOnList(lx + 5, ly + 15, true);
	tickOnce(next, movie);
	debugC(3, kDebugScript, "sign in check select row 0: %s", rows().c_str());
	static const char kArrows[] = "DDDDDDUUUUUUUU";
	for (const char *a = kArrows; *a; a++) {
		const int arrow = si->getArrowSprite(*a == 'U');
		const bool shut = hidden(arrow);
		if (!shut)
			si->click(arrow);
		tickOnce(next, movie);
		debugC(3, kDebugScript, "sign in check %s: %s%s", *a == 'U' ? "up" : "down", shut ? "hidden, " : "", rows().c_str());
	}
	// Scrolled to the end, the last row deleted.
	fresh();
	si->setPlayers(players, slots);
	tickOnce(next, movie);
	si->mouseOnList(lx + 5, ly + 15, true);
	for (int i = 0; i < 5; i++) {
		si->click(si->getArrowSprite(false));
		tickOnce(next, movie);
	}
	debugC(3, kDebugScript, "sign in check scrolled: %s", rows().c_str());
	si->key(0, Common::KEYCODE_DELETE);
	tickOnce(next, movie);
	// The rows show it on the next tick: the delete comes after them.
	tickOnce(next, movie);
	Common::String left5;
	for (uint i = 0; i < si->getPlayers().size(); i++)
		left5 += " " + si->getPlayers()[i];
	debugC(3, kDebugScript, "sign in check delete: players%s, %s", left5.c_str(), rows().c_str());

	// A saved player, clicked twice: their profile loads.
	fresh();
	si->setPlayers(players, slots);
	tickOnce(next, movie);
	si->mouseOnList(lx + 5, ly + 45, true);
	si->mouseOnList(lx + 5, ly + 45, true);
	const Common::String leaving = si->getLeavingLine();
	si->skip();
	next.clear();
	uint t = 0;
	while (t < kMaxTicks && _requestedLoad < 0 && !tickOnce(next, movie))
		t++;
	debugC(3, kDebugScript, "sign in check saved player: name %s, says %s, loads slot %d, signed in as %s slot %d, StartRoom %s",
	       si->getName().c_str(), leaving.empty() ? "-" : leaving.c_str(), _requestedLoad, _playerName.c_str(), _playerSlot,
	       _startRoom.c_str());
	_requestedLoad = -1;

	// A new player: a new game, then the level select.
	fresh();
	si->setPlayers(players, slots);
	si->skip();
	typeKeys("newbie\r");
	si->skip();
	next.clear();
	movie = -1;
	t = 0;
	while (t < kMaxTicks && !tickOnce(next, movie))
		t++;
	debugC(3, kDebugScript, "sign in check new player: to %s movie %d, signed in as %s, slot %s, StartRoom %s, level %d, movies %u",
	       next.c_str(), movie, _playerName.c_str(), _playerSlot >= 0 && _playerSlot != getAutosaveSlot() ? "free" : "NONE",
	       _startRoom.c_str(), _difficulty, _seenMovies.size());
	// The story's values: the fixed ones, and whether the random ones are
	// in range.
	static const char *const kFixed[] = { "MoaningActive", "SheriffWaiting", "HotelHallDoor", "SheriffPuzzle", "GummyPuzzle",
		"TunnelLit", "VaultOpen", "BagsRandomized", "ClockHour", "ClockMinute" };
	Common::String story;
	Common::String v;
	if (getGameId() != "showdown") {
		// Phantom's (0x42E880, WP-057).
		static const char *const kPhantomFixed[] = { "EwanPuzzle", "MariaPuzzle", "BradPuzzle", "SkullPuzzle", "SkullMovie",
			"SkullPuzzleAttempted", "CrestPuzzle", "RedBallFound", "BlueBallFound", "BlueBallSeen", "YellowBallFound", "RedBallTaken",
			"BlueBallTaken", "YellowBallTaken", "WellVisited", "MazeEntered", "PlaqueSeen", "Screaming" };
		for (uint i = 0; i < ARRAYSIZE(kPhantomFixed); i++)
			story += Common::String::format(" %s=%s", kPhantomFixed[i], _profile.getKey(kPhantomFixed[i], "Game", v) ? v.c_str() : "-");
		static const char *const kPhantomVillains[] = { "MARIA", "BRAD", "EWAN", "WIZARD", "JESTER" };
		bool villain = false;
		if (_profile.getKey("Whodunit", "Game", v)) {
			for (uint i = 0; i < ARRAYSIZE(kPhantomVillains); i++)
				villain = villain || v == kPhantomVillains[i];
		}
		uint crest = 0;
		bool digits = true;
		for (uint i = 0; i < 4; i++) {
			if (_profile.getKey(Common::String::format("CrestSequence%u", i), "Game", v) && v.size() == 1 && v[0] >= '1' && v[0] <= '4')
				crest |= 1 << (v[0] - '1');
			digits = digits && _profile.getKey(Common::String::format("SkullCombo%u", i), "Game", v) && v.size() == 1 && v[0] >= '0' && v[0] <= '3';
		}
		story += Common::String::format(" Whodunit %s CrestSequence %s SkullCombo %s", villain ? "ok" : "-", crest == 15 ? "ok" : "BAD", digits ? "ok" : "BAD");
		if (!_profile.hasKey("Whodunit", "Game"))
			story = " none";
		debugC(3, kDebugScript, "sign in check story:%s", story.c_str());
	} else {
		for (uint i = 0; i < ARRAYSIZE(kFixed); i++)
			story += Common::String::format(" %s=%s", kFixed[i], _profile.getKey(kFixed[i], "Game", v) ? v.c_str() : "-");
		auto inRange = [&](const char *key, int hi) {
			return _profile.getKey(key, "Game", v) && !v.empty() && atoi(v.c_str()) >= 0 && atoi(v.c_str()) <= hi &&
			       Common::String::format("%d", atoi(v.c_str())) == v;
		};
		story += Common::String::format(" GraveLocation %s StrongBox %s", inRange("GraveLocation", 8) ? "ok" : "BAD", inRange("StrongBox", 3) ? "ok" : "BAD");
		uint mask = 0;
		bool levers = true;
		for (uint i = 0; i < 4; i++) {
			const Common::String key = Common::String::format("LeverAlias%u", i);
			levers = levers && inRange(key.c_str(), 3);
			if (levers)
				mask |= 1 << atoi(v.c_str());
		}
		story += Common::String::format(" levers %s", levers && mask == 15 ? "ok" : "BAD");
		static const char *const kVillains[] = { "ARTIE", "ICDOUBLE", "JENNY", "SHERIFF", "GUMMY" };
		static const char *const kArtifacts[] = { "Bowl", "Deer", "Vase" };
		bool villain = false, artifact = false;
		if (_profile.getKey("Whodunit", "Game", v)) {
			for (uint i = 0; i < ARRAYSIZE(kVillains); i++)
				villain = villain || v == kVillains[i];
		}
		if (_profile.getKey("ArtifactType", "Game", v)) {
			for (uint i = 0; i < ARRAYSIZE(kArtifacts); i++)
				artifact = artifact || v == kArtifacts[i];
		}
		story += Common::String::format(" Whodunit %s ArtifactType %s", villain ? "ok" : "-", artifact ? "ok" : "-");
		if (!_profile.hasKey("Whodunit", "Game"))
			story = " none";
		debugC(3, kDebugScript, "sign in check story:%s", story.c_str());
	}

	// Play with no name: Shaggy asks for one.
	fresh();
	si->skip();
	_sound->stop();
	si->click(si->findButtonFor("OBJ_SIGN_IN_PLAY", ""));
	debugC(3, kDebugScript, "sign in check empty play: leaving %s, hears %s", si->getLeavingLine().empty() ? "-" : si->getLeavingLine().c_str(),
	       _sound->isClipPlaying("Sign_In.SHAGGY.Type_Name_Idle") ? "Sign_In.SHAGGY.Type_Name_Idle" : "-");

	// Quit.
	fresh();
	si->click(si->findButtonFor("OBJ_SIGN_IN_QUIT", ""));
	const Common::String quitLine = si->getLeavingLine();
	si->skip();
	next.clear();
	t = 0;
	while (t < kMaxTicks && !tickOnce(next, movie))
		t++;
	debugC(3, kDebugScript, "sign in check quit: says %s, to %s, signed in as '%s'", quitLine.empty() ? "-" : quitLine.c_str(),
	       next.c_str(), _playerName.c_str());

	// Back to no game and no player.
	_sound->stop();
	newGame();
	_startRoom.clear();
	_profile = Common::INIFile();
	_requestedLoad = -1;
	_checking = false;
	debugC(3, kDebugScript, "sign in check: done");
}

void TerraglyphEngine::checkOptionsCredits() {
	// Options and Credits, driven through the engine: the sliders' ends and
	// knobs for known volumes, knobs dragged to points around each line,
	// the volumes and samples they leave; the credits' movies for each
	// villain, the roll's parts and ticks, and how it ends.
	_checking = true;
	const uint kMaxTicks = 20000;
	Common::String next;
	int movie;
	auto freshClass = [&](const char *name) {
		RoomClass *c;
		if (_roomClasses.tryGetVal(name, c)) {
			if (_roomClass == c)
				_roomClass = nullptr;
			delete c;
			_roomClasses.erase(name);
		}
	};
	static const char *const kVolumeKeys[] = { "music_volume", "sfx_volume", "speech_volume" };
	int saved[3];
	for (uint i = 0; i < 3; i++)
		saved[i] = ConfMan.getInt(kVolumeKeys[i]);

	// The sliders, from known volumes.
	static const int kStart[] = { 256, 205, 150 };
	for (uint i = 0; i < 3; i++)
		ConfMan.setInt(kVolumeKeys[i], kStart[i]);
	syncSoundSettings();
	freshClass("ROOM_Options");
	showRoom("ROOM_Options");
	OptionsRoom *opt = static_cast<OptionsRoom *>(_roomClass);
	uint hiddenMarkers = 0;
	for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
		const Common::String &o = _currentRoom->getObjectName(s);
		if ((o == "OBJ_OPTIONS_NAIL" || o == "OBJ_OPTIONS_SWORDS") && _currentRoom->isHidden(s) && !_currentRoom->isEngineSprite(s))
			hiddenMarkers++;
	}
	debugC(3, kDebugScript, "options check entry: %d markers, %u hidden", opt->getMarkerCount(), hiddenMarkers);
	for (uint i = 0; i < OptionsRoom::kSliders && opt->getMarkerCount() == 6; i++) {
		float x1, y1, x2, y2;
		opt->getEnds(i, x1, y1, x2, y2);
		const int k = opt->getKnob(i);
		debugC(3, kDebugScript, "options check slider %u: %d,%d to %d,%d, volume %d, knob %.4f at %d,%d (%s, depth %d)", i, (int)x1, (int)y1,
		       (int)x2, (int)y2, kStart[i], opt->getValue(i), _currentRoom->getX(k), _currentRoom->getY(k),
		       _currentRoom->getAnim(k).c_str(), _currentRoom->getDepth(k));
	}

	// Dragging: grabbed 2 right and 3 down of where the knob is drawn, then
	// the mouse to points along and off the line (percent of the way, and
	// pixels across), then let go.
	static const int kPoints[][2] = { { -20, 0 }, { 25, 0 }, { 50, 15 }, { 50, -15 }, { 75, 40 }, { 130, 0 } };
	for (uint i = 0; i < OptionsRoom::kSliders && opt->getMarkerCount() == 6; i++) {
		for (uint end = 0; end < 2; end++) {
			// Each run from the starting volumes.
			for (uint v = 0; v < 3; v++)
				ConfMan.setInt(kVolumeKeys[v], kStart[v]);
			syncSoundSettings();
			freshClass("ROOM_Options");
			showRoom("ROOM_Options");
			opt = static_cast<OptionsRoom *>(_roomClass);
			_sound->stop();
			float fx1, fy1, fx2, fy2;
			opt->getEnds(i, fx1, fy1, fx2, fy2);
			const int x1 = (int)fx1, y1 = (int)fy1, x2 = (int)fx2, y2 = (int)fy2;
			const int k = opt->getKnob(i);
			_mousePos = Common::Point(_currentRoom->getX(k) + 2, _currentRoom->getY(k) + 3);
			_mouseDown = true;
			const bool grabbed = opt->click(k);
			Common::String out;
			// Each run goes to the points in order; the second ends past the
			// left end instead of the right.
			for (uint p = 0; p < ARRAYSIZE(kPoints); p++) {
				const int pct = end && p == ARRAYSIZE(kPoints) - 1 ? -50 : kPoints[p][0];
				const int across = kPoints[p][1];
				_mousePos = Common::Point(x1 + (x2 - x1) * pct / 100, y1 + (y2 - y1) * pct / 100 + across);
				tickOnce(next, movie);
				out += Common::String::format(" %d,%d:%.4f@%d,%d", _mousePos.x, _mousePos.y, opt->getValue(i), _currentRoom->getX(k),
				                              _currentRoom->getY(k));
			}
			_mouseDown = false;
			tickOnce(next, movie);
			const char *sample = opt->getSample(i);
			debugC(3, kDebugScript, "options check drag %u%s: grabbed %d,%s; let go %.4f, volume %d, dragging %d, hears %s", i, end ? " left" : "",
			       grabbed, out.c_str(), opt->getValue(i), ConfMan.getInt(kVolumeKeys[i]), opt->isDragging(i),
			       *sample && _sound->isClipPlaying(sample) ? sample : "-");
		}
	}
	_sound->stop();
	for (uint i = 0; i < 3; i++)
		ConfMan.setInt(kVolumeKeys[i], saved[i]);
	syncSoundSettings();

	// The credits: the villain's movie after the accusation.
	static const char *const kVillains[] = { "ARTIE", "GUMMY", "ICDOUBLE", "JENNY", "SHERIFF", "BRAD", "JESTER", "EWAN", "MARIA",
		"WIZARD", "NOBODY" };
	Common::String movies;
	for (uint i = 0; i < ARRAYSIZE(kVillains); i++) {
		setGameString("Whodunit", kVillains[i]);
		freshClass("ROOM_Credits");
		showRoom("ROOM_Big_Head");
		showRoom("ROOM_Credits");
		movies += Common::String::format(" %s:%s/%d", kVillains[i], _requestedRoom.empty() ? "-" : _requestedRoom.c_str(),
		                                 _requestedRoom.empty() ? -1 : _requestedMovie);
		_requestedRoom.clear();
	}
	debugC(3, kDebugScript, "credits check villains:%s", movies.c_str());

	// Then movie 58, then the roll; the ending for a signed-in player.
	auto roll = [&](bool ending, int skipAt) {
		freshClass("ROOM_Credits");
		showRoom("ROOM_Big_Head");
		showRoom("ROOM_Credits");
		_requestedRoom.clear();
		showRoom("ROOM_Credits");
		const Common::String asked = Common::String::format("%s/%d", _requestedRoom.empty() ? "-" : _requestedRoom.c_str(),
		                                                    _requestedRoom.empty() ? -1 : _requestedMovie);
		_requestedRoom.clear();
		_lastMovie = ending ? 58 : 1;
		_seenMovies.clear();
		_seenMovies[1] = true;
		signIn("CHECKER", 7);
		showRoom("ROOM_Credits");
		CreditsRoom *cr = static_cast<CreditsRoom *>(_roomClass);
		Room &room = *_currentRoom;
		auto part = [&]() {
			int w, h;
			room.getFirstCelSize(cr->getText(), w, h);
			return Common::String::format("%s %s text height %d, %d to scroll", room.getAnim(cr->getLogo()).c_str(),
			                              room.getAnim(cr->getText()).c_str(), h, cr->getRemaining());
		};
		debugC(3, kDebugScript, "credits check %s: movie 58 asks for %s; rolling %d, busy %d, %s", ending ? "ending" : "skip", asked.c_str(),
		       cr->getStage() == 0, cr->isBusy(), part().c_str());
		next.clear();
		movie = -1;
		int stage = 0;
		uint t = 0;
		Common::String parts;
		while (t < kMaxTicks) {
			t++;
			if ((int)t == skipAt)
				cr->skip();
			_sound->stop();
			const bool asks = tickOnce(next, movie);
			if (cr->getStage() != stage) {
				stage = cr->getStage();
				parts += Common::String::format(" [part %d at tick %u: %s]", stage, t, stage < 3 ? part().c_str() : "done");
			}
			if (t == 30)
				parts += Common::String::format(" [tick 30: text at y %d]", room.getY(cr->getText()));
			if (asks)
				break;
		}
		debugC(3, kDebugScript, "credits check %s:%s to %s at tick %u; player '%s', StartRoom %s, %u movies seen", ending ? "ending" : "skip",
		       parts.c_str(), next.c_str(), t, _playerName.c_str(), _startRoom.c_str(), _seenMovies.size());
	};
	roll(true, -1);
	roll(false, 40);

	// Back to no game.
	_sound->stop();
	newGame();
	_startRoom.clear();
	_profile = Common::INIFile();
	_lastMovie = -1;
	_seenMovies.clear();
	_checking = false;
	debugC(3, kDebugScript, "options and credits check: done");
}

void TerraglyphEngine::checkAccusation() {
	// The suspects and clues, and Big Head, driven through the engine: the
	// clues' buttons and hotspots, the pictures for met suspects, the clue
	// cards under the mouse, what Scrappy says, the idle line, the final
	// clue, each accusation's movie and reveal, and Big Head's lines.
	_checking = true;
	const bool showdown = getGameId() == "showdown";
	Common::String next;
	int movie;
	auto freshClass = [&](const char *name) {
		RoomClass *c;
		if (_roomClasses.tryGetVal(name, c)) {
			if (_roomClass == c)
				_roomClass = nullptr;
			delete c;
			_roomClasses.erase(name);
		}
	};
	const Common::String game = getFirstGameRoom();
	// A game with three clues, in slots 0, 1 and 3, and three suspects met.
	static const char *const kClues[2][3] = { { "ARTIE_MAP", "JENNY_COMPACT", "SHERIFF_SPURS" },
		{ "EWAN_FILM", "BRAD_COAT", "WIZARD_WAND" } };
	static const uint kSlots[] = { 0, 1, 3 };
	auto setup = [&](bool final) {
		newGame();
		setGameString("Whodunit", SuspectChooserRoom::getSuspect(getGameId(), 3));
		for (uint i = 0; i < 3; i++)
			setGameString(Common::String::format("CluesFound%u", kSlots[i]), kClues[showdown ? 0 : 1][i]);
		setGameFlag("FinalClue", final);
		_inventory->meetSuspect(SuspectChooserRoom::getSuspect(getGameId(), 0));
		_inventory->meetSuspect(SuspectChooserRoom::getSuspect(getGameId(), 2));
		_inventory->meetSuspect(SuspectChooserRoom::getSuspect(getGameId(), 3));
	};
	auto open = [&]() {
		freshClass("ROOM_Suspect_Chooser");
		_sound->stop();
		showRoom(game);
		showRoom("ROOM_Suspect_Chooser");
		_hover = -1;
		_mouseDown = false;
		return static_cast<SuspectChooserRoom *>(_roomClass);
	};
	auto heard = [&](const Common::String &line) {
		return line.empty() ? Common::String("-") : _sound->isClipPlaying(line) ? line : line + " (missing)";
	};

	for (int final = 0; final <= 1; final++) {
		setup(final);
		SuspectChooserRoom *sc = open();
		Room &room = *_currentRoom;
		const char *tag = final ? "final" : "clues";
		Common::String out;
		for (uint i = 0; i < sc->getClueCount(); i++) {
			const int b = sc->getButtonSprite(sc->getClueButton(i)), h = sc->getButtonSprite(sc->getHotspotButton(i));
			out += Common::String::format(" [%s at %d,%d; %s hit %d]", room.getAnim(b).c_str(), room.getX(b), room.getY(b), room.getAnim(h).c_str(),
			                              room.hasStepPolygon(h) ? 2 : 1);
		}
		Common::String pictures;
		for (uint p = 0; p < 5; p++)
			pictures += sc->getPictureButton(p) >= 0 ? Common::String::format(" %u:%s", p + 1, SuspectChooserRoom::getSuspect(getGameId(), p)) : "";
		int exitShown = -1;
		for (uint s = 0; s < room.getSpriteCount(); s++) {
			if (!room.isEngineSprite(s) && room.getAnim(s).hasSuffix("EXITICON"))
				exitShown = !room.isHidden(s);
		}
		debugC(3, kDebugScript, "accusation check %s: back to %s, says %s, %u clues:%s; pictures:%s; final %s, final hotspot %s; info %s; exit %d",
		       tag, sc->getReturnRoom().c_str(), heard(sc->getIntroLine()).c_str(), sc->getClueCount(), out.c_str(), pictures.c_str(),
		       sc->getFinalButton() >= 0 ? "yes" : "no", sc->getFinalHotspot() >= 0 ? room.getAnim(sc->getButtonSprite(sc->getFinalHotspot())).c_str() : "-",
		       sc->getInfoSprite() >= 0 ? (room.isHidden(sc->getInfoSprite()) ? "hidden" : "shown") : "none", exitShown);

		// The clue cards: each clue and each hotspot under the mouse, the
		// final clue's, and nothing.
		Common::String cards;
		auto card = [&](int sprite) {
			_hover = sprite;
			tickOnce(next, movie);
			const int info = sc->getInfoSprite();
			cards += Common::String::format(" %s:%s", sprite >= 0 ? room.getLabel(sprite).c_str() : "-",
			                                info >= 0 && !room.isHidden(info) ? room.getAnim(info).c_str() : "-");
		};
		for (uint i = 0; i < sc->getClueCount(); i++) {
			card(sc->getButtonSprite(sc->getClueButton(i)));
			card(sc->getButtonSprite(sc->getHotspotButton(i)));
		}
		if (final) {
			card(sc->getButtonSprite(sc->getFinalButton()));
			card(sc->getButtonSprite(sc->getFinalHotspot()));
		}
		card(-1);
		debugC(3, kDebugScript, "accusation check %s cards:%s", tag, cards.c_str());

		// Scrappy: each clue, each hotspot, the final clue's, and the met
		// suspects (before the final clue).
		Common::String lines;
		auto click = [&](int sprite) {
			_sound->stop();
			_hover = sprite;
			sc->click(sprite);
			lines += " " + heard(sc->getLastLine());
		};
		for (uint i = 0; i < sc->getClueCount(); i++) {
			click(sc->getButtonSprite(sc->getClueButton(i)));
			click(sc->getButtonSprite(sc->getHotspotButton(i)));
		}
		if (final) {
			click(sc->getButtonSprite(sc->getFinalButton()));
			click(sc->getButtonSprite(sc->getFinalHotspot()));
		} else {
			for (uint p = 0; p < 5; p++) {
				if (sc->getPictureButton(p) >= 0)
					click(sc->getButtonSprite(sc->getPictureButton(p)));
			}
		}
		_hover = -1;
		debugC(3, kDebugScript, "accusation check %s scrappy:%s", tag, lines.c_str());

		// The idle line.
		sc = open();
		_sound->stop();
		int idleAt = -1;
		for (int t = 1; t <= 800 && idleAt < 0; t++) {
			tickOnce(next, movie);
			if (sc->getLastLine() == "Suspect_and_Clues.SHAGGY.Click_On_Back_Button")
				idleAt = t;
		}
		debugC(3, kDebugScript, "accusation check %s idle: %d", tag, idleAt);
	}

	// A clue just found: input held until Scrappy names the newest.
	setup(false);
	setNewClue(true);
	SuspectChooserRoom *sc = open();
	const bool busy = sc->isBusy();
	_sound->stop();
	tickOnce(next, movie);
	debugC(3, kDebugScript, "accusation check new clue: busy %d, then %s, busy %d", busy, sc->getLastLine().c_str(), sc->isBusy());

	// The way back, driven by a CLICK on the exit button — the path the real
	// game uses. A direct sc->leaveBy(...) here passed while the shipped build
	// soft-locked, because the exit had art and the exit cursor but was never
	// wired to a click handler (WP-080): a regression shows as "button -1 ...
	// to -".
	setup(false);
	sc = open();
	next.clear();
	const int exitButton = sc->getExitButton();
	_hover = exitButton >= 0 ? sc->getButtonSprite(exitButton) : -1;
	sc->click(_hover);
	_hover = -1;
	uint t = 0;
	while (t < 100 && !tickOnce(next, movie))
		t++;
	debugC(3, kDebugScript, "accusation check exit: button %d, click to %s", exitButton, next.empty() ? "-" : next.c_str());

	// Each suspect accused: the movie, then the reveal.
	Common::String accused;
	for (uint p = 0; p < 5; p++) {
		setup(true);
		for (uint q = 0; q < 5; q++)
			_inventory->meetSuspect(SuspectChooserRoom::getSuspect(getGameId(), q));
		sc = open();
		_requestedRoom.clear();
		sc->click(sc->getButtonSprite(sc->getPictureButton(p)));
		const Common::String asked = Common::String::format("%s/%d", _requestedRoom.empty() ? "-" : _requestedRoom.c_str(), _requestedMovie);
		_requestedRoom.clear();
		showRoom("ROOM_Suspect_Chooser");
		// The real loop ticks the room once more before it changes.
		next.clear();
		tickOnce(next, movie);
		accused += Common::String::format(" [%s: %s, then %s %s on %s, then %s]", SuspectChooserRoom::getSuspect(getGameId(), p), asked.c_str(),
		                                  next.c_str(), _bigHeadScene.c_str(), _bigHeadBackground.c_str(), _bigHeadNext.c_str());
		_requestedRoom.clear();
	}
	debugC(3, kDebugScript, "accusation check accused:%s", accused.c_str());

	// Big Head: the right reveal, line by line, each line ended at once.
	setup(true);
	startBigHead(SuspectChooserRoom::getRevealScene(getGameId(), getGameString("Whodunit"), true), showdown ? "BIG_HEAD_BG_P03" : "BIG_HEAD_BG_P16",
	             "ROOM_Credits");
	_requestedRoom.clear();
	freshClass("ROOM_Big_Head");
	showRoom("ROOM_Big_Head");
	BigHeadRoom *bh = static_cast<BigHeadRoom *>(_roomClass);
	Room &room = *_currentRoom;
	auto sprite = [&](int s) {
		return Common::String::format("%s/%s%s%s", room.getObjectName(s).c_str(), room.getAnim(s).c_str(),
		                              room.getDepth(s) ? Common::String::format(" depth %d", room.getDepth(s)).c_str() : "",
		                              room.isHidden(s) ? " hidden" : "");
	};
	debugC(3, kDebugScript, "accusation check big head: %s first; mouth %s, body %s, partner %s %s, background %s/%s; busy %d",
	       bh->getSpeaker().c_str(), sprite(bh->getMouth()).c_str(), sprite(bh->getBody()).c_str(), sprite(bh->getPartnerMouth()).c_str(),
	       sprite(bh->getPartnerBody()).c_str(), room.getObjectName(bh->getBackground()).c_str(), room.getAnim(bh->getBackground()).c_str(),
	       bh->isBusy());
	Common::String said;
	next.clear();
	movie = -1;
	t = 0;
	int line = 0;
	while (t < 400) {
		t++;
		const bool asks = tickOnce(next, movie);
		if (bh->getLine() != line && !bh->getLineClip().empty()) {
			line = bh->getLine();
			said += Common::String::format(" [%d %s%s%s; %s]", line, bh->getSpeaker().c_str(),
			                               bh->getPartner().empty() ? "" : " with ", bh->getPartner().c_str(), bh->getBackgroundAnim().c_str());
			_sound->stop();
		}
		if (asks)
			break;
	}
	debugC(3, kDebugScript, "accusation check big head lines:%s; then %s", said.c_str(), next.c_str());

	_sound->stop();
	newGame();
	_startRoom.clear();
	_profile = Common::INIFile();
	_bigHeadScene.clear();
	_bigHeadBackground.clear();
	_bigHeadNext.clear();
	_checking = false;
	debugC(3, kDebugScript, "accusation check: done");
}

void TerraglyphEngine::checkMusicFade() {
	// The music's fade, driven through the engine: the steps of each fade
	// the original starts, where the rooms start them, and the music's
	// channel volume at a percent.
	_checking = true;
	Common::String next;
	int movie;
	auto changes = [&](uint ticks) {
		Common::String out;
		uint last = _sound->getMusicPercent();
		for (uint t = 1; t <= ticks; t++) {
			_sound->tickMusicFade();
			if (_sound->getMusicPercent() != last) {
				last = _sound->getMusicPercent();
				out += Common::String::format(" %u:%u", t, last);
			}
		}
		return out;
	};

	// The steps: down to 90 every 2 ticks from 100, then up to 100 every 4,
	// down again, cut short by up every 3, and down from 90 (already there).
	_sound->cancelMusicFade();
	_sound->fadeMusic(90, 2, false);
	debugC(3, kDebugScript, "fade check down 90/2:%s", changes(30).c_str());
	_sound->fadeMusic(100, 4, true);
	debugC(3, kDebugScript, "fade check up 100/4:%s", changes(50).c_str());
	_sound->fadeMusic(90, 2, false);
	const Common::String partway = changes(9);
	_sound->fadeMusic(100, 3, true);
	debugC(3, kDebugScript, "fade check down 90/2 for 9 ticks:%s, then up 100/3:%s", partway.c_str(), changes(40).c_str());
	_sound->fadeMusic(90, 2, false);
	changes(30);
	_sound->fadeMusic(90, 2, false);
	const Common::String at90Steps = changes(10);
	debugC(3, kDebugScript, "fade check down 90/2 at 90:%s, fading %d", at90Steps.c_str(), _sound->isMusicFading());
	_sound->fadeMusic(80, 2, false);
	changes(4);
	_sound->cancelMusicFade();
	debugC(3, kDebugScript, "fade check cancelled at %u%%: %s", _sound->getMusicPercent(), _sound->describeMusicFade().c_str());

	// The music's channel at a percent: its clip's volume, scaled.
	_sound->stop();
	_sound->fadeMusic(90, 1, false);
	changes(20);
	const Common::String clip = getGameId() == "showdown" ? "Suspect.Music" : "Track6.Music";
	_sound->play(clip, true);
	const uint volumeAt90 = _sound->getMusicVolume();
	_sound->cancelMusicFade();
	debugC(3, kDebugScript, "fade check %s: clip volume %u, at 90%% %u, at 100%% %u", clip.c_str(), _sound->getMusicClipVolume(), volumeAt90,
	       _sound->getMusicVolume());
	_sound->stop();

	// Where the rooms start them: a room's load, a scene starting and
	// ending, the title, and Big Head's opening.
	newGame();
	_sound->cancelMusicFade();
	showRoom(getFirstGameRoom());
	const Common::String load = _sound->describeMusicFade();
	_script->skip();
	_sound->cancelMusicFade();
	_script->startScene("Check.Scene_", true);
	const Common::String start = _sound->describeMusicFade();
	_script->skip();
	debugC(3, kDebugScript, "fade check rooms: load %s, scene start %s, scene end %s", load.c_str(), start.c_str(),
	       _sound->describeMusicFade().c_str());
	RoomClass *c;
	if (_roomClasses.tryGetVal("ROOM_Title_Screen", c)) {
		if (_roomClass == c)
			_roomClass = nullptr;
		delete c;
		_roomClasses.erase("ROOM_Title_Screen");
	}
	_sound->fadeMusic(80, 2, false);
	changes(6);
	for (int visit = 1; visit <= 4; visit++) {
		_requestedRoom.clear();
		showRoom("ROOM_Title_Screen");
	}
	debugC(3, kDebugScript, "fade check title: %u%%, %s", _sound->getMusicPercent(), _sound->describeMusicFade().c_str());
	_sound->stop();

	// Big Head: the opening starts 100 ticks in, and the music goes down.
	setGameString("Whodunit", SuspectChooserRoom::getSuspect(getGameId(), 3));
	startBigHead(SuspectChooserRoom::getRevealScene(getGameId(), getGameString("Whodunit"), true), getGameId() == "showdown" ? "BIG_HEAD_BG_P03" : "BIG_HEAD_BG_P16",
	             "ROOM_Credits");
	_requestedRoom.clear();
	if (_roomClasses.tryGetVal("ROOM_Big_Head", c)) {
		if (_roomClass == c)
			_roomClass = nullptr;
		delete c;
		_roomClasses.erase("ROOM_Big_Head");
	}
	_sound->cancelMusicFade();
	showRoom("ROOM_Big_Head");
	BigHeadRoom *bh = static_cast<BigHeadRoom *>(_roomClass);
	int started = -1, firstLine = -1, at90 = -1;
	for (int t = 1; t <= 200 && at90 < 0; t++) {
		tickOnce(next, movie);
		if (started < 0 && bh->isStarted())
			started = t;
		if (firstLine < 0 && bh->getLine() == 1)
			firstLine = t;
		if (_sound->getMusicPercent() == 90)
			at90 = t;
		_sound->stopClip(bh->getLineClip());
	}
	debugC(3, kDebugScript, "fade check big head: opening at tick %d, line 1 at tick %d, music at 90%% on tick %d", started, firstLine, at90);

	_sound->stop();
	_sound->cancelMusicFade();
	newGame();
	_startRoom.clear();
	_profile = Common::INIFile();
	_bigHeadScene.clear();
	_bigHeadBackground.clear();
	_bigHeadNext.clear();
	_checking = false;
	debugC(3, kDebugScript, "fade check: done");
}

Common::String TerraglyphEngine::getFirstGameRoom() const {
	// The level select's rooms: Showdown's ROOM_P01_Town_Center, Phantom's
	// ROOM_P01_Drawbridge.
	for (uint i = 0; i < _art->getRoomCount(); i++) {
		if (_art->getRoomName(i).hasPrefix("ROOM_P01_"))
			return _art->getRoomName(i);
	}
	return _art->getRoomName(0);
}

bool TerraglyphEngine::showRoom(const Common::String &name) {
	const Common::String from = _currentRoom ? _currentRoom->getName() : Common::String();
	if (!_currentRoom)
		return false;
	// Hotspot Magnet's hold and pending release end in the room left (6.2).
	resetMagnetInput("a room change");
	// The room left hears of it (vtable +0x10, from the room unload 0x435CD0).
	if (_roomClass)
		_roomClass->roomLeft();
	// Then the unload stops the effects and the voice lines, not the music
	// (0x434E10).
	if (_sound)
		_sound->stopEffects();
	// The room's own class sees each placement first (vtable +0x18).
	RoomClass *roomClass = _inventory ? getRoomClass(name) : nullptr;
	_currentRoom->setPlacementHook(roomClass);
	const bool loaded = _currentRoom->load(name);
	_currentRoom->setPlacementHook(nullptr);
	// Hotspot Magnet's points belong to the room's sprites.
	_magnetPoints.clear();
	_magnetRoomEntries++;
	if (!loaded)
		return false;
	// 0x40B920 (game +0x48): the profile's StartRoom is the last room that
	// isn't a menu.
	if (!isMenuRoom(name))
		_startRoom = name;
	// The setup the room's class gave it (0x40B0F0): the music first.
	const RoomSetup setup = getRoomSetup(getGameId(), name);
	if (_music)
		_music->enterRoom(setup.music);
	if (_script) {
		_script->enter();
		_script->setHooks(roomClass);
	}
	if (_inventory)
		_inventory->enterRoom();
	// The end of the base entry: the opening and the timers (vtable +0x3C).
	if (_script)
		_script->setup(setup.opening, setup.snacksNeeded, from);
	_hover = _lastHover = -1;
	_currentRoom->setCursor("ANIM_CURSORARROW");
	// The room's own class, after the base entry.
	_requestedRoom.clear();
	_roomClass = roomClass;
	if (_roomClass)
		_roomClass->enter(from);
	// The room's Hotspot Magnet mode, unless it keeps the player's (H10).
	if (_magnetOn && !(_roomClass && _roomClass->keepsMode()))
		setMagnetMode(_roomClass ? _roomClass->startMode() : HotspotMagnet::kModeMagnet, name.c_str());
	// The load ends with the music coming up to full (0x435DC0 -> 0x434F30),
	// after the room's entry.
	if (_sound)
		_sound->fadeMusic(100, 3, true);

	_system->fillScreen(0);
	// A class that asks for another room at once (the title's movies) isn't
	// shown first.
	if (_requestedRoom.empty())
		drawRoom();
	_tickBase = _system->getMillis();
	_ticksDone = 0;

	if (debugChannelSet(1, kDebugGraphics))
		debugC(1, kDebugGraphics, "room %s drawn, %dx%d md5 %s", name.c_str(), _room.w, _room.h, hashSurface(_room).c_str());

	// The signed-in player's profile is written as each game room starts.
	// (When the original writes <name>.sav, game vtable +0x54, isn't
	// traced.) Not while the player's own save loads: it holds this state
	// already, and writing it would change the file under the load, which
	// reads the save's header once the room is up.
	if (!isMenuRoom(name) && _playerSlot >= 0 && !_checking && _inventory) {
		if (_loadingSave) {
			debugC(1, kDebugScript, "player %s not saved in slot %d: the slot is loading", _playerName.c_str(), _playerSlot);
		} else {
			const Common::Error err = saveGameState(_playerSlot, _playerName);
			debugC(1, kDebugScript, "player %s saved in slot %d: %s", _playerName.c_str(), _playerSlot, err.getDesc().c_str());
		}
	}
	return true;
}

void TerraglyphEngine::checkAllExits() {
	// Every exit of every room: its scene's lines as they resolve now, then
	// the walk-off with the scene skipped, tick by tick until the room
	// changes.
	const uint kMaxTicks = 10000;
	uint exits = 0, stuck = 0;
	Room room(*_art, _objectIni);
	RoomScript script(room, *_sound, _objectIni);
	for (uint i = 0; i < _art->getRoomCount(); i++) {
		const Common::String name = _art->getRoomName(i);
		if (!room.load(name))
			continue;
		script.enter();
		debugC(3, kDebugScript, "exit check %s characters %s", name.c_str(), script.describeCharacters().c_str());
		Common::Array<Common::String> objects;
		for (uint s = 0; s < room.getSpriteCount(); s++) {
			if (!room.getDestination(s).empty())
				objects.push_back(room.getObjectName(s));
		}
		for (uint k = 0; k < objects.size(); k++) {
			RoomScript::Exit exit = script.readExit(objects[k]);
			const Common::String lines = script.describeScene(exit.scene);
			room.load(name);
			script.enter();
			exit.scene.clear();
			script.startExit(exit);
			Common::String to;
			int movie = -1;
			uint t = 0;
			while (t < kMaxTicks && !script.getNextRoom(to, movie)) {
				room.tick();
				script.tick();
				_sound->tickClock();
				t++;
			}
			exits++;
			if (!script.getNextRoom(to, movie)) {
				stuck++;
				debugC(3, kDebugScript, "exit check %s %s STUCK", name.c_str(), objects[k].c_str());
				continue;
			}
			debugC(3, kDebugScript, "exit check %s %s lines [%s] walks [%s] to %s at tick %u movie %d", name.c_str(),
			       objects[k].c_str(), lines.c_str(), script.getWalkLog().c_str(), to.c_str(), script.getTick() - 1, movie);
		}
	}
	debugC(3, kDebugScript, "exit check: %u exits, %u stuck", exits, stuck);
}

void TerraglyphEngine::checkAllClickables() {
	// Every clickable of every room, clicked twice from a fresh room: what
	// each click plays and sounds, the state it moves to, and how many ticks
	// until the object rests. The ghost is off.
	const uint kMaxTicks = 10000;
	uint clicks = 0, stuck = 0;
	Room room(*_art, _objectIni);
	RoomScript script(room, *_sound, _objectIni);
	for (uint i = 0; i < _art->getRoomCount(); i++) {
		const Common::String name = _art->getRoomName(i);
		if (!room.load(name))
			continue;
		Common::Array<uint> sprites;
		for (uint s = 0; s < room.getSpriteCount(); s++) {
			if (room.isClickable(s))
				sprites.push_back(s);
		}
		for (uint k = 0; k < sprites.size(); k++) {
			room.load(name);
			script.resetClickableStates();
			script.enter();
			for (int n = 1; n <= 2; n++) {
				// A sprite that selects no frame can't be hit, so it can't be
				// clicked.
				if (!room.hasFrame(sprites[k])) {
					debugC(3, kDebugScript, "click %s %s %d gone", name.c_str(), room.getObjectName(sprites[k]).c_str(), n);
					break;
				}
				script.clickClickable(sprites[k]);
				room.tick();
				script.tick();
				_sound->tickClock();
				const uint32 fired = script.getTick() - 1;
				uint t = 0;
				while (t < kMaxTicks && script.isClickablePlaying(sprites[k])) {
					room.tick();
					script.tick();
					_sound->tickClock();
					t++;
				}
				clicks++;
				if (script.isClickablePlaying(sprites[k])) {
					stuck++;
					debugC(3, kDebugScript, "click %s %s %d STUCK", name.c_str(), room.getObjectName(sprites[k]).c_str(), n);
					break;
				}
				debugC(3, kDebugScript, "click %s %s %d %s rest %u", name.c_str(), room.getObjectName(sprites[k]).c_str(), n,
				       script.getClickLog().c_str(), script.getTick() - 1 - fired);
			}
		}
	}
	debugC(3, kDebugScript, "click check: %u clicks, %u stuck", clicks, stuck);
}

void TerraglyphEngine::checkAllInventory() {
	// The toolbar driving in and out; then, from a new game and a fresh
	// room, a click on every inventory object, and on every requires object
	// with the arrow, with the item it asks for, and with another item. The
	// wrong-item line goes to the first speaker present (no random draw).
	const uint kMaxTicks = 2000;
	Room room(*_art, _objectIni);
	RoomScript script(room, *_sound, _objectIni);
	Inventory inv(room, *_sound, script, _objectIni);
	uint checks = 0, stuck = 0;

	struct Ticker {
		Room &room;
		RoomScript &script;
		Inventory &inv;
		Sound &sound;
		void tick() {
			room.tick();
			inv.tickObjects();
			script.tick();
			inv.tickGame();
			sound.tickClock();
		}
		void enter(const Common::String &name) {
			room.load(name);
			script.enter();
			inv.enterRoom();
		}
		// Ticks until the toolbar is in @p state, or -1.
		int until(Inventory::State state, uint max) {
			for (uint t = 1; t <= max; t++) {
				tick();
				if (inv.getState() == state)
					return t;
			}
			return -1;
		}
	} run = { room, script, inv, *_sound };

	// Whether each room shows the toolbar on entry, or its class hides it
	// (0x407CC0).
	uint hiddenRooms = 0;
	for (uint i = 0; i < _art->getRoomCount(); i++) {
		const Common::String name = _art->getRoomName(i);
		inv.reset();
		run.enter(name);
		const bool shown = inv.getState() != Inventory::kStateBusy;
		hiddenRooms += !shown;
		debugC(3, kDebugScript, "inventory check room %s toolbar %s at x %d", name.c_str(), shown ? "shown" : "hidden",
		       inv.getVanX());
	}
	debugC(3, kDebugScript, "inventory check rooms: %u of %u hide the toolbar", hiddenRooms, _art->getRoomCount());

	// The inventory objects by name, and the cursor each gives.
	Common::Array<Common::String> items;
	Common::HashMap<Common::String, Common::String> cursorOf;
	const Common::INIFile::SectionList sections = _objectIni.getSections();
	for (Common::INIFile::SectionList::const_iterator it = sections.begin(); it != sections.end(); ++it) {
		Common::String id, cursor;
		if (!_objectIni.getKey("ID", it->name, id))
			continue;
		id.trim();
		if (!id.equalsIgnoreCase("inventoryobject") || !_objectIni.getKey("usecursor", it->name, cursor))
			continue;
		cursor.trim();
		items.push_back(it->name);
		cursorOf[it->name] = cursor;
	}
	Common::sort(items.begin(), items.end());

	// The toolbar, in the first room that shows it (Phantom's first room,
	// P31_KST, never builds it).
	Common::String first = _art->getRoomName(0);
	for (uint i = 0; i < _art->getRoomCount() && isToolbarHidden(first); i++)
		first = _art->getRoomName(i);
	inv.reset();
	run.enter(first);
	debugC(3, kDebugScript, "inventory check toolbar parked %s", inv.describeToolbar().c_str());
	inv.click(inv.getVanSprite());
	const int in = run.until(Inventory::kStateOpen, kMaxTicks);
	debugC(3, kDebugScript, "inventory check toolbar open after %d ticks at x %d %s", in, inv.getVanX(), inv.describeToolbar().c_str());
	inv.click(inv.getVanSprite());
	const int out = run.until(Inventory::kStateParked, kMaxTicks);
	debugC(3, kDebugScript, "inventory check toolbar parked after %d ticks [%s]", out, inv.takeLog().c_str());
	checks++;
	if (in < 0 || out < 0)
		stuck++;

	for (uint i = 0; i < _art->getRoomCount(); i++) {
		const Common::String name = _art->getRoomName(i);
		if (!room.load(name))
			continue;
		Common::Array<uint> pickups, requiresObjs;
		for (uint s = 0; s < room.getSpriteCount(); s++) {
			if (room.isInventoryObject(s))
				pickups.push_back(s);
			else if (room.isRequiresObject(s))
				requiresObjs.push_back(s);
		}

		for (uint k = 0; k < pickups.size(); k++) {
			inv.reset();
			run.enter(name);
			const Common::String obj = room.getObjectName(pickups[k]);
			inv.takeLog();
			inv.click(pickups[k]);
			uint t = 0;
			Common::String next;
			int movie = -1;
			while (t < kMaxTicks && !inv.hasItem(obj)) {
				run.tick();
				t++;
			}
			const bool movieWait = inv.getNextRoom(next, movie);
			checks++;
			if (!inv.hasItem(obj))
				stuck++;
			const bool hidden = room.isHidden(pickups[k]);
			const int x = inv.getVanX();
			Common::String log = inv.takeLog();
			run.enter(name);
			debugC(3, kDebugScript, "inventory check pickup %s %s: [%s] in %u ticks, slot %s, toolbar x %d, %s, %s%s", name.c_str(),
			       obj.c_str(), log.c_str(), t, inv.getSlot(0).c_str(), x,
			       hidden ? "hidden" : "shown", room.isHidden(pickups[k]) ? "hidden on return" : "shown on return",
			       movieWait ? Common::String::format(", then movie %d and %s", movie, next.c_str()).c_str() : "");
		}

		for (uint k = 0; k < requiresObjs.size(); k++) {
			const Common::String obj = room.getObjectName(requiresObjs[k]);
			Common::String required;
			_objectIni.getKey("requiredanim", obj, required);
			required.trim();

			// The arrow.
			inv.reset();
			run.enter(name);
			inv.takeLog();
			inv.click(requiresObjs[k]);
			run.tick();
			Common::String line = Common::String::format("arrow [%s] cursor %s", inv.takeLog().c_str(), inv.getCursor().c_str());

			// The item it asks for, then another.
			for (int pass = 0; pass < 2; pass++) {
				// The first item, by name, that gives the cursor (pass 0) or
				// another (pass 1).
				Common::String item;
				for (uint n = 0; n < items.size() && item.empty(); n++) {
					if ((cursorOf[items[n]] == required) == (pass == 0))
						item = items[n];
				}
				if (item.empty()) {
					line += Common::String::format("; no item gives %s", required.c_str());
					continue;
				}
				inv.reset();
				run.enter(name);
				inv.addItem(item);
				// In a room that hides the toolbar, adding an item clears the
				// flag (0x406DD0) and the van comes back only as far as
				// parked, where a slot still takes a click (0x406A70).
				const int open = run.until(isToolbarHidden(name) ? Inventory::kStateParked : Inventory::kStateOpen, kMaxTicks);
				inv.takeLog();
				inv.click(inv.getItemSprite(0));
				run.tick();
				const Common::String held = inv.getCursor();
				inv.click(requiresObjs[k]);
				run.tick();
				const Common::String after = inv.getCursor();
				run.tick();
				checks++;
				if (open < 0)
					stuck++;
				line += Common::String::format("; %s %s held %s [%s] cursor %s", pass == 0 ? "item" : "other", item.c_str(), held.c_str(),
				                               inv.takeLog().c_str(), after.c_str());
			}
			debugC(3, kDebugScript, "inventory check requires %s %s (%s): %s", name.c_str(), obj.c_str(), required.c_str(), line.c_str());
			checks++;
		}
	}
	debugC(3, kDebugScript, "inventory check: %u checks, %u stuck", checks, stuck);
}

void TerraglyphEngine::checkAllHints() {
	// From a new game and a fresh room each time: Scrappy's hint for every
	// exit, and for every character with a hint clip once met; a snack for
	// every Scooby and Shaggy, and the ticks until they are idle again;
	// and the empty snack box. No random draws: the first choice each time.
	const uint kMaxTicks = 2000;
	Room room(*_art, _objectIni);
	RoomScript script(room, *_sound, _objectIni);
	Inventory inv(room, *_sound, script, _objectIni);
	uint hints = 0, snacks = 0, stuck = 0;
	struct Ticker {
		Room &room;
		RoomScript &script;
		Inventory &inv;
		Sound &sound;
		void tick() {
			room.tick();
			inv.tickObjects();
			script.tick();
			inv.tickGame();
			sound.tickClock();
		}
		void fresh(const Common::String &name) {
			inv.reset();
			room.load(name);
			script.enter();
			inv.enterRoom();
			inv.takeLog();
		}
		// As the engine does: the cursor over the sprite, a hint if one
		// shows, then the click on the next tick.
		void click(int sprite) {
			inv.cursorShown(inv.getCursorFor(sprite));
			inv.clickHint(sprite);
			inv.click(sprite);
			tick();
		}
	} run = { room, script, inv, *_sound };

	// The empty snack box, in the first room.
	run.fresh(_art->getRoomName(0));
	inv.setSnacks(0);
	run.click(inv.getSnackBoxSprite());
	debugC(3, kDebugScript, "hint check empty snack box: [%s] cursor %s", inv.takeLog().c_str(), inv.getCursor().c_str());
	_sound->stop();
	inv.reset();

	for (uint i = 0; i < _art->getRoomCount(); i++) {
		const Common::String name = _art->getRoomName(i);
		if (!room.load(name))
			continue;
		Common::Array<uint> exits;
		for (uint s = 0; s < room.getSpriteCount(); s++) {
			if (!room.getDestination(s).empty())
				exits.push_back(s);
		}
		script.enter();
		Common::Array<Common::String> people;
		for (uint c = 0; c < script.getCharacters().size(); c++) {
			const Character &ch = script.getCharacters()[c];
			if (ch.getSprite() >= 0)
				people.push_back(ch.getName());
		}

		// Hints: exits, then characters with a hint clip.
		for (uint k = 0; k < exits.size() + people.size(); k++) {
			run.fresh(name);
			int sprite;
			Common::String what;
			if (k < exits.size()) {
				sprite = exits[k];
				what = room.getObjectName(sprite);
			} else {
				const Common::String person = people[k - exits.size()];
				if (!_sound->findClip("Global.Scrappy." + person))
					continue;
				Character *c = script.getCharacter(person.c_str());
				sprite = c->getSprite();
				what = person;
				inv.meetSuspect(person);
			}
			run.click(inv.getScrappySprite());
			const Common::String shown = inv.getCursorFor(sprite);
			run.click(sprite);
			hints++;
			debugC(3, kDebugScript, "hint check %s %s: shows %s [%s] cursor %s", name.c_str(), what.c_str(), shown.c_str(),
			       inv.takeLog().c_str(), inv.getCursor().c_str());
			_sound->stop();
		}

		// Snacks.
		static const char *const kEaters[] = { "SCOOBY", "SHAGGY" };
		for (uint e = 0; e < ARRAYSIZE(kEaters); e++) {
			run.fresh(name);
			Character *c = script.getCharacter(kEaters[e]);
			if (!c)
				continue;
			run.click(inv.getSnackBoxSprite());
			const Common::String held = inv.getCursor();
			run.click(c->getSprite());
			uint t = 0;
			while (t < kMaxTicks && c->getState() != Character::kStateIdle) {
				run.tick();
				t++;
			}
			snacks++;
			if (c->getState() != Character::kStateIdle)
				stuck++;
			debugC(3, kDebugScript, "snack check %s %s: held %s [%s] idle after %u ticks, %u left, cursor %s", name.c_str(),
			       kEaters[e], held.c_str(), inv.takeLog().c_str(), t, inv.getSnacks(), inv.getCursor().c_str());
			_sound->stop();
		}
	}
	inv.reset();
	debugC(3, kDebugScript, "hint check: %u hints, %u snacks, %u stuck", hints, snacks, stuck);
}

void TerraglyphEngine::checkAllRooms() {
	// Each room at tick 0 and after kCheckTicks ticks, when a sprite at 3
	// ticks per step shows step 12 mod its step count.
	const uint kCheckTicks = 37;
	uint bad = 0;
	Graphics::Surface surface;
	Room room(*_art, _objectIni);
	for (uint i = 0; i < _art->getRoomCount(); i++) {
		const Common::String name = _art->getRoomName(i);
		if (!room.load(name)) {
			debugC(3, kDebugGraphics, "room check %s BAD", name.c_str());
			bad++;
			continue;
		}
		room.draw(surface);
		debugC(3, kDebugGraphics, "room check %s %dx%d md5 %s", name.c_str(), surface.w, surface.h, hashSurface(surface).c_str());
		debugC(3, kDebugGraphics, "room check %s order %s", name.c_str(), room.getOrder().c_str());

		if (debugChannelSet(3, kDebugInput)) {
			// Hit-test a 4-pixel grid; hash the hit labels in row order.
			Common::String hits;
			uint points = 0, misses = 0;
			for (int y = 0; y < surface.h; y += 4) {
				for (int x = 0; x < surface.w; x += 4) {
					const int hit = room.hitTest(x, y);
					hits += hit >= 0 ? room.getLabel(hit) : Common::String("-");
					hits += '\n';
					points++;
					misses += hit < 0;
				}
			}
			Common::MemoryReadStream stream((const byte *)hits.c_str(), hits.size());
			debugC(3, kDebugInput, "hit check %s %u points %u misses md5 %s", name.c_str(), points, misses,
			       Common::computeStreamMD5AsString(stream).c_str());
		}
		for (uint t = 0; t < kCheckTicks; t++)
			room.tick();
		room.draw(surface);
		debugC(3, kDebugGraphics, "room check %s t%u md5 %s", name.c_str(), kCheckTicks, hashSurface(surface).c_str());
	}
	surface.free();
	debugC(3, kDebugGraphics, "room check: %u rooms, %u bad", _art->getRoomCount(), bad);
}

} // End of namespace Terraglyph
