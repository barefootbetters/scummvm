// Classics (CL-010, CL-011): compiled into both builds, from packages/. The
// Java package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.accounts.AccountManager;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.text.InputFilter;
import android.text.InputType;
import android.util.TypedValue;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONObject;
import org.scummvm.scummvm.PlayUser;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.regex.Pattern;

import javax.net.ssl.HttpsURLConnection;

/**
 * A game code, entered on the TV under Add Game. Two ways in:
 *
 * - CL-011: the player picks their Google account in Android's own account
 *   chooser and types the 4-digit PIN they were given. The server trades the
 *   two for a key for this TV (a device key).
 * - CL-010: the long code, a beta tester's own key, typed whole. It stays
 *   behind "I have a long code".
 *
 * Either key is turned into the manifest URL on the one host built in,
 * checked there, and stored where the launch-time fetch and the install
 * screen read it. Removing it takes the Get tiles away and gives a device key
 * back to the server; installed games and saves stay.
 *
 * Neither the email, the PIN, the key nor the URL is ever logged: only the
 * host and the outcome.
 */
public final class GameCode {
	/** The only host a game code is sent to. */
	static final String HOST = "beta-data.barefootbetters.com";
	private static final String MANIFEST_PREFIX = "https://" + HOST + "/m/";
	/** The Worker's key pattern: 20 Crockford base32 characters. */
	private static final Pattern CODE = Pattern.compile("^[0-9A-HJKMNP-TV-Z]{20}$");
	private static final Pattern PIN = Pattern.compile("^[0-9]{4}$");

	/** The account chooser's request code, answered in onActivityResult. */
	public static final int REQUEST_ACCOUNT = 50100;
	/** What runs once the chooser's answer has been dealt with. */
	private static Runnable pendingClosed;

	private static final int NOT_FOUND = -1;
	private static final int UNREACHABLE = -2;
	private static final int LOCKED = -3;
	private static final int DEAD = -4;
	private static final int LIMIT = -5;

	private GameCode() {
	}

	/**
	 * The code as the Worker takes it, or null if it isn't one: upper case,
	 * no spaces or dashes, O read as 0 and I and L as 1.
	 */
	static String normalize(String raw) {
		if (raw == null) {
			return null;
		}
		String s = raw.toUpperCase(Locale.US).replaceAll("[\\s-]", "")
			.replace('O', '0').replace('I', '1').replace('L', '1');
		return CODE.matcher(s).matches() ? s : null;
	}

	/** Whether the "Remove the game code" entry belongs in Add Game's list. */
	public static boolean isStored(Context context) {
		return Packages.hasManifestUrl(context);
	}

	/**
	 * Starts entering a game code: the account chooser first, then the PIN.
	 * onClosed runs on the UI thread once the last dialog closes, whatever
	 * the outcome. Without a chooser on the device, the long code is asked
	 * for instead.
	 */
	public static void showEnterDialog(final Activity activity, final Runnable onClosed) {
		try {
			Intent pick = AccountManager.newChooseAccountIntent(null, null, new String[] { "com.google" },
				null, null, null, null);
			pendingClosed = onClosed;
			activity.startActivityForResult(pick, REQUEST_ACCOUNT);
		} catch (ActivityNotFoundException ex) {
			pendingClosed = null;
			new PackageStore(activity.getApplicationContext()).log("No account chooser here; asking for the long game code");
			showLongCodeDialog(activity, onClosed);
		}
	}

	/**
	 * The activity hands every result here first. True when it was the
	 * account chooser's, which then opens the PIN entry (or, cancelled,
	 * closes).
	 */
	public static boolean onActivityResult(Activity activity, int requestCode, int resultCode, Intent data) {
		if (requestCode != REQUEST_ACCOUNT) {
			return false;
		}
		Runnable onClosed = pendingClosed;
		pendingClosed = null;
		if (onClosed == null) {
			return true;
		}
		String email = resultCode == Activity.RESULT_OK && data != null
			? data.getStringExtra(AccountManager.KEY_ACCOUNT_NAME) : null;
		if (email == null || email.isEmpty()) {
			onClosed.run();
		} else {
			PlayUser.remember(activity, email);
			showPinDialog(activity, email, onClosed);
		}
		return true;
	}

	/** What an entry dialog asks for, and what it does with the answer. */
	private interface Entry {
		/** The value to send, or null when it isn't well formed. */
		String accept(String raw);

		/** Shown when accept() refuses the field. */
		String malformed();

		/** Shown when the server doesn't know the value. */
		String notFound();

		/** Sends the value; the number of games, or a failure. Off the UI thread. */
		int submit(Context context, String value);
	}

	private static void showPinDialog(final Activity activity, final String email, final Runnable onClosed) {
		showEntry(activity, "Type your 4 numbers",
			"For " + email + ". Type the 4 numbers Jeff gave you for this TV.",
			"4 numbers", true, onClosed, new Entry() {
				public String accept(String raw) {
					String s = raw == null ? "" : raw.replaceAll("\\s", "");
					return PIN.matcher(s).matches() ? s : null;
				}

				public String malformed() {
					return "Type the 4 numbers.";
				}

				public String notFound() {
					return "That didn't match. Check the account and the 4 numbers with Jeff.";
				}

				public int submit(Context context, String pin) {
					return activate(context, email, pin);
				}
			});
	}

	private static void showLongCodeDialog(final Activity activity, final Runnable onClosed) {
		showEntry(activity, "Enter a game code",
			"Type the game code you were given. Capitals, spaces and dashes don't matter.",
			"XXXX-XXXX-XXXX-XXXX-XXXX", false, onClosed, new Entry() {
				public String accept(String raw) {
					return normalize(raw);
				}

				public String malformed() {
					return "A game code has 20 letters and numbers. Check it and try again.";
				}

				public String notFound() {
					return "That code didn't work. Check it with Jeff.";
				}

				public int submit(Context context, String code) {
					return check(context, code);
				}
			});
	}

	/**
	 * One field, Add and Cancel; with digits, the field takes 4 numbers and
	 * "I have a long code" switches to the long code. onClosed runs once the
	 * last dialog closes.
	 */
	private static void showEntry(final Activity activity, String title, String helpText, String hint,
			final boolean digits, final Runnable onClosed, final Entry entry) {
		final int pad = dp(activity, 20);
		LinearLayout col = new LinearLayout(activity);
		col.setOrientation(LinearLayout.VERTICAL);
		col.setPadding(pad, pad / 2, pad, 0);

		TextView help = new TextView(activity);
		help.setText(helpText);
		help.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
		col.addView(help);

		final EditText field = new EditText(activity);
		field.setSingleLine(true);
		field.setHint(hint);
		if (digits) {
			field.setInputType(InputType.TYPE_CLASS_NUMBER);
			field.setFilters(new InputFilter[] { new InputFilter.LengthFilter(4) });
		} else {
			field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS
				| InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
			field.setFilters(new InputFilter[] { new InputFilter.AllCaps(), new InputFilter.LengthFilter(40) });
		}
		field.setImeOptions(EditorInfo.IME_ACTION_DONE);
		field.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
		col.addView(field);

		final TextView status = new TextView(activity);
		status.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
		status.setPadding(0, pad / 2, 0, 0);
		col.addView(status);

		// added: the outcome dialog takes over onClosed; switched: the long
		// code dialog does
		final boolean[] added = { false };
		final boolean[] switched = { false };
		AlertDialog.Builder b = new AlertDialog.Builder(activity)
			.setTitle(title)
			.setView(col)
			.setPositiveButton("Add", null)
			.setNegativeButton("Cancel", null);
		if (digits) {
			b.setNeutralButton("I have a long code", null);
		}
		final AlertDialog d = b.create();
		d.setOnDismissListener(new DialogInterface.OnDismissListener() {
			@Override
			public void onDismiss(DialogInterface dialog) {
				if (!added[0] && !switched[0]) {
					onClosed.run();
				}
			}
		});
		d.setOnShowListener(new DialogInterface.OnShowListener() {
			@Override
			public void onShow(DialogInterface dialog) {
				final Button add = d.getButton(AlertDialog.BUTTON_POSITIVE);
				final Button cancel = d.getButton(AlertDialog.BUTTON_NEGATIVE);
				final Button longCode = d.getButton(AlertDialog.BUTTON_NEUTRAL);
				// The TV keyboard's Done closes it and hands focus to Add, so
				// OK sends the code. Left to itself, the TV keyboard stays up
				// over the buttons, and BACK then closes the whole dialog.
				field.setOnEditorActionListener(new TextView.OnEditorActionListener() {
					@Override
					public boolean onEditorAction(TextView v, int actionId, KeyEvent event) {
						InputMethodManager imm = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
						if (imm != null) {
							imm.hideSoftInputFromWindow(field.getWindowToken(), 0);
						}
						add.requestFocus();
						return true;
					}
				});
				if (digits && longCode != null) {
					longCode.setOnClickListener(new View.OnClickListener() {
						@Override
						public void onClick(View v) {
							switched[0] = true;
							d.dismiss();
							showLongCodeDialog(activity, onClosed);
						}
					});
				}
				add.setOnClickListener(new View.OnClickListener() {
					@Override
					public void onClick(View v) {
						final String value = entry.accept(field.getText().toString());
						if (value == null) {
							status.setText(entry.malformed());
							return;
						}
						setBusy(true);
						status.setText("Checking...");
						new Thread(new Runnable() {
							@Override
							public void run() {
								final int games = entry.submit(activity, value);
								activity.runOnUiThread(new Runnable() {
									@Override
									public void run() {
										setBusy(false);
										if (games < 0) {
											status.setText(failure(games, entry));
											return;
										}
										added[0] = true;
										d.dismiss();
										showAdded(activity, games, onClosed);
									}
								});
							}
						}, "TVPackages-code").start();
					}

					private void setBusy(boolean busy) {
						d.setCancelable(!busy);
						field.setEnabled(!busy);
						add.setEnabled(!busy);
						cancel.setEnabled(!busy);
						if (longCode != null) {
							longCode.setEnabled(!busy);
						}
					}
				});
			}
		});
		d.show();
		field.requestFocus();
	}

	private static String failure(int code, Entry entry) {
		switch (code) {
		case NOT_FOUND:
			return entry.notFound();
		case LOCKED:
			return "Too many tries. Try again in 15 minutes.";
		case DEAD:
			return "This code has been switched off. Ask Jeff for a new one.";
		case LIMIT:
			return "This code is already on its limit of TVs. Ask Jeff.";
		default:
			return "Couldn't reach the game server. Check the TV's internet connection.";
		}
	}

	/**
	 * Trades the email and PIN for a device key (POST /a), then checks and
	 * stores it as check() does a long code. Returns the number of games, or
	 * a failure. Runs off the UI thread.
	 */
	private static int activate(Context context, String email, String pin) {
		PackageStore store = new PackageStore(context.getApplicationContext());
		String key;
		try {
			JSONObject body = new JSONObject();
			body.put("email", email);
			body.put("pin", pin);
			Reply r = post("/a", body.toString());
			if (r.status != 200) {
				store.log("Game code: the account and 4 numbers were refused by " + HOST + " (HTTP " + r.status + "); nothing stored");
				switch (r.status) {
				case 400:
				case 403:
					return NOT_FOUND;
				case 409:
					return LIMIT;
				case 410:
					return DEAD;
				case 429:
					return LOCKED;
				default:
					return UNREACHABLE;
				}
			}
			key = normalize(new JSONObject(r.body).optString("key", null));
		} catch (Exception ex) {
			// Only the class: a message could hold what was sent
			store.log("Game code not checked, " + HOST + " unreachable (" + ex.getClass().getSimpleName() + "); nothing stored");
			return UNREACHABLE;
		}
		if (key == null) {
			store.log("Game code: " + HOST + " answered without a key; nothing stored");
			return UNREACHABLE;
		}
		store.log("Game code: " + HOST + " gave this TV a key");
		int games = check(context, key);
		if (games < 0) {
			// Don't keep the TV's place on the server for a key we didn't store
			giveBack(store, key);
			return UNREACHABLE;
		}
		return games;
	}

	private static final class Reply {
		final int status;
		final String body;

		Reply(int status, String body) {
			this.status = status;
			this.body = body;
		}
	}

	/** A JSON POST to the game server. */
	private static Reply post(String path, String json) throws Exception {
		HttpsURLConnection c = (HttpsURLConnection) new URL("https://" + HOST + path).openConnection();
		try {
			c.setRequestMethod("POST");
			c.setConnectTimeout(15000);
			c.setReadTimeout(15000);
			c.setDoOutput(true);
			c.setRequestProperty("Content-Type", "application/json; charset=utf-8");
			byte[] out = json.getBytes(StandardCharsets.UTF_8);
			c.setFixedLengthStreamingMode(out.length);
			OutputStream os = c.getOutputStream();
			try {
				os.write(out);
			} finally {
				os.close();
			}
			int status = c.getResponseCode();
			InputStream in = status < 400 ? c.getInputStream() : c.getErrorStream();
			String text = "";
			if (in != null) {
				ByteArrayOutputStream buf = new ByteArrayOutputStream();
				try {
					byte[] chunk = new byte[4096];
					int n;
					while ((n = in.read(chunk)) > 0 && buf.size() < 65536) {
						buf.write(chunk, 0, n);
					}
				} finally {
					in.close();
				}
				text = new String(buf.toByteArray(), StandardCharsets.UTF_8);
			}
			return new Reply(status, text);
		} finally {
			c.disconnect();
		}
	}

	/** Gives a device key back (POST /x), freeing its TV's place. Off the UI thread. */
	private static void giveBack(PackageStore store, String key) {
		try {
			JSONObject body = new JSONObject();
			body.put("key", key);
			Reply r = post("/x", body.toString());
			store.log("Game code given back to " + HOST + " (HTTP " + r.status + ")");
		} catch (Exception ex) {
			store.log("Game code not given back, " + HOST + " unreachable (" + ex.getClass().getSimpleName() + ")");
		}
	}

	/**
	 * Fetches the code's manifest; on 200 stores the URL and writes the Get
	 * tiles. Returns the number of games the code gives, or NOT_FOUND or
	 * UNREACHABLE, having stored nothing. Runs off the UI thread.
	 */
	private static int check(Context context, String code) {
		PackageStore store = new PackageStore(context.getApplicationContext());
		String url = MANIFEST_PREFIX + code;
		PackageManifest m;
		try {
			m = store.fetchManifest(url);
		} catch (PackageStore.HttpStatusException ex) {
			store.log("Game code refused by " + HOST + " (HTTP " + ex.code + "); nothing stored");
			return ex.code == 404 ? NOT_FOUND : UNREACHABLE;
		} catch (Exception ex) {
			// Only the class: a message can hold the URL, and so the code
			store.log("Game code not checked, " + HOST + " unreachable (" + ex.getClass().getSimpleName() + "); nothing stored");
			return UNREACHABLE;
		}
		String before = storedKey(context);
		Packages.prefs(context).edit().putString(Packages.PREF_MANIFEST_URL, url).commit();
		if (before != null && !before.equals(code)) {
			// The key this one replaces frees its place under the TV limit
			giveBack(store, before);
		}
		int games = 0;
		for (PackageManifest.Entry e : m.entries) {
			if (e.engineId != null && e.gameId != null) {
				games++;
			}
		}
		store.log("Game code stored (" + HOST + "): " + games + " game(s)");
		try {
			AvailableList.write(store, m);
		} catch (Exception ex) {
			// The next start's fetch writes the tiles
			store.log("Couldn't write " + AvailableList.FILE_NAME + " after the game code: " + ex.getClass().getSimpleName());
		}
		return games;
	}

	private static void showAdded(Activity activity, int games, final Runnable onClosed) {
		String message = games == 0
			? "The code works, but has no games yet. Check it with Jeff."
			: games + (games == 1 ? " game" : " games")
				+ " added. Press BACK to go back to your games, then choose a Get tile to download one.";
		AlertDialog d = new AlertDialog.Builder(activity)
			.setTitle("Game code added")
			.setMessage(message)
			.setPositiveButton("OK", null)
			.create();
		d.setOnDismissListener(new DialogInterface.OnDismissListener() {
			@Override
			public void onDismiss(DialogInterface dialog) {
				onClosed.run();
			}
		});
		d.show();
	}

	/**
	 * Asks before removing the stored code. Removing deletes the URL and the
	 * Get tiles, and gives a device key back; installed games and saves stay.
	 * onClosed runs on the UI thread once the dialog closes.
	 */
	public static void showRemoveDialog(final Activity activity, final Runnable onClosed) {
		AlertDialog d = new AlertDialog.Builder(activity)
			.setTitle("Remove the game code?")
			.setMessage("The Get tiles go. Games you've installed, and their saves, stay.")
			.setPositiveButton("Remove", new DialogInterface.OnClickListener() {
				@Override
				public void onClick(DialogInterface dialog, int which) {
					remove(activity);
				}
			})
			.setNegativeButton("Keep it", null)
			.create();
		d.setOnDismissListener(new DialogInterface.OnDismissListener() {
			@Override
			public void onDismiss(DialogInterface dialog) {
				onClosed.run();
			}
		});
		d.show();
	}

	/** The key in the stored manifest URL, or null. */
	private static String storedKey(Context context) {
		String url = Packages.prefs(context).getString(Packages.PREF_MANIFEST_URL, null);
		return url != null && url.startsWith(MANIFEST_PREFIX)
			? normalize(url.substring(MANIFEST_PREFIX.length())) : null;
	}

	private static void remove(Context context) {
		final PackageStore store = new PackageStore(context.getApplicationContext());
		final String key = storedKey(context);
		Packages.prefs(context).edit().remove(Packages.PREF_MANIFEST_URL).commit();
		AvailableList.delete(store, "the player removed the game code");
		store.log("Game code removed; installed games are kept");
		// A device key goes back to the server, freeing this TV's place under
		// the PIN's limit. The server leaves a long code (a tester's own key)
		// alone.
		if (key != null) {
			new Thread(new Runnable() {
				@Override
				public void run() {
					giveBack(store, key);
				}
			}, "TVPackages-code").start();
		}
	}

	private static int dp(Context context, int v) {
		return Math.round(v * context.getResources().getDisplayMetrics().density);
	}
}
