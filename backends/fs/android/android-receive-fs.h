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

#ifndef ANDROID_RECEIVE_FILESYSTEM_H
#define ANDROID_RECEIVE_FILESYSTEM_H

#include "backends/fs/abstract-fs.h"
#include "backends/fs/android/android-fs.h"

/**
 * A file browser entry that receives games over the local network, for
 * TVs with no system folder picker (and so no working "Add a new folder").
 *
 * Opening it shows a dialog with a web address. A phone or computer on the
 * same network opens that address and uploads a game's folder, or a .zip
 * of it, into the app's own folder on shared storage. When the dialog
 * closes, the browser shows that folder, so the player picks the game the
 * usual way.
 *
 * Listed only in a packaged app (config key app_name set).
 */
class ReceiveGamesFakeNode final : public AbstractFSNode, public AndroidFSNode {
protected:
	AbstractFSNode *getChild(const Common::String &name) const override;
	AbstractFSNode *getParent() const override;

public:
	ReceiveGamesFakeNode() : _proxied(nullptr), _asked(false) { }
	~ReceiveGamesFakeNode() override;

	/** Whether this entry belongs in the browser's top level */
	static bool isWanted();

	bool exists() const override;

	bool getChildren(AbstractFSList &list, ListMode mode, bool hidden) const override;

	Common::U32String getDisplayName() const override;
	Common::String getName() const override;
	Common::String getPath() const override;

	bool isDirectory() const override { return true; }
	bool isReadable() const override;
	bool isWritable() const override;

	Common::SeekableReadStream *createReadStream() override { return nullptr; }
	Common::SeekableWriteStream *createWriteStream(bool atomic) override { return nullptr; }

	bool createDirectory() override { return false; }
	int remove() override;

private:
	/** Shows the receive dialog (once) and points this node at the received folder */
	void makeProxy() const;

	mutable AbstractFSNode *_proxied;
	/** The dialog was shown; don't show it again if it failed */
	mutable bool _asked;
};

#endif
