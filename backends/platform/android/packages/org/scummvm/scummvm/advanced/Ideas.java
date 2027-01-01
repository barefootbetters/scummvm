// Classics (CL-015): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.content.Context;
import android.content.pm.PackageManager;
import android.util.Base64;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;
import java.util.TimeZone;
import java.util.UUID;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

/**
 * Ideas shared from a game's menu, on a TV with a game code.
 *
 * Each waits in the app's own ideas/ folder as &lt;uuid&gt;.json, with the
 * game's picture beside it as &lt;uuid&gt;.png, until the server says it has
 * it (POST /i). Sending is tried at once, when the app starts, and every few
 * minutes while something waits and the app runs. The uuid lets the server
 * keep an idea once however often it's sent.
 */
public final class Ideas {
	private static final String FOLDER = "ideas";
	/** More than this waiting means nothing gets through, so no more are taken. */
	private static final int MAX_WAITING = 50;
	private static final long MAX_FILE_BYTES = 8 * 1024 * 1024;
	private static final int RETRY_MINUTES = 5;

	/** One thread, so ideas go one at a time and never twice at once. */
	private static final ScheduledExecutorService SENDER = Executors.newSingleThreadScheduledExecutor();
	private static boolean retryDue;

	private Ideas() {
	}

	private static File folder(Context context) {
		return new File(context.getFilesDir(), FOLDER);
	}

	private static File[] waiting(Context context) {
		File[] files = folder(context).listFiles((dir, name) -> name.endsWith(".json"));
		if (files == null) {
			return new File[0];
		}
		Arrays.sort(files, (a, b) -> Long.compare(a.lastModified(), b.lastModified()));
		return files;
	}

	private static File pictureOf(File idea) {
		return new File(idea.getPath().replaceFirst("\\.json$", ".png"));
	}

	/**
	 * Saves an idea on the TV and starts sending it. Doesn't wait for the
	 * network. False when the idea couldn't be saved.
	 */
	public static boolean keep(Context context, byte[] png, String json) {
		final Context app = context.getApplicationContext();
		PackageStore store = new PackageStore(app);
		if (waiting(app).length >= MAX_WAITING) {
			store.log("Idea not kept: " + MAX_WAITING + " are waiting to be sent");
			return false;
		}
		String id = UUID.randomUUID().toString();
		File file = new File(folder(app), id + ".json");
		File picture = pictureOf(file);
		try {
			JSONObject idea = new JSONObject(json);
			idea.put("id", id);
			idea.put("app", app.getPackageManager().getPackageInfo(app.getPackageName(), 0).versionName);
			SimpleDateFormat time = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.US);
			time.setTimeZone(TimeZone.getTimeZone("UTC"));
			idea.put("at", time.format(new Date()));
			folder(app).mkdirs();
			// The picture first: once there is a .json, the idea is whole
			if (png != null) {
				FileOutputStream out = new FileOutputStream(picture);
				try {
					out.write(png);
					out.getFD().sync();
				} finally {
					out.close();
				}
			}
			PackageStore.writeJson(file, idea);
		} catch (IOException | JSONException | PackageManager.NameNotFoundException e) {
			picture.delete();
			store.log("Idea not kept: " + e.getClass().getSimpleName());
			return false;
		}
		store.log("Idea kept, " + (png != null ? png.length : 0) + " bytes of picture");
		sendInBackground(app);
		return true;
	}

	/** Sends what's waiting, off the calling thread. */
	public static void sendInBackground(Context context) {
		final Context app = context.getApplicationContext();
		SENDER.execute(() -> send(app));
	}

	private static void send(final Context app) {
		File[] files = waiting(app);
		if (files.length == 0) {
			return;
		}
		PackageStore store = new PackageStore(app);
		String key = GameCode.storedKey(app);
		if (key == null) {
			store.log(files.length + " idea(s) waiting for a game code");
			return;
		}
		for (File file : files) {
			int status;
			try {
				status = GameCode.post("/i", body(file, key)).status;
			} catch (JSONException e) {
				// Damaged on this TV, so it can never be sent
				status = 400;
			} catch (Exception e) {
				// Only the class: a message could hold what was sent
				store.log("Idea not sent (" + e.getClass().getSimpleName() + "); trying again later");
				retryLater(app);
				return;
			}
			if (status == 200) {
				store.log("Idea sent");
			} else if (status == 400 || status == 413) {
				store.log("Idea refused (HTTP " + status + ") and dropped");
			} else {
				store.log("Idea not taken (HTTP " + status + "); trying again later");
				retryLater(app);
				return;
			}
			file.delete();
			pictureOf(file).delete();
		}
	}

	private static String body(File file, String key) throws IOException, JSONException {
		JSONObject idea = new JSONObject(new String(PackageStore.readFully(new FileInputStream(file), MAX_FILE_BYTES), "UTF-8"));
		idea.put("key", key);
		File picture = pictureOf(file);
		if (picture.exists()) {
			idea.put("picture", Base64.encodeToString(PackageStore.readFully(new FileInputStream(picture), MAX_FILE_BYTES), Base64.NO_WRAP));
		}
		return idea.toString();
	}

	/** Runs on the sender's thread only, which guards retryDue. */
	private static void retryLater(final Context app) {
		if (retryDue) {
			return;
		}
		retryDue = true;
		SENDER.schedule(() -> {
			retryDue = false;
			send(app);
		}, RETRY_MINUTES, TimeUnit.MINUTES);
	}
}
