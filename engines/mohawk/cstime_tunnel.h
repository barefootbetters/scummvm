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

#ifndef MOHAWK_CSTIME_TUNNEL_H
#define MOHAWK_CSTIME_TUNNEL_H

#include "mohawk/video.h"

#include "common/keyboard.h"
#include "common/rect.h"

namespace Mohawk {

class Archive;
class Feature;
class MohawkEngine_CSTime;

/**
 * The time tunnel, which follows a solved case. It asks whether to go on to
 * the next case. This is app state 0xc from step 0x17 in the Windows
 * TIME32.EXE (0x44c9fa).
 */
class CSTimeTunnel {
public:
	// With no solved case, it takes the player into their next case, as after
	// the sign-in screen.
	CSTimeTunnel(MohawkEngine_CSTime *vm, uint16 solvedCase);
	~CSTimeTunnel();

	void idle();
	void mouseDown(const Common::Point &pos);
	void keyDown(const Common::KeyState &kbd);

	// The player's game is over: back to the sign-in screen.
	bool isBackToSignIn() const { return _step == kStepSignIn; }

private:
	enum Step {
		kStepEnter,
		kStepCaseLine1,
		kStepCaseMovie1,
		kStepCaseLine2,
		kStepCaseMovie2,
		kStepAskIntro,
		kStepAsk,
		kStepAnswer,
		kStepNoMovie,
		kStepQuit,
		kStepNextCase,
		kStepNextCaseLines,
		kStepBriefing,
		kStepNextCaseLine,
		kStepStartCase,
		kStepSignIn,
		kStepDone
	};

	enum Answer {
		kAnswerNone,
		kAnswerYes,
		kAnswerNo
	};

	MohawkEngine_CSTime *_vm;
	Archive *_archive;

	Step _step;
	uint16 _solvedCase;
	uint16 _case;
	Answer _answer;
	uint _agentLines;

	Feature *_tunnelFeature;
	Feature *_askFeature;
	Feature *_waitFeature;
	VideoEntryPtr _movie;

	bool isWaiting();
	void runStep();

	void enter(uint size, uint caseSize);
	void leave();
	uint16 getCaseBaseId() const;
	Common::String getBriefingMovie() const;
	void setPalette(uint16 id);
	void playFeature(uint16 id, uint32 flags);
	void playAgentLine();
	void playMovie(const Common::String &name);
	void setAnswer(Answer answer);
};

} // End of namespace Mohawk

#endif
