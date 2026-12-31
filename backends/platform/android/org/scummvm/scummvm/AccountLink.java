package org.scummvm.scummvm;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.os.Build;
import android.os.SystemClock;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import android.util.Log;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.Charset;
import java.security.GeneralSecurityException;
import java.security.KeyStore;
import java.util.UUID;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.ScheduledFuture;
import java.util.concurrent.ThreadFactory;
import java.util.concurrent.TimeUnit;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/**
 * Links this TV to a household's account, for the launcher's Account screen
 * (gui/account.cpp). A person signs in and approves the TV on a phone, so
 * nothing is typed here. A build has accounts when it's given an address, the
 * Gradle property tvAppAccountUrl.
 *
 * Everything runs on its own thread, and nothing waits for it. Requests are
 * made only once the player opens the screen. A code goes on being watched
 * after they leave it, as the phone can still approve it. The token, the code
 * and the household's name are never logged.
 */
final class AccountLink {
	private static final Charset UTF8 = Charset.forName("UTF-8");
	// Left out of backups by res/xml/backup_rules.xml and data_extraction_rules.xml
	private static final String PREFS = "account_link";
	private static final String PREF_INSTALL_ID = "install_id";
	private static final String PREF_TOKEN = "token";
	private static final String PREF_NAME = "name";
	private static final String KEY_ALIAS = "account_link";

	// As gui/account.cpp has them
	static final int STATE_NONE = 0;
	static final int STATE_SIGNED_OUT = 1;
	static final int STATE_STARTING = 2;
	static final int STATE_WAITING = 3;
	static final int STATE_LINKED = 4;
	static final int STATE_DENIED = 5;
	static final int STATE_EXPIRED = 6;
	static final int STATE_FAILED = 7;
	static final int STATE_SIGN_OUT_FAILED = 8;

	static final int ACTION_CHECK = 0;
	static final int ACTION_START = 1;
	static final int ACTION_SIGN_OUT = 2;

	private static final int TIMEOUT_MS = 10000;
	private static final int MAX_BYTES = 16 * 1024;
	private static final int MIN_INTERVAL_S = 5;
	private static final int BUSY_WAIT_S = 60;

	// One thread, so a poll never overlaps a sign-out or a new code
	private static final ScheduledExecutorService _worker = Executors.newSingleThreadScheduledExecutor(new ThreadFactory() {
		public Thread newThread(Runnable r) {
			Thread t = new Thread(r, "AccountLink");
			t.setDaemon(true);
			return t;
		}
	});

	private static int _state = STATE_NONE;
	private static String _name = "";
	private static String _userCode = "";
	private static String _address = "";
	private static String _qrAddress = "";
	private static long _expiresAt = 0;
	// Whether the last failure was this TV's connection, not the server
	private static boolean _offline = false;
	// Raised by each change of state, so an answer to an older code is dropped
	private static int _attempt = 0;
	private static ScheduledFuture<?> _poll = null;

	private AccountLink() {
	}

	/** An answer other than 2xx; error is the server's code for it */
	private static final class Refused extends IOException {
		final int status;
		final String error;

		Refused(int status, String error) {
			super("HTTP " + status + " " + error);
			this.status = status;
			this.error = error;
		}
	}

	static boolean isOn() {
		return !BuildConfig.ACCOUNT_URL.isEmpty();
	}

	/** What the screen shows: the state, name, code, address, QR address, seconds left and 1 if the TV was offline, one per line */
	static synchronized String info(Context context) {
		if (!isOn())
			return String.valueOf(STATE_NONE);
		if (_state == STATE_NONE) {
			SharedPreferences prefs = prefs(context);
			_name = prefs.getString(PREF_NAME, "");
			_state = prefs.contains(PREF_TOKEN) ? STATE_LINKED : STATE_SIGNED_OUT;
		}
		long left = _state == STATE_WAITING ? Math.max(0, (_expiresAt - SystemClock.elapsedRealtime()) / 1000) : 0;
		return _state + "\n" + _name + "\n" + _userCode + "\n" + _address + "\n" + _qrAddress + "\n" + left + "\n" + (_offline ? 1 : 0);
	}

	static void act(Context context, int action) {
		if (!isOn())
			return;
		final Context app = context.getApplicationContext();
		info(app);
		switch (action) {
		case ACTION_CHECK:
			// Only opening the screen asks in this state, so the message has been
			// seen. Not in check(), which can run just after a failed sign-out
			synchronized (AccountLink.class) {
				if (_state == STATE_SIGN_OUT_FAILED)
					_state = STATE_LINKED;
			}
			_worker.execute(new Runnable() {
				public void run() {
					check(app);
				}
			});
			break;
		case ACTION_START: {
			final int attempt = begin(STATE_STARTING);
			_worker.execute(new Runnable() {
				public void run() {
					start(app, attempt);
				}
			});
			break;
		}
		case ACTION_SIGN_OUT:
			_worker.execute(new Runnable() {
				public void run() {
					signOut(app);
				}
			});
			break;
		default:
			break;
		}
	}

	/** Drops any code being waited on and moves to a state */
	private static synchronized int begin(int state) {
		if (_poll != null)
			_poll.cancel(false);
		_poll = null;
		_userCode = _address = _qrAddress = "";
		_state = state;
		return ++_attempt;
	}

	private static synchronized void finish(int attempt, int state) {
		if (attempt == _attempt)
			begin(state);
	}

	private static void start(Context context, int attempt) {
		try {
			JSONObject body = new JSONObject();
			body.put("install_id", installId(context));
			body.put("manufacturer", Build.MANUFACTURER);
			body.put("model", Build.MODEL);
			body.put("os_version", Build.VERSION.RELEASE);
			body.put("app_version", BuildConfig.VERSION_NAME);
			JSONObject answer = call("POST", "/v1/device-links", body, null);
			String secret = answer.getString("device_secret");
			int interval = Math.max(MIN_INTERVAL_S, answer.getInt("interval"));
			synchronized (AccountLink.class) {
				if (attempt != _attempt)
					return;
				_userCode = line(answer.getString("user_code"));
				_address = line(answer.getString("verification_uri"));
				_qrAddress = line(answer.getString("verification_uri_complete"));
				_expiresAt = SystemClock.elapsedRealtime() + answer.getInt("expires_in") * 1000L;
				_state = STATE_WAITING;
				pollIn(context, attempt, secret, interval, interval);
			}
		} catch (IOException | JSONException e) {
			Log.i(ScummVM.LOG_TAG, "AccountLink: can't get a code: " + reason(e));
			noteOffline(context, e);
			finish(attempt, STATE_FAILED);
		}
	}

	private static synchronized void pollIn(final Context context, final int attempt, final String secret, final int interval, int seconds) {
		if (attempt != _attempt)
			return;
		_poll = _worker.schedule(new Runnable() {
			public void run() {
				poll(context, attempt, secret, interval);
			}
		}, seconds, TimeUnit.SECONDS);
	}

	private static void poll(Context context, int attempt, String secret, int interval) {
		synchronized (AccountLink.class) {
			if (attempt != _attempt)
				return;
			if (SystemClock.elapsedRealtime() >= _expiresAt) {
				begin(STATE_EXPIRED);
				return;
			}
		}
		try {
			JSONObject body = new JSONObject();
			body.put("device_secret", secret);
			JSONObject answer = call("POST", "/v1/device-links/token", body, null);
			String token = answer.getString("token");
			String name = line(answer.getString("display_name"));
			synchronized (AccountLink.class) {
				if (attempt == _attempt) {
					save(context, token, name);
					_name = name;
					begin(STATE_LINKED);
					return;
				}
			}
			// A new code was asked for meanwhile: give the token back
			call("DELETE", "/v1/device-session", null, token);
		} catch (Refused e) {
			if (e.error.equals("authorization_pending"))
				pollIn(context, attempt, secret, interval, interval);
			else if (e.status == 429 || e.status >= 500)
				pollIn(context, attempt, secret, interval, BUSY_WAIT_S);
			else if (e.error.equals("slow_down"))
				pollIn(context, attempt, secret, interval + 5, interval + 5);
			else if (e.error.equals("access_denied"))
				finish(attempt, STATE_DENIED);
			else
				finish(attempt, STATE_EXPIRED);
		} catch (IOException e) {
			// Offline for a moment: the code is still good
			pollIn(context, attempt, secret, interval, interval);
		} catch (JSONException | GeneralSecurityException e) {
			Log.w(ScummVM.LOG_TAG, "AccountLink: can't keep the link: " + reason(e));
			noteOffline(context, e);
			finish(attempt, STATE_FAILED);
		}
	}

	/** Whether the account still has this TV. Offline, the link stays */
	private static void check(Context context) {
		if (!prefs(context).contains(PREF_TOKEN))
			return;
		String token = token(context);
		if (token == null) {
			forget(context);
			return;
		}
		try {
			String name = line(call("GET", "/v1/me", null, token).getString("display_name"));
			synchronized (AccountLink.class) {
				_name = name;
				prefs(context).edit().putString(PREF_NAME, name).apply();
			}
		} catch (Refused e) {
			if (e.status == 401)
				forget(context);
		} catch (IOException | JSONException e) {
			Log.i(ScummVM.LOG_TAG, "AccountLink: can't check the link: " + reason(e));
		}
	}

	private static void signOut(Context context) {
		String token = token(context);
		try {
			if (token != null)
				call("DELETE", "/v1/device-session", null, token);
		} catch (Refused e) {
			if (e.status != 401) {
				signOutFailed(context, e);
				return;
			}
		} catch (IOException | JSONException e) {
			signOutFailed(context, e);
			return;
		}
		forget(context);
	}

	// The link is kept, so the TV doesn't stay on the account unseen
	private static synchronized void signOutFailed(Context context, Exception e) {
		Log.i(ScummVM.LOG_TAG, "AccountLink: can't sign out: " + reason(e));
		noteOffline(context, e);
		_state = STATE_SIGN_OUT_FAILED;
	}

	/** Any answer at all means the TV is online */
	private static synchronized void noteOffline(Context context, Exception e) {
		_offline = e instanceof IOException && !(e instanceof Refused) && !isOnline(context);
	}

	private static boolean isOnline(Context context) {
		ConnectivityManager cm = (ConnectivityManager)context.getSystemService(Context.CONNECTIVITY_SERVICE);
		NetworkCapabilities caps = cm == null ? null : cm.getNetworkCapabilities(cm.getActiveNetwork());
		return caps != null && caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED);
	}

	private static synchronized void forget(Context context) {
		prefs(context).edit().remove(PREF_TOKEN).remove(PREF_NAME).commit();
		_name = "";
		begin(STATE_SIGNED_OUT);
	}

	// region Storage

	private static SharedPreferences prefs(Context context) {
		return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
	}

	/** A random id made on this install, so a TV linked again isn't listed twice */
	private static synchronized String installId(Context context) {
		String id = prefs(context).getString(PREF_INSTALL_ID, null);
		if (id == null) {
			id = UUID.randomUUID().toString();
			prefs(context).edit().putString(PREF_INSTALL_ID, id).commit();
		}
		return id;
	}

	private static SecretKey key(boolean create) throws GeneralSecurityException, IOException {
		KeyStore store = KeyStore.getInstance("AndroidKeyStore");
		store.load(null);
		SecretKey key = (SecretKey)store.getKey(KEY_ALIAS, null);
		if (key == null && create) {
			KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
			generator.init(new KeyGenParameterSpec.Builder(KEY_ALIAS, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
				.setBlockModes(KeyProperties.BLOCK_MODE_GCM)
				.setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
				.build());
			key = generator.generateKey();
		}
		return key;
	}

	private static void save(Context context, String token, String name) throws GeneralSecurityException, IOException {
		Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
		cipher.init(Cipher.ENCRYPT_MODE, key(true));
		String kept = Base64.encodeToString(cipher.getIV(), Base64.NO_WRAP) + ":"
			+ Base64.encodeToString(cipher.doFinal(token.getBytes(UTF8)), Base64.NO_WRAP);
		if (!prefs(context).edit().putString(PREF_TOKEN, kept).putString(PREF_NAME, name).commit())
			throw new GeneralSecurityException("not written");
	}

	/** The saved token, or null if there's none or this TV's key can't open it */
	private static String token(Context context) {
		String kept = prefs(context).getString(PREF_TOKEN, null);
		if (kept == null)
			return null;
		try {
			String[] parts = kept.split(":");
			SecretKey key = key(false);
			if (parts.length != 2 || key == null)
				return null;
			Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
			cipher.init(Cipher.DECRYPT_MODE, key, new GCMParameterSpec(128, Base64.decode(parts[0], Base64.NO_WRAP)));
			return new String(cipher.doFinal(Base64.decode(parts[1], Base64.NO_WRAP)), UTF8);
		} catch (GeneralSecurityException | IOException | IllegalArgumentException e) {
			Log.w(ScummVM.LOG_TAG, "AccountLink: can't read the saved link: " + reason(e));
			return null;
		}
	}

	// endregion
	// region Requests

	private static JSONObject call(String method, String path, JSONObject body, String token) throws IOException, JSONException {
		HttpURLConnection conn = (HttpURLConnection)new URL(BuildConfig.ACCOUNT_URL + path).openConnection();
		conn.setConnectTimeout(TIMEOUT_MS);
		conn.setReadTimeout(TIMEOUT_MS);
		conn.setUseCaches(false);
		// A redirect would take the token along
		conn.setInstanceFollowRedirects(false);
		conn.setRequestMethod(method);
		if (token != null)
			conn.setRequestProperty("Authorization", "Bearer " + token);
		try {
			if (body != null) {
				conn.setDoOutput(true);
				conn.setRequestProperty("Content-Type", "application/json");
				try (OutputStream out = conn.getOutputStream()) {
					out.write(body.toString().getBytes(UTF8));
				}
			}
			int status = conn.getResponseCode();
			boolean ok = status >= 200 && status < 300;
			String text = read(ok ? conn.getInputStream() : conn.getErrorStream());
			if (ok)
				return text.isEmpty() ? new JSONObject() : new JSONObject(text);
			String error = "";
			try {
				error = new JSONObject(text).optString("error", "");
			} catch (JSONException e) {
				// Not our server's answer; the status says enough
			}
			throw new Refused(status, error);
		} finally {
			conn.disconnect();
		}
	}

	private static String read(InputStream in) throws IOException {
		if (in == null)
			return "";
		try (InputStream stream = in) {
			ByteArrayOutputStream buf = new ByteArrayOutputStream();
			byte[] chunk = new byte[4096];
			int n;
			while ((n = stream.read(chunk)) > 0) {
				buf.write(chunk, 0, n);
				if (buf.size() > MAX_BYTES)
					throw new IOException("answer too large");
			}
			return new String(buf.toByteArray(), UTF8);
		}
	}

	// endregion

	private static String line(String text) {
		return text.replaceAll("\\p{Cntrl}", " ").trim();
	}

	// A JSONException quotes the text it couldn't read, which can hold the token
	private static String reason(Exception e) {
		return e instanceof Refused ? e.getMessage() : e.getClass().getSimpleName();
	}
}
