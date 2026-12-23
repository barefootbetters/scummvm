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

#include "gui/guide_tips.h"

namespace GUI {

bool matchesGuideConditions(const Common::Array<GuideCondition> &conditions, const GuideSource &source) {
	for (uint i = 0; i < conditions.size(); i++) {
		int value = 0;
		if (!source.getValue(conditions[i].flag, value) || value != conditions[i].equals)
			return false;
	}
	return true;
}

GuideTips::GuideTips(const GuideSidecar &sidecar) : _sidecar(sidecar), _roomKnown(false) {
	for (uint i = 0; i < sidecar.tips.size(); i++)
		_shownSteps.push_back(0);
	update(nullptr);
}

bool GuideTips::update(const GuideSource *source) {
	const bool roomKnown = source != nullptr;
	const Common::String room = source ? source->getRoom() : Common::String();

	Common::Array<uint> visible;
	for (uint i = 0; i < _sidecar.tips.size(); i++) {
		const GuideTip &tip = _sidecar.tips[i];
		if (!source || (tip.room == room && matchesGuideConditions(tip.showWhen, *source)))
			visible.push_back(i);
	}

	if (roomKnown == _roomKnown && room == _room && visible == _visible)
		return false;

	_roomKnown = roomKnown;
	_room = room;
	_visible = visible;
	return true;
}

bool GuideTips::showNextStep(uint tip) {
	if (!hasMoreSteps(tip))
		return false;
	_shownSteps[tip]++;
	return true;
}

} // End of namespace GUI
