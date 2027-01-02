package org.scummvm.scummvm.retro;

import java.io.IOException;
import java.util.HashMap;
import java.util.Map;

/**
 * Where the player is and what they have done, in the US release of
 * Castlevania: Symphony of the Night (SLUS-00067). Addresses and numbers are
 * from the sotn-decomp project, less the PlayStation's leading 0x80.
 */
final class SotnState {
	private static final int CASTLE_FLAGS = 0x3BDEC;
	private static final int BOSS_TIMES = 0x3CA28;
	private static final int PAD = 0x97490;
	private static final int STAGE = 0x974A0;
	private static final int STATUS = 0x97964;

	// Offsets in the player's status
	private static final int HAND_ITEMS = 0x26;
	private static final int BODY_ITEMS = 0xCF;
	private static final int WORN = 0x29C;
	private static final int WORN_HANDS = 2;
	private static final int WORN_SLOTS = 7;

	private static final int CASTLE_COUNT = 0x100;
	private static final int BOSS_COUNT = 32;
	private static final int RELIC_COUNT = 30;

	private static final int PAD_L2 = 0x0001;
	private static final int INVERTED = 0x20;

	private static final String[] AREAS = {
		"NO0", "NO1", "LIB", "CAT", "NO2", "CHI", "DAI", "NP3", "CEN", "NO4", "ARE", "TOP", "NZ0", "NZ1", "WRP",
		"NO1", "NO0", null, "DRE", null, null, null, "BO7", "NO0", "BO6", "BO5", "BO4", "BO3", "BO2", "BO1", "BO0", "ST0"
	};

	private static final Map<String, Integer> HANDS = new HashMap<>();
	private static final Map<String, Integer> BODY = new HashMap<>();
	static {
		HANDS.put("alucard-shield", 0x10);
		HANDS.put("jewel-sword", 0x6D);
		HANDS.put("alucard-sword", 0x7B);
		HANDS.put("crissaegrim", 0xA4);
		HANDS.put("alucart-sword", 0xA8);
		BODY.put("gold-plate", 0x07);
		BODY.put("spike-breaker", 0x0E);
		BODY.put("alucard-mail", 0x0F);
		BODY.put("gold-ring", 0x48);
		BODY.put("silver-ring", 0x49);
		BODY.put("ring-of-arcana", 0x4B);
	}

	private final int _stage;
	private final byte[] _castle;
	private final byte[] _bosses;
	private final byte[] _status;

	private SotnState(int stage, byte[] castle, byte[] bosses, byte[] status) {
		_stage = stage;
		_castle = castle;
		_bosses = bosses;
		_status = status;
	}

	static SotnState read(RetroMemory memory) throws IOException {
		return new SotnState(memory.read(STAGE, 1)[0] & 0xFF, memory.read(CASTLE_FLAGS, CASTLE_COUNT),
				memory.read(BOSS_TIMES, 4 * BOSS_COUNT), memory.read(STATUS, WORN + 4 * WORN_SLOTS));
	}

	static boolean isButtonDown(RetroMemory memory) throws IOException {
		return (memory.read(PAD, 1)[0] & PAD_L2) != 0;
	}

	/** The area's name in the guide, or null outside the castle (menus, loading) */
	String getArea() {
		if (_stage == 0x41)
			return "NO3";
		if (_stage == 0x4B)
			return "TOP";
		if (_stage == 0x36)
			return "RBO8";
		if (_stage >= 2 * INVERTED)
			return null;
		if (_stage < INVERTED)
			return AREAS[_stage];
		// Only some of the first castle's numbers have an upside-down match
		int first = _stage - INVERTED;
		boolean real = first <= 0x0E || (first >= 0x17 && first <= 0x1E);
		if (_stage == 0x37)
			return "RBO7";
		return real && first != 0x17 ? "R" + AREAS[first] : null;
	}

	/** Whether a flag can be read at all. A guide with another is for another version. */
	static boolean isKnown(String flag) {
		int colon = flag.indexOf(':');
		if (colon < 0)
			return false;
		String name = flag.substring(colon + 1);
		if (flag.startsWith("item:"))
			return HANDS.containsKey(name) || BODY.containsKey(name);
		int limit = flag.startsWith("relic:") ? RELIC_COUNT
			: flag.startsWith("castle:") ? CASTLE_COUNT
			: flag.startsWith("boss:") ? BOSS_COUNT : 0;
		try {
			int number = Integer.parseInt(name);
			return number >= 0 && number < limit;
		} catch (NumberFormatException e) {
			return false;
		}
	}

	/** The value of a flag isKnown() accepts */
	int getFlag(String flag) {
		String name = flag.substring(flag.indexOf(':') + 1);
		if (flag.startsWith("item:"))
			return hasItem(name) ? 1 : 0;
		int number = Integer.parseInt(name);
		if (flag.startsWith("relic:"))
			return _status[number] & 1;
		if (flag.startsWith("castle:"))
			return _castle[number] & 0xFF;
		for (int i = 0; i < 4; i++) {
			if (_bosses[4 * number + i] != 0)
				return 1;
		}
		return 0;
	}

	/** What's worn or held isn't in the counts */
	private boolean hasItem(String name) {
		boolean hand = HANDS.containsKey(name);
		int id = hand ? HANDS.get(name) : BODY.get(name);
		if (_status[(hand ? HAND_ITEMS : BODY_ITEMS) + id] != 0)
			return true;
		for (int i = hand ? 0 : WORN_HANDS; i < (hand ? WORN_HANDS : WORN_SLOTS); i++) {
			int at = WORN + 4 * i;
			if (((_status[at] & 0xFF) | (_status[at + 1] & 0xFF) << 8) == id)
				return true;
		}
		return false;
	}
}
