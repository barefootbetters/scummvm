// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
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

import java.util.Locale;
import java.util.regex.Pattern;

/**
 * A game code: a beta tester's key, typed on the TV under Add Game. A valid
 * code is turned into the manifest URL on the one host built in, checked
 * there, and stored where the launch-time fetch and the install screen read
 * it. Removing it takes the Get tiles away; installed games and saves stay.
 *
 * Neither the code nor the URL is ever logged: only the host.
 */
public final class GameCode {
	/** The only host a game code is sent to. */
	static final String HOST = "beta-data.barefootbetters.com";
	private static final String MANIFEST_PREFIX = "https://" + HOST + "/m/";
	/** The Worker's key pattern: 20 Crockford base32 characters. */
	private static final Pattern CODE = Pattern.compile("^[0-9A-HJKMNP-TV-Z]{20}$");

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
	 * Asks for a code, checks it with the server and stores it. onClosed runs
	 * on the UI thread once the last dialog closes, whatever the outcome.
	 */
	public static void showEnterDialog(final Activity activity, final Runnable onClosed) {
		final int pad = dp(activity, 20);
		LinearLayout col = new LinearLayout(activity);
		col.setOrientation(LinearLayout.VERTICAL);
		col.setPadding(pad, pad / 2, pad, 0);

		TextView help = new TextView(activity);
		help.setText("Type the game code you were given. Capitals, spaces and dashes don't matter.");
		help.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
		col.addView(help);

		final EditText field = new EditText(activity);
		field.setSingleLine(true);
		field.setHint("XXXX-XXXX-XXXX-XXXX-XXXX");
		field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS
			| InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
		field.setImeOptions(EditorInfo.IME_ACTION_DONE);
		field.setFilters(new InputFilter[] { new InputFilter.AllCaps(), new InputFilter.LengthFilter(40) });
		field.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
		col.addView(field);

		final TextView status = new TextView(activity);
		status.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
		status.setPadding(0, pad / 2, 0, 0);
		col.addView(status);

		final boolean[] added = { false };
		final AlertDialog d = new AlertDialog.Builder(activity)
			.setTitle("Enter a game code")
			.setView(col)
			.setPositiveButton("Add", null)
			.setNegativeButton("Cancel", null)
			.create();
		d.setOnDismissListener(new DialogInterface.OnDismissListener() {
			@Override
			public void onDismiss(DialogInterface dialog) {
				if (!added[0]) {
					onClosed.run();
				}
			}
		});
		d.setOnShowListener(new DialogInterface.OnShowListener() {
			@Override
			public void onShow(DialogInterface dialog) {
				final Button add = d.getButton(AlertDialog.BUTTON_POSITIVE);
				final Button cancel = d.getButton(AlertDialog.BUTTON_NEGATIVE);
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
				add.setOnClickListener(new View.OnClickListener() {
					@Override
					public void onClick(View v) {
						final String code = normalize(field.getText().toString());
						if (code == null) {
							status.setText("A game code has 20 letters and numbers. Check it and try again.");
							return;
						}
						setBusy(true);
						status.setText("Checking the code...");
						new Thread(new Runnable() {
							@Override
							public void run() {
								final int games = check(activity, code);
								activity.runOnUiThread(new Runnable() {
									@Override
									public void run() {
										setBusy(false);
										if (games < 0) {
											status.setText(games == NOT_FOUND
												? "That code didn't work. Check it with Jeff."
												: "Couldn't reach the game server. Check the TV's internet connection.");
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
					}
				});
			}
		});
		d.show();
		field.requestFocus();
	}

	private static final int NOT_FOUND = -1;
	private static final int UNREACHABLE = -2;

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
		Packages.prefs(context).edit().putString(Packages.PREF_MANIFEST_URL, url).commit();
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
	 * Get tiles; installed games and saves stay. onClosed runs on the UI
	 * thread once the dialog closes.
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

	private static void remove(Context context) {
		PackageStore store = new PackageStore(context.getApplicationContext());
		Packages.prefs(context).edit().remove(Packages.PREF_MANIFEST_URL).commit();
		AvailableList.delete(store, "the player removed the game code");
		store.log("Game code removed; installed games are kept");
	}

	private static int dp(Context context, int v) {
		return Math.round(v * context.getResources().getDisplayMetrics().density);
	}
}
