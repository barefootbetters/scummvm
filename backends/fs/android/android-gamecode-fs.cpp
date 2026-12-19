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


#include <errno.h>

#include "backends/platform/android/jni-android.h"
#include "backends/fs/android/android-fs-factory.h"
#include "backends/fs/android/android-gamecode-fs.h"
#include "common/config-manager.h"
#include "common/translation.h"

bool GameCodeFakeNode::isWanted(bool remove) {
	// Not hasKey(): a packaged app's name is a registered default (tvapp.ini)
	if (ConfMan.get("app_name").empty())
		return false;
	return !remove || JNI::hasGameCode();
}

GameCodeFakeNode::~GameCodeFakeNode() {
	delete _proxied;
}

Common::U32String GameCodeFakeNode::getDisplayName() const {
	if (_remove) {
		// I18N: Shown in the file browser of a packaged TV app, while a game code is stored. Opening it removes the code; installed games stay
		return Common::U32String::format("\x01<%s>", _("Remove the game code").c_str());
	}
	// I18N: Shown in the file browser of a packaged TV app. Opening it asks for a code that lists games the TV can download
	return Common::U32String::format("\x01<%s>", _("Enter a game code").c_str());
}

Common::String GameCodeFakeNode::getName() const {
	return Common::String::format("\x01<%s>", (_remove ? _("Remove the game code") : _("Enter a game code")).encode().c_str());
}

AbstractFSNode *GameCodeFakeNode::getChild(const Common::String &name) const {
	// getChild is protected on the proxied node
	return nullptr;
}

AbstractFSNode *GameCodeFakeNode::getParent() const {
	// Always listed just below the root
	return AndroidFilesystemFactory::instance().makeRootFileNode();
}

bool GameCodeFakeNode::exists() const {
	makeProxy();
	return _proxied && _proxied->exists();
}

bool GameCodeFakeNode::getChildren(AbstractFSList &list, ListMode mode, bool hidden) const {
	makeProxy();
	return _proxied && _proxied->getChildren(list, mode, hidden);
}

Common::String GameCodeFakeNode::getPath() const {
	makeProxy();
	return _proxied ? _proxied->getPath() : Common::String();
}

bool GameCodeFakeNode::isReadable() const {
	makeProxy();
	return _proxied && _proxied->isReadable();
}

int GameCodeFakeNode::remove() {
	return EPERM;
}

void GameCodeFakeNode::makeProxy() const {
	if (_proxied || _asked) {
		return;
	}
	_asked = true;

	// Blocks until the player closes the dialog
	JNI::gameCodeDialog(_remove);

	_proxied = AndroidFilesystemFactory::instance().makeRootFileNode();
}