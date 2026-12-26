package org.scummvm.scummvm;

import android.content.Context;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.Charset;
import java.util.Arrays;

/**
 * Barefoot Betters storybooks installed beside Classics, for the launcher's
 * Open tiles. A book is an app of its own: Classics lists it and starts it as
 * a home screen would, and shares nothing else with it.
 *
 * The launcher reads books/installed.json under the app's files and notices
 * when it changes.
 */
final class BookList {
	private static final Charset UTF8 = Charset.forName("UTF-8");
	static final String FOLDER = "books";
	static final String FILE = "installed.json";

	// App id, and the engine and game id its cover is found by. Each app id
	// also needs its <package> line under <queries> in AndroidManifest.xml.
	private static final String[][] BOOKS = {
		{ "com.barefootbetters.storybook.spike", "storybook", "aesops-fables" },
	};

	private BookList() {
	}

	/** Writes the list of installed books, if it changed */
	static void refresh(Context context, File filesDir) {
		if (filesDir == null)
			return;

		PackageManager pm = context.getPackageManager();
		JSONArray books = new JSONArray();
		String list;
		try {
			for (String[] book : BOOKS) {
				if (launchIntent(context, book[0]) == null)
					continue;
				ApplicationInfo info;
				try {
					info = pm.getApplicationInfo(book[0], 0);
				} catch (PackageManager.NameNotFoundException e) {
					continue;
				}
				JSONObject o = new JSONObject();
				o.put("title", pm.getApplicationLabel(info).toString());
				o.put("appid", book[0]);
				o.put("engineid", book[1]);
				o.put("gameid", book[2]);
				books.put(o);
			}
			JSONObject root = new JSONObject();
			root.put("format", 1);
			root.put("books", books);
			list = root.toString();
		} catch (JSONException e) {
			Log.w(ScummVM.LOG_TAG, "BookList: can't make the list", e);
			return;
		}

		File dir = new File(filesDir, FOLDER);
		File file = new File(dir, FILE);
		byte[] bytes = list.getBytes(UTF8);
		if (sameContent(file, bytes) || (books.length() == 0 && !file.exists()))
			return;
		if (!dir.isDirectory() && !dir.mkdirs()) {
			Log.w(ScummVM.LOG_TAG, "BookList: can't create " + dir);
			return;
		}

		// Written aside and renamed, so the launcher never reads half a list
		File tmp = new File(dir, FILE + ".tmp");
		try (FileOutputStream out = new FileOutputStream(tmp)) {
			out.write(bytes);
		} catch (IOException e) {
			Log.w(ScummVM.LOG_TAG, "BookList: can't write " + tmp, e);
			tmp.delete();
			return;
		}
		if (!tmp.renameTo(file)) {
			Log.w(ScummVM.LOG_TAG, "BookList: can't replace " + file);
			tmp.delete();
			return;
		}
		Log.i(ScummVM.LOG_TAG, "BookList: " + books.length() + " book(s) installed");
	}

	/** What starts a listed book; null for any other app, or when it isn't installed */
	static Intent launchIntent(Context context, String appId) {
		for (String[] book : BOOKS) {
			if (!book[0].equals(appId))
				continue;
			PackageManager pm = context.getPackageManager();
			Intent intent = pm.getLeanbackLaunchIntentForPackage(appId);
			return intent != null ? intent : pm.getLaunchIntentForPackage(appId);
		}
		return null;
	}

	private static boolean sameContent(File file, byte[] bytes) {
		if (!file.isFile() || file.length() != bytes.length)
			return false;
		byte[] old = new byte[bytes.length];
		try (FileInputStream in = new FileInputStream(file)) {
			int off = 0;
			while (off < old.length) {
				int n = in.read(old, off, old.length - off);
				if (n < 0)
					return false;
				off += n;
			}
		} catch (IOException e) {
			return false;
		}
		return Arrays.equals(old, bytes);
	}
}
