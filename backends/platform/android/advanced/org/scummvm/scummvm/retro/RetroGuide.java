package org.scummvm.scummvm.retro;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * A guide, and what the panel shows of it: the tips for where the player is,
 * which one is up, and how much of each has been asked for.
 */
final class RetroGuide {
	static final int NUDGE = 0;
	static final int CLUE = 1;
	static final int ANSWER = 2;

	static final class Tip {
		String id;
		String title;
		final String[] texts = new String[3];
		final List<Place> places = new ArrayList<>();
	}

	private static final class Place {
		String area;
		final List<String> flags = new ArrayList<>();
		final List<Integer> values = new ArrayList<>();
	}

	private final List<Tip> _tips = new ArrayList<>();
	private final Map<String, String> _areaNames = new HashMap<>();

	private String _area;
	private List<Tip> _here = new ArrayList<>();
	private Tip _current;
	private final Map<String, Integer> _shown = new HashMap<>();

	RetroGuide(String json) throws JSONException {
		JSONObject walkthrough = new JSONObject(json).getJSONObject("walkthrough");
		Map<String, String> areas = new HashMap<>();
		JSONArray rooms = walkthrough.getJSONArray("rooms");
		for (int i = 0; i < rooms.length(); i++) {
			JSONObject room = rooms.getJSONObject(i);
			areas.put(room.getString("id"), room.getString("engine_room"));
			_areaNames.put(room.getString("engine_room"), room.getString("name"));
		}
		Set<String> ids = new HashSet<>();
		JSONArray puzzles = walkthrough.getJSONArray("puzzles");
		for (int i = 0; i < puzzles.length(); i++) {
			JSONObject puzzle = puzzles.getJSONObject(i);
			Tip tip = new Tip();
			tip.id = puzzle.getString("id");
			if (!ids.add(tip.id))
				throw new JSONException("two tips are called " + tip.id);
			tip.title = puzzle.getString("title");
			tip.texts[NUDGE] = puzzle.getString("nudge");
			tip.texts[CLUE] = puzzle.getString("clue");
			tip.texts[ANSWER] = puzzle.getString("answer");
			JSONArray places = puzzle.getJSONArray("nudge_in");
			for (int j = 0; j < places.length(); j++) {
				JSONObject from = places.getJSONObject(j);
				Place place = new Place();
				place.area = areas.get(from.getString("location"));
				if (place.area == null)
					throw new JSONException(tip.id + ": no room " + from.getString("location"));
				JSONArray when = from.optJSONArray("nudge_when");
				for (int k = 0; when != null && k < when.length(); k++) {
					String flag = when.getJSONObject(k).getString("flag");
					if (!SotnState.isKnown(flag))
						throw new JSONException(tip.id + ": can't read " + flag);
					place.flags.add(flag);
					place.values.add(when.getJSONObject(k).getInt("equals"));
				}
				tip.places.add(place);
			}
			_tips.add(tip);
		}
	}

	/** Goes by what the game says now. A tip stays up while it still applies. */
	void update(SotnState state) {
		_area = state.getArea();
		List<Tip> here = new ArrayList<>();
		for (Tip tip : _tips) {
			for (Place place : tip.places) {
				if (applies(place, state)) {
					here.add(tip);
					break;
				}
			}
		}
		_here = here;
		if (!here.contains(_current))
			_current = here.isEmpty() ? null : here.get(0);
	}

	private boolean applies(Place place, SotnState state) {
		if (!place.area.equals(_area))
			return false;
		for (int i = 0; i < place.flags.size(); i++) {
			if (state.getFlag(place.flags.get(i)) != place.values.get(i))
				return false;
		}
		return true;
	}

	/** Shows the next part of the tip. False when all of it is up. */
	boolean askForMore() {
		if (_current == null || getShown() == ANSWER)
			return false;
		_shown.put(_current.id, getShown() + 1);
		return true;
	}

	/** Goes to the next tip here, round to the first. False when there's no other. */
	boolean nextTip() {
		if (_here.size() < 2)
			return false;
		_current = _here.get(getPosition() % _here.size());
		return true;
	}

	boolean isPlaying() {
		return _area != null;
	}

	/** Null where the guide has no name for it */
	String getAreaName() {
		return _areaNames.get(_area);
	}

	Tip getTip() {
		return _current;
	}

	/** NUDGE, CLUE or ANSWER: the last part of the tip that is up */
	int getShown() {
		Integer shown = _current == null ? null : _shown.get(_current.id);
		return shown == null ? NUDGE : shown;
	}

	/** From 1; 0 for no tip */
	int getPosition() {
		return _here.indexOf(_current) + 1;
	}

	int getCount() {
		return _here.size();
	}
}
