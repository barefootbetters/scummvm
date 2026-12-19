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


#ifndef ANDROID_GAMECODE_FILESYSTEM_H
#define ANDROID_GAMECODE_FILESYSTEM_H

#include "backends/fs/abstract-fs.h"
#include "backends/fs/android/android-fs.h"

/**
 * Classics (CL-010): the file browser entries <Enter a game code> and
 * <Remove the game code>, in a packaged TV app.
 *
 * Opening one shows the Java dialog (GameCode.java): a game code fetches the
 * tester's list of games, so the library shows them as Get tiles; removing it
 * takes the tiles away and keeps installed games. When the dialog closes,
 * the entry shows the browser's top level again.
 *
 * <Enter a game code> is listed in any packaged app (config key app_name
 * set); <Remove the game code> only while a code is stored.
 */
class GameCodeFakeNode final : public AbstractFSNode, public AndroidFSNode {
protected:
	AbstractFSNode *getChild(const Common::String &name) const override;
	AbstractFSNode *getParent() const override;

public:
	explicit GameCodeFakeNode(bool remove) : _remove(remove), _proxied(nullptr), _asked(false) { }
	~GameCodeFakeNode() override;

	/** Whether this entry belongs in the browser's top level */
	static bool isWanted(bool remove);

	bool exists() const override;

	bool getChildren(AbstractFSList &list, ListMode mode, bool hidden) const override;

	Common::U32String getDisplayName() const override;
	Common::String getName() const override;
	Common::String getPath() const override;

	bool isDirectory() const override { return true; }
	bool isReadable() const override;
	bool isWritable() const override { return false; }

	Common::SeekableReadStream *createReadStream() override { return nullptr; }
	Common::SeekableWriteStream *createWriteStream(bool atomic) override { return nullptr; }

	bool createDirectory() override { return false; }
	int remove() override;

private:
	/** Shows the dialog (once), then points this node at the browser's top level */
	void makeProxy() const;

	const bool _remove;
	mutable AbstractFSNode *_proxied;
	/** The dialog was shown; don't show it again */
	mutable bool _asked;
};

#endif