// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.content.Context;
import android.net.ConnectivityManager;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.net.URL;
import java.util.Arrays;
import java.util.Map;

/**
 * packages/available.json: what the library shows as Get and Update tiles.
 *
 * <pre>
 * { "format": 1,
 *   "packages": [ { "id": "...", "title": "...", "version": "...", "size": 123,
 *                   "engineid": "...", "gameid": "...",
 *                   "kind": "get" | "update" | "installed",
 *                   "cover": "&lt;sha256&gt;" } ] }
 * </pre>
 *
 * Only manifest entries with an engineid and a gameid are listed, and never
 * their URLs (which hold the tester's key). The kind is worked out against
 * installed.json. cover (optional) is the SHA-256 of the cover in
 * packages/.covers/icons/ (Covers), written there before this file, so a new
 * or changed cover changes this file too. ScummVM's launcher reads the file
 * and notices when its modification time changes; a change in the covers
 * makes it load its icons again.
 *
 * Every write goes through the synchronized methods here: one writer, each
 * write atomic (PackageStore.writeJson: temp file, sync, rename).
 */
final class AvailableList {
	static final String FILE_NAME = "available.json";

	private AvailableList() {
	}

	static File file(PackageStore store) {
		return new File(store._root, FILE_NAME);
	}

	/** get, update or installed, for a manifest version against installed.json. */
	private static String kind(JSONObject installed, String id, String version) {
		JSONObject cur = installed.optJSONObject(id);
		if (cur == null) {
			return "get";
		}
		return PackageManifest.compareVersions(version, cur.optString("version")) > 0 ? "update" : "installed";
	}

	/**
	 * Writes the file from a manifest just loaded, after bringing the covers
	 * in line with it (outside this class's lock: a cover is a download).
	 */
	static void write(PackageStore store, PackageManifest manifest) throws IOException {
		writeList(store, manifest, Covers.sync(store, manifest));
	}

	private static synchronized void writeList(PackageStore store, PackageManifest manifest, Map<String, String> covers)
		throws IOException {
		JSONObject installed = store.readInstalled();
		JSONArray list = new JSONArray();
		int get = 0, update = 0;
		try {
			for (PackageManifest.Entry e : manifest.entries) {
				if (e.engineId == null || e.gameId == null) {
					continue;
				}
				JSONObject o = new JSONObject();
				o.put("id", e.id);
				o.put("title", e.title);
				o.put("version", e.version);
				o.put("size", e.size);
				o.put("engineid", e.engineId);
				o.put("gameid", e.gameId);
				String k = kind(installed, e.id, e.version);
				o.put("kind", k);
				if (covers.containsKey(e.id)) {
					o.put("cover", covers.get(e.id));
				}
				get += "get".equals(k) ? 1 : 0;
				update += "update".equals(k) ? 1 : 0;
				list.put(o);
			}
			JSONObject root = new JSONObject();
			root.put("format", 1);
			root.put("packages", list);
			boolean changed = writeIfChanged(store, root);
			store.log(FILE_NAME + (changed ? " written" : " unchanged") + ": " + list.length() + " game(s) with a tile, "
				+ get + " to get, " + update + " to update; " + (manifest.entries.size() - list.length())
				+ " other entr" + (manifest.entries.size() - list.length() == 1 ? "y" : "ies") + " (no engineid/gameid) left out");
		} catch (JSONException ex) {
			throw new IOException(ex);
		}
	}

	/** Re-marks each entry against installed.json, after an add, update or remove. */
	static synchronized void remark(PackageStore store) {
		File f = file(store);
		if (!f.exists()) {
			return;
		}
		JSONObject root = PackageStore.readJson(f);
		JSONArray list = root.optJSONArray("packages");
		if (list == null) {
			return;
		}
		JSONObject installed = store.readInstalled();
		try {
			for (int i = 0; i < list.length(); ++i) {
				JSONObject o = list.getJSONObject(i);
				o.put("kind", kind(installed, o.optString("id"), o.optString("version")));
			}
			if (writeIfChanged(store, root)) {
				store.log(FILE_NAME + " re-marked against installed.json");
			}
		} catch (JSONException | IOException ex) {
			store.log("Couldn't re-mark " + FILE_NAME + ": " + ex);
		}
	}

	/**
	 * The title the file lists for a package, or null. The install screen
	 * shows it before its own manifest load, which can fail (offline).
	 */
	static synchronized String title(PackageStore store, String id) {
		File f = file(store);
		if (!f.isFile()) {
			return null;
		}
		JSONArray list = PackageStore.readJson(f).optJSONArray("packages");
		if (list == null) {
			return null;
		}
		for (int i = 0; i < list.length(); ++i) {
			JSONObject o = list.optJSONObject(i);
			if (o != null && id.equals(o.optString("id"))) {
				String t = o.optString("title", "");
				return t.isEmpty() ? null : t;
			}
		}
		return null;
	}

	/** The tester's key no longer works: no Get tiles. */
	static synchronized void delete(PackageStore store, String why) {
		File f = file(store);
		if (f.exists() && f.delete()) {
			PackageStore.syncDir(store._root);
			store.log("Deleted " + FILE_NAME + " (" + why + "); installed games are kept");
		}
	}

	private static boolean writeIfChanged(PackageStore store, JSONObject root) throws IOException, JSONException {
		File f = file(store);
		byte[] next = root.toString(2).getBytes("UTF-8");
		if (f.isFile()) {
			byte[] cur = PackageStore.readFully(new FileInputStream(f), 1024 * 1024);
			if (Arrays.equals(cur, next)) {
				return false;
			}
		}
		PackageStore.writeJson(f, root);
		return true;
	}

	/**
	 * Starts the launch-time fetch: reads the stored manifest URL's manifest in
	 * the background and writes the file. A 404 (the key was revoked or has
	 * expired) deletes it; any other failure keeps the last good copy. Never
	 * blocks the caller.
	 */
	static void fetchInBackground(Context context) {
		final Context app = context.getApplicationContext();
		new Thread(new Runnable() {
			@Override
			public void run() {
				PackageStore store = new PackageStore(app);
				String url = app.getSharedPreferences(Packages.PREFS, Context.MODE_PRIVATE)
					.getString(Packages.PREF_MANIFEST_URL, "");
				if (!PackageManifest.isHttpsUrl(url)) {
					Log.i(Packages.TAG, "Launch fetch: no manifest URL stored");
					return;
				}
				String host = "?";
				try {
					host = new URL(url).getHost();
				} catch (IOException ignored) {
				}
				store.log("Launch fetch from " + host + (isMetered(app) ? " (metered connection)" : ""));
				try {
					write(store, store.fetchManifest(url));
				} catch (PackageStore.HttpStatusException ex) {
					if (ex.code == 404) {
						delete(store, "HTTP 404 from " + host + ": the key is revoked or has expired");
					} else {
						store.log("Launch fetch failed, " + FILE_NAME + " kept: " + ex.getMessage());
					}
				} catch (org.json.JSONException ex) {
					// Only the class: org.json can quote the whole body, URLs and key included.
					store.log("Launch fetch failed, " + FILE_NAME + " kept: the manifest isn't valid ("
						+ ex.getClass().getSimpleName() + ")");
				} catch (Exception ex) {
					store.log("Launch fetch failed, " + FILE_NAME + " kept: " + ex);
				}
			}
		}, "TVPackages-launch").start();
	}

	private static boolean isMetered(Context context) {
		ConnectivityManager cm = (ConnectivityManager) context.getSystemService(Context.CONNECTIVITY_SERVICE);
		return cm != null && cm.isActiveNetworkMetered();
	}
}
