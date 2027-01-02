package org.scummvm.scummvm.retro;

/** Tells a tap of a button from a hold. */
final class HintButton {
	enum Press { NONE, TAP, HOLD }

	static final int HOLD_MS = 600;

	// Down already when the panel starts doesn't count
	private boolean _down = true;
	private boolean _done = true;
	private long _since;

	Press update(boolean down, long now) {
		if (down && !_down) {
			_since = now;
			_done = false;
		}
		Press press = Press.NONE;
		if (!_done && now - _since >= HOLD_MS) {
			press = Press.HOLD;
			_done = true;
		} else if (!_done && !down) {
			press = Press.TAP;
			_done = true;
		}
		_down = down;
		return press;
	}

	/** The button couldn't be read for a while */
	void reset() {
		_down = true;
		_done = true;
	}
}
