package org.scummvm.scummvm;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.os.Environment;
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
 * A game that runs in RetroArch gets an Open tile too, when RetroArch is
 * installed: Classics starts RetroArch and names the core, the game and the
 * settings file to use (CL-022). Those files are RetroArch's, out of our
 * reach, so the tile can't tell whether they're there.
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

	// RetroArch's 32-bit Android app, and what its activity takes to start a game
	private static final String RETROARCH = "com.retroarch.ra32";
	private static final String RETROARCH_ACTIVITY = "com.retroarch.browser.retroactivity.RetroActivityFuture";

	// The one game that runs there. Its folder is under RetroArch's own
	// external files; the core is where RetroArch installs cores
	private static final String RETRO_TITLE = "Castlevania: Symphony of the Night";
	private static final String RETRO_ENGINE = "playstation";
	private static final String RETRO_GAME = "castlevania-symphony-of-the-night";
	private static final String RETRO_FOLDER = "sotn";
	private static final String RETRO_DISC = "Castlevania - Symphony of the Night (USA).cue";
	private static final String RETRO_CORE = "pcsx_rearmed_libretro_android.so";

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
			if (retroArchIntent(context) != null) {
				JSONObject o = new JSONObject();
				o.put("title", RETRO_TITLE);
				o.put("appid", RETROARCH);
				o.put("engineid", RETRO_ENGINE);
				o.put("gameid", RETRO_GAME);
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

	static boolean isRetroArch(String appId) {
		return RETROARCH.equals(appId);
	}

	/** What starts a listed book; null for any other app, or when it isn't installed */
	static Intent launchIntent(Context context, String appId) {
		if (RETROARCH.equals(appId))
			return retroArchIntent(context);
		for (String[] book : BOOKS) {
			if (!book[0].equals(appId))
				continue;
			PackageManager pm = context.getPackageManager();
			Intent intent = pm.getLeanbackLaunchIntentForPackage(appId);
			return intent != null ? intent : pm.getLaunchIntentForPackage(appId);
		}
		return null;
	}

	/** What starts the game in RetroArch; null when RetroArch isn't installed */
	private static Intent retroArchIntent(Context context) {
		ApplicationInfo info;
		try {
			info = context.getPackageManager().getApplicationInfo(RETROARCH, 0);
		} catch (PackageManager.NameNotFoundException e) {
			return null;
		}
		if (!info.enabled)
			return null;
		String storage = Environment.getExternalStorageDirectory().getAbsolutePath();
		String files = storage + "/Android/data/" + RETROARCH + "/files";
		String folder = files + "/" + RETRO_FOLDER;
		// The same values RetroArch's own start screen passes
		return new Intent(Intent.ACTION_MAIN)
			.setComponent(new ComponentName(RETROARCH, RETROARCH_ACTIVITY))
			.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
			.putExtra("ROM", folder + "/" + RETRO_DISC)
			.putExtra("LIBRETRO", info.dataDir + "/cores/" + RETRO_CORE)
			.putExtra("CONFIGFILE", folder + "/retroarch.cfg")
			.putExtra("DATADIR", info.dataDir)
			.putExtra("APK", info.sourceDir)
			.putExtra("SDCARD", storage)
			.putExtra("EXTERNAL", files);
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
