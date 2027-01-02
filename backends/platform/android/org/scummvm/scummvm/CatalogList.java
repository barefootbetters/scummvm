package org.scummvm.scummvm;

import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.os.SystemClock;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.net.URL;
import java.nio.charset.Charset;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.ThreadFactory;
import java.util.regex.Pattern;

/**
 * The games a packaged app's server lists, for the launcher's Catalog screen
 * (gui/catalog.cpp). A build has a catalog when it's given an address, the
 * Gradle property tvAppCatalogUrl. Without one, nothing here makes a request
 * and the launcher has no Catalog button.
 *
 * The last good list is kept in catalog/games.json under the app's files and
 * its covers in catalog/art/, so the screen also works offline. The same list
 * gives the launcher its Buy tiles, through StoreList's file.
 *
 * The request says nothing about the player or the TV. Which of the listed
 * games are installed is worked out here and never sent.
 */
final class CatalogList {
	private static final Charset UTF8 = Charset.forName("UTF-8");
	static final String FOLDER = "catalog";
	static final String FILE = "games.json";
	static final String ART = "art";

	// As gui/catalog.cpp has them
	static final int STATE_NONE = 0;
	static final int STATE_FETCHING = 1;
	static final int STATE_READY = 2;
	static final int STATE_FAILED = 3;

	// Not again within a minute of the last good answer, which is also how
	// long the server lets its answer be kept
	private static final long MIN_INTERVAL_MS = 60 * 1000;
	private static final int MAX_BYTES = 512 * 1024;
	private static final int MAX_GAMES = 500;
	private static final int MAX_ART_BYTES = 4 * 1024 * 1024;
	private static final int MAX_ART_SIDE = 8192;
	// Covers are kept at the size the launcher's own have
	private static final int ART_WIDTH = 512;
	// How many new covers the launcher is shown at a time: two rows
	private static final int ART_BATCH = 8;

	private static final Pattern ID = Pattern.compile("[a-z0-9]+(-[a-z0-9]+)*");
	private static final String PLAY_PAGE = "https://play.google.com/store/apps/details?id=";

	// One thread, so two refreshes never write the same files at once
	private static final ExecutorService _worker = Executors.newSingleThreadExecutor(new ThreadFactory() {
		public Thread newThread(Runnable r) {
			Thread t = new Thread(r, "CatalogList");
			t.setDaemon(true);
			return t;
		}
	});

	private static int _state = STATE_NONE;
	private static long _fetchedAt = 0;

	private CatalogList() {
	}

	static boolean isOn() {
		return !BuildConfig.CATALOG_URL.isEmpty();
	}

	/** STATE_NONE in a build with no catalog, else how the last fetch went */
	static synchronized int state() {
		return isOn() && _state == STATE_NONE ? STATE_FETCHING : _state;
	}

	private static synchronized void setState(int state) {
		_state = state;
		if (state == STATE_READY)
			_fetchedAt = SystemClock.elapsedRealtime();
	}

	/**
	 * Fetches the list in the background, and looks again at which games are
	 * installed. now skips the wait between fetches.
	 */
	static synchronized void refresh(Context context, final File filesDir, boolean now) {
		if (!isOn() || filesDir == null)
			return;
		final Context app = context.getApplicationContext();
		final boolean fetch = _state != STATE_FETCHING
			&& (now || _state != STATE_READY || SystemClock.elapsedRealtime() - _fetchedAt >= MIN_INTERVAL_MS);
		if (fetch)
			_state = STATE_FETCHING;
		_worker.execute(new Runnable() {
			public void run() {
				update(app, filesDir, fetch);
			}
		});
	}

	private static void update(Context context, File filesDir, boolean fetch) {
		File dir = new File(filesDir, FOLDER);
		JSONArray games = null;
		boolean fetched = false;
		if (fetch) {
			try {
				games = clean(new String(StoreList.download(BuildConfig.CATALOG_URL, MAX_BYTES, true), UTF8));
				fetched = true;
			} catch (IOException | JSONException e) {
				// Offline, the server is down, or it's a newer kind of list:
				// the last good one stays
				Log.i(ScummVM.LOG_TAG, "CatalogList: can't fetch the catalog: " + e.getMessage());
			}
		}
		try {
			if (games == null)
				games = saved(dir);
			if (games != null) {
				write(context, filesDir, games);
				if (fetched && fetchArt(context, filesDir, games))
					write(context, filesDir, games);
			}
		} catch (JSONException e) {
			Log.w(ScummVM.LOG_TAG, "CatalogList: can't write the catalog", e);
			fetched = false;
		}
		if (fetch)
			setState(fetched ? STATE_READY : STATE_FAILED);
	}

	/**
	 * The list with only well-formed games. Fields it doesn't know are left
	 * out, and so is a game with a status it doesn't know, so the server can
	 * add both without breaking an older app.
	 */
	static JSONArray clean(String text) throws JSONException {
		JSONObject root = new JSONObject(text);
		if (root.getInt("schema_version") != 1)
			throw new JSONException("schema_version " + root.opt("schema_version") + ", not 1");
		JSONArray games = root.getJSONArray("games");

		JSONArray out = new JSONArray();
		Set<String> ids = new HashSet<>();
		for (int i = 0; i < games.length() && out.length() < MAX_GAMES; i++) {
			JSONObject g = games.optJSONObject(i);
			if (g == null)
				continue;
			String id = text(g, "id");
			String title = text(g, "title").trim();
			String status = text(g, "status");
			String buy = text(g, "buy_url");
			String playId = buy.startsWith(PLAY_PAGE) ? buy.substring(PLAY_PAGE.length()) : "";
			if (!StoreList.PLAY_ID.matcher(playId).matches())
				playId = "";
			boolean available = status.equals("available");
			if (id.length() > 64 || !ID.matcher(id).matches() || title.isEmpty() || title.length() > 100
					|| (!available && !status.equals("wishlist")) || (available && playId.isEmpty()) || !ids.add(id)) {
				Log.w(ScummVM.LOG_TAG, "CatalogList: skipping game " + i + ", a field is missing, malformed or unknown");
				continue;
			}
			String engineId = text(g, "engineid");
			String gameId = text(g, "gameid");
			if (!StoreList.GAME_ID.matcher(engineId).matches() || !StoreList.GAME_ID.matcher(gameId).matches()) {
				engineId = "";
				gameId = "";
			}
			JSONObject clean = new JSONObject();
			clean.put("id", id);
			clean.put("title", title);
			clean.put("status", status);
			clean.put("playid", available ? playId : "");
			clean.put("engineid", engineId);
			clean.put("gameid", gameId);
			clean.put("arturl", text(g, "art_url"));
			out.put(clean);
		}
		return out;
	}

	// optString() reads a JSON null as "null"
	private static String text(JSONObject o, String name) {
		return o.isNull(name) ? "" : o.optString(name, "");
	}

	private static JSONArray saved(File dir) {
		File file = new File(dir, FILE);
		if (!file.isFile())
			return null;
		try {
			return new JSONObject(new String(StoreList.read(file), UTF8)).getJSONArray("games");
		} catch (IOException | JSONException e) {
			Log.w(ScummVM.LOG_TAG, "CatalogList: can't read " + file + ": " + e.getMessage());
			return null;
		}
	}

	private static void write(Context context, File filesDir, JSONArray games) throws JSONException {
		File dir = new File(filesDir, FOLDER);
		File art = new File(dir, ART);
		JSONArray store = new JSONArray();
		for (int i = 0; i < games.length(); i++) {
			JSONObject g = games.getJSONObject(i);
			String name = artName(g.getString("id"), g.getString("arturl"));
			g.put("art", !name.isEmpty() && new File(art, name).isFile() ? name : "");
			String playId = g.getString("playid");
			boolean installed = !playId.isEmpty() && isInstalled(context, playId);
			g.put("installed", installed);
			// A Buy tile needs the ids, to know when the game is in the library
			if (!playId.isEmpty() && !installed && !g.getString("engineid").isEmpty()) {
				JSONObject s = new JSONObject();
				s.put("title", g.getString("title"));
				s.put("playid", playId);
				s.put("engineid", g.getString("engineid"));
				s.put("gameid", g.getString("gameid"));
				store.put(s);
			}
		}
		JSONObject root = new JSONObject();
		root.put("format", 1);
		root.put("games", games);
		StoreList.write(dir, FILE, root.toString().getBytes(UTF8));

		root = new JSONObject();
		root.put("format", 1);
		root.put("games", store);
		StoreList.write(new File(filesDir, StoreList.FOLDER), StoreList.FILE, root.toString().getBytes(UTF8));
	}

	// Seen through AndroidManifest.xml's <queries>, which covers TV apps
	private static boolean isInstalled(Context context, String appId) {
		try {
			context.getPackageManager().getApplicationInfo(appId, 0);
			return true;
		} catch (PackageManager.NameNotFoundException e) {
			return false;
		}
	}

	/** The file a cover is kept in. A new address is a new file, so a changed cover shows */
	static String artName(String id, String url) {
		if (url.isEmpty())
			return "";
		try {
			byte[] hash = MessageDigest.getInstance("SHA-256").digest(url.getBytes(UTF8));
			StringBuilder name = new StringBuilder(id).append('-');
			for (int i = 0; i < 6; i++)
				name.append(String.format("%02x", hash[i]));
			return name.append(".png").toString();
		} catch (java.security.NoSuchAlgorithmException e) {
			return "";
		}
	}

	/** Whether a cover may come from an address: https, on a host the build names */
	static boolean isArtAllowed(String address, String hosts) {
		try {
			URL url = new URL(address);
			List<String> allowed = Arrays.asList(hosts.split(","));
			return url.getProtocol().equals("https") && url.getUserInfo() == null
				&& (url.getPort() == -1 || url.getPort() == 443)
				&& !url.getHost().isEmpty() && allowed.contains(url.getHost());
		} catch (java.net.MalformedURLException e) {
			return false;
		}
	}

	/** Fetches the covers that aren't here and deletes those no longer listed; true if one came */
	private static boolean fetchArt(Context context, File filesDir, JSONArray games) throws JSONException {
		File art = new File(new File(filesDir, FOLDER), ART);
		Set<String> named = new HashSet<>();
		boolean came = false;
		int unshown = 0;
		for (int i = 0; i < games.length(); i++) {
			JSONObject g = games.getJSONObject(i);
			String url = g.getString("arturl");
			String name = artName(g.getString("id"), url);
			if (name.isEmpty())
				continue;
			named.add(name);
			if (new File(art, name).isFile())
				continue;
			if (!isArtAllowed(url, BuildConfig.CATALOG_ART_HOSTS)) {
				Log.w(ScummVM.LOG_TAG, "CatalogList: the cover of " + g.getString("id") + " isn't on an allowed host");
				continue;
			}
			try {
				// Not following a redirect, which could lead to any host
				if (StoreList.write(art, name, toCover(StoreList.download(url, MAX_ART_BYTES, false)))) {
					came = true;
					// A long list's covers take a while: show them as they come
					if (++unshown == ART_BATCH) {
						write(context, filesDir, games);
						unshown = 0;
					}
				}
			} catch (IOException e) {
				Log.w(ScummVM.LOG_TAG, "CatalogList: no cover for " + g.getString("id") + ": " + e.getMessage());
			}
		}
		File[] files = art.listFiles();
		if (files != null) {
			for (File f : files) {
				if (!named.contains(f.getName()) && !f.delete())
					Log.w(ScummVM.LOG_TAG, "CatalogList: can't delete " + f);
			}
		}
		return came;
	}

	/** Any picture Android can read, as a PNG the launcher can: not a palette one, and no larger than it needs */
	private static byte[] toCover(byte[] bytes) throws IOException {
		BitmapFactory.Options size = new BitmapFactory.Options();
		size.inJustDecodeBounds = true;
		BitmapFactory.decodeByteArray(bytes, 0, bytes.length, size);
		if (size.outWidth <= 0 || size.outHeight <= 0 || size.outWidth > MAX_ART_SIDE || size.outHeight > MAX_ART_SIDE)
			throw new IOException("not a picture, or too large");
		BitmapFactory.Options options = new BitmapFactory.Options();
		options.inSampleSize = 1;
		while (size.outWidth / (options.inSampleSize * 2) >= ART_WIDTH)
			options.inSampleSize *= 2;
		Bitmap picture = BitmapFactory.decodeByteArray(bytes, 0, bytes.length, options);
		if (picture == null)
			throw new IOException("not a picture");
		if (picture.getWidth() > ART_WIDTH)
			picture = Bitmap.createScaledBitmap(picture, ART_WIDTH,
				Math.max(1, Math.round((float)picture.getHeight() * ART_WIDTH / picture.getWidth())), true);
		ByteArrayOutputStream out = new ByteArrayOutputStream();
		if (!picture.compress(Bitmap.CompressFormat.PNG, 100, out))
			throw new IOException("can't write it as a PNG");
		return out.toByteArray();
	}
}