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
#include "backends/fs/android/android-receive-fs.h"
#include "common/config-manager.h"
#include "common/translation.h"

bool ReceiveGamesFakeNode::isWanted() {
	// Not hasKey(): a packaged app's name is a registered default (tvapp.ini)
	return !ConfMan.get("app_name").empty();
}

ReceiveGamesFakeNode::~ReceiveGamesFakeNode() {
	delete _proxied;
}

Common::U32String ReceiveGamesFakeNode::getDisplayName() const {
	// I18N: Shown in the file browser of a packaged TV app. Opening it lets a phone or computer send games to the TV over the local network
	return Common::U32String::format("\x01<%s>", _("Send games from a phone or computer").c_str());
}

Common::String ReceiveGamesFakeNode::getName() const {
	return Common::String::format("\x01<%s>", _("Send games from a phone or computer").encode().c_str());
}

AbstractFSNode *ReceiveGamesFakeNode::getChild(const Common::String &name) const {
	// getChild is protected on the proxied node
	return nullptr;
}

AbstractFSNode *ReceiveGamesFakeNode::getParent() const {
	// Always listed just below the root
	return AndroidFilesystemFactory::instance().makeRootFileNode();
}

bool ReceiveGamesFakeNode::exists() const {
	makeProxy();
	return _proxied && _proxied->exists();
}

bool ReceiveGamesFakeNode::getChildren(AbstractFSList &list, ListMode mode, bool hidden) const {
	makeProxy();
	return _proxied && _proxied->getChildren(list, mode, hidden);
}

Common::String ReceiveGamesFakeNode::getPath() const {
	makeProxy();
	return _proxied ? _proxied->getPath() : Common::String();
}

bool ReceiveGamesFakeNode::isReadable() const {
	makeProxy();
	return _proxied && _proxied->isReadable();
}

bool ReceiveGamesFakeNode::isWritable() const {
	makeProxy();
	return _proxied && _proxied->isWritable();
}

int ReceiveGamesFakeNode::remove() {
	return EPERM;
}

void ReceiveGamesFakeNode::makeProxy() const {
	if (_proxied || _asked) {
		return;
	}
	_asked = true;

	// Blocks until the player closes the dialog
	Common::String path = JNI::receiveGames();
	if (path.empty()) {
		return;
	}

	_proxied = AndroidFilesystemFactory::instance().makeFileNodePath(path);
}
