package org.scummvm.scummvm;

import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.Charset;
import java.util.regex.Pattern;

/**
 * The games sold on Google Play, listed on the Classics website, for the
 * launcher's Buy tiles. Fetched once per run in the background and kept in
 * store/games.json under the app's files, so the tiles also show offline.
 * The launcher reads that file and notices when it changes.
 *
 * A build with a catalog (CatalogList) doesn't fetch this list: it writes the
 * same file from the catalog.
 *
 * The list holds only data: titles, ids and a Google Play app id. Choosing a
 * tile opens the game's Google Play listing, where the purchase happens.
 */
final class StoreList {
	private static final Charset UTF8 = Charset.forName("UTF-8");
	static final String LIST_URL = "https://barefootbettersclassics.com/tv/store.json";
	static final String FOLDER = "store";
	static final String FILE = "games.json";

	private static final int TIMEOUT_MS = 10000;
	private static final int MAX_BYTES = 64 * 1024;
	private static final int MAX_GAMES = 50;

	// A Google Play app id: two or more dot-separated Java identifiers
	static final Pattern PLAY_ID = Pattern.compile("[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z][A-Za-z0-9_]*)+");
	// ScummVM's engine and game ids
	static final Pattern GAME_ID = Pattern.compile("[a-z0-9][a-z0-9_-]{0,63}");

	private static boolean _fetched = false;

	private StoreList() {
	}

	/** Fetches the list in the background, once per run */
	static synchronized void fetchInBackground(final File filesDir) {
		if (_fetched || filesDir == null)
			return;
		_fetched = true;
		Thread t = new Thread(new Runnable() {
			public void run() {
				fetch(filesDir);
			}
		}, "StoreList");
		t.setDaemon(true);
		t.start();
	}

	private static void fetch(File filesDir) {
		String text;
		try {
			text = new String(download(LIST_URL, MAX_BYTES, true), UTF8);
		} catch (IOException e) {
			// Offline or the site is down: the last list stays
			Log.i(ScummVM.LOG_TAG, "StoreList: can't fetch " + LIST_URL + ": " + e.getMessage());
			return;
		}

		String list;
		try {
			list = clean(text);
		} catch (JSONException e) {
			Log.w(ScummVM.LOG_TAG, "StoreList: " + LIST_URL + " isn't a store list: " + e.getMessage());
			return;
		}

		if (write(new File(filesDir, FOLDER), FILE, list.getBytes(UTF8)))
			Log.i(ScummVM.LOG_TAG, "StoreList: saved the store list");
	}

	/** Writes dir/name if it isn't already these bytes; true if it wrote */
	static boolean write(File dir, String name, byte[] bytes) {
		if (!dir.isDirectory() && !dir.mkdirs()) {
			Log.w(ScummVM.LOG_TAG, "StoreList: can't create " + dir);
			return false;
		}
		File file = new File(dir, name);
		if (sameContent(file, bytes))
			return false;

		// Written aside and renamed, so the launcher never reads half a file
		File tmp = new File(dir, name + ".tmp");
		try (FileOutputStream out = new FileOutputStream(tmp)) {
			out.write(bytes);
		} catch (IOException e) {
			Log.w(ScummVM.LOG_TAG, "StoreList: can't write " + tmp, e);
			tmp.delete();
			return false;
		}
		if (!tmp.renameTo(file)) {
			Log.w(ScummVM.LOG_TAG, "StoreList: can't replace " + file);
			tmp.delete();
			return false;
		}
		return true;
	}

	static byte[] download(String address, int maxBytes, boolean redirects) throws IOException {
		HttpURLConnection conn = (HttpURLConnection) new URL(address).openConnection();
		conn.setConnectTimeout(TIMEOUT_MS);
		conn.setReadTimeout(TIMEOUT_MS);
		conn.setUseCaches(false);
		conn.setInstanceFollowRedirects(redirects);
		try {
			int code = conn.getResponseCode();
			if (code != HttpURLConnection.HTTP_OK)
				throw new IOException("HTTP " + code);
			try (InputStream in = conn.getInputStream()) {
				return readAll(in, maxBytes);
			}
		} finally {
			conn.disconnect();
		}
	}

	static byte[] read(File file) throws IOException {
		try (FileInputStream in = new FileInputStream(file)) {
			return readAll(in, Integer.MAX_VALUE);
		}
	}

	private static byte[] readAll(InputStream in, int maxBytes) throws IOException {
		ByteArrayOutputStream buf = new ByteArrayOutputStream();
		byte[] chunk = new byte[4096];
		int n;
		while ((n = in.read(chunk)) > 0) {
			buf.write(chunk, 0, n);
			if (buf.size() > maxBytes)
				throw new IOException("larger than " + maxBytes + " bytes");
		}
		return buf.toByteArray();
	}
	/**
	 * The list with only well-formed games, in the form the launcher reads:
	 * {"format": 1, "games": [{"title", "playid", "engineid", "gameid"}]}.
	 * A game with a missing or malformed field is left out.
	 */
	static String clean(String text) throws JSONException {
		JSONObject root = new JSONObject(text);
		if (root.getInt("format") != 1)
			throw new JSONException("format " + root.opt("format") + ", not 1");
		JSONArray games = root.getJSONArray("games");

		JSONArray out = new JSONArray();
		for (int i = 0; i < games.length() && out.length() < MAX_GAMES; i++) {
			JSONObject g = games.optJSONObject(i);
			if (g == null)
				continue;
			String title = g.optString("title", "").trim();
			String playId = g.optString("playid", "");
			String engineId = g.optString("engineid", "");
			String gameId = g.optString("gameid", "");
			if (title.isEmpty() || title.length() > 100 || !PLAY_ID.matcher(playId).matches()
					|| !GAME_ID.matcher(engineId).matches() || !GAME_ID.matcher(gameId).matches()) {
				Log.w(ScummVM.LOG_TAG, "StoreList: skipping game " + i + ", a field is missing or malformed");
				continue;
			}
			JSONObject clean = new JSONObject();
			clean.put("title", title);
			clean.put("playid", playId);
			clean.put("engineid", engineId);
			clean.put("gameid", gameId);
			out.put(clean);
		}

		JSONObject result = new JSONObject();
		result.put("format", 1);
		result.put("games", out);
		return result.toString();
	}

	private static boolean sameContent(File file, byte[] bytes) {
		if (!file.isFile() || file.length() != bytes.length)
			return false;
		try {
			return java.util.Arrays.equals(read(file), bytes);
		} catch (IOException e) {
			return false;
		}
	}
}