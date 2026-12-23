// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.app.Activity;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.util.Locale;

/**
 * The one-package install screen, opened from a Get tile or a tray's Update
 * in the library (WP-145). It shows the game's title, a progress bar ("MB of
 * MB", then "Extracting") and Cancel. It reuses the store: fetch, then a
 * pending add or update, then a restart that brings the library back with the
 * game playable.
 *
 * available.json holds no URLs, so the screen loads the stored manifest again
 * for the entry. Cancel stops the download as an interrupted one, so its
 * partial file stays and choosing the game again resumes it.
 */
public class InstallActivity extends Activity {
	static final String EXTRA_PACKAGE_ID = "org.scummvm.scummvm.advanced.PACKAGE_ID";

	/** The id being installed, so a repeated OK on the tile can't start a second install. */
	private static volatile String _running;

	private PackageStore _store;
	private String _id;

	private TextView _title;
	private TextView _status;
	private ProgressBar _bar;
	private Button _button;

	private volatile boolean _cancel;
	private volatile boolean _done;

	@Override
	protected void onCreate(Bundle savedInstanceState) {
		super.onCreate(savedInstanceState);
		_store = new PackageStore(this);
		_id = getIntent().getStringExtra(EXTRA_PACKAGE_ID);
		buildUi();
		if (_id == null || _running != null) {
			_store.log("Install screen: " + (_id == null ? "no package id" : "already installing " + _running) + "; closing");
			finish();
			return;
		}
		_running = _id;
		_store.log("Install screen opened for " + _id);
		start();
	}

	@Override
	protected void onNewIntent(Intent intent) {
		super.onNewIntent(intent);
		// singleTop: a repeated OK on the tile lands here. One install at a time.
	}

	// ------------------------------------------------------------------ UI

	private void buildUi() {
		LinearLayout col = new LinearLayout(this);
		col.setOrientation(LinearLayout.VERTICAL);
		col.setGravity(Gravity.CENTER);
		int pad = dp(64);
		col.setPadding(pad, pad, pad, pad);

		String title = _id == null ? null : AvailableList.title(_store, _id);
		_title = text(title != null ? title : (_id == null ? "" : _id), 30);
		col.addView(_title);

		_bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
		_bar.setMax(1000);
		_bar.setIndeterminate(true);
		LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(24));
		lp.setMargins(0, dp(24), 0, dp(12));
		col.addView(_bar, lp);

		_status = text("Checking the game server...", 20);
		col.addView(_status);

		_button = new Button(this);
		_button.setText("Cancel");
		_button.setFocusable(true);
		_button.setOnClickListener(new View.OnClickListener() {
			@Override
			public void onClick(View v) {
				onButton();
			}
		});
		LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
		bp.setMargins(0, dp(24), 0, 0);
		col.addView(_button, bp);

		setContentView(col);
		_button.requestFocus();
		registerBack();
	}

	private TextView text(String s, int sp) {
		TextView t = new TextView(this);
		t.setText(s);
		t.setGravity(Gravity.CENTER);
		t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
		return t;
	}

	private int dp(int v) {
		return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics());
	}

	private void ui(Runnable r) {
		runOnUiThread(r);
	}

	private void setStatus(final String s) {
		ui(new Runnable() {
			@Override
			public void run() {
				_status.setText(s);
			}
		});
	}

	/** Ends the attempt: a plain message, and the button goes back to the library. */
	private void fail(final String message) {
		_done = true;
		ui(new Runnable() {
			@Override
			public void run() {
				_bar.setVisibility(View.INVISIBLE);
				_status.setText(message);
				_button.setText("Back to the library");
				_button.setEnabled(true);
				_button.requestFocus();
			}
		});
	}

	private void onButton() {
		if (_done) {
			finish();
		} else if (!_cancel) {
			_cancel = true;
			_button.setEnabled(false);
			_status.setText("Cancelling...");
		}
	}

	/**
	 * Back acts as Cancel. From Android 14 the app opts in to predictive back
	 * (enableOnBackInvokedCallback, as ScummVMEvents), so Back reaches a
	 * registered callback instead of onKeyDown; without one the system just
	 * finishes the screen while the download goes on.
	 */
	private void registerBack() {
		if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
			getOnBackInvokedDispatcher().registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT,
				new OnBackInvokedCallback() {
					@Override
					public void onBackInvoked() {
						onButton();
					}
				});
		}
	}

	@Override
	public boolean onKeyDown(int keyCode, KeyEvent event) {
		if (keyCode == KeyEvent.KEYCODE_BACK) {
			onButton();
			return true;
		}
		return super.onKeyDown(keyCode, event);
	}

	@Override
	protected void onDestroy() {
		super.onDestroy();
		// Leaving the screen any other way (Home, the system closing it) cancels
		// a download still running, so it can't restart ScummVM later unasked.
		// Once verified it is too late, and the install finishes.
		if (!_done) {
			_cancel = true;
		}
	}

	// ------------------------------------------------------------- install

	private void start() {
		new Thread(new Runnable() {
			@Override
			public void run() {
				try {
					install();
				} finally {
					// Only when the work has stopped: a new install of the same
					// package must not write the partial file while this one does.
					_running = null;
				}
			}
		}, "TVPackages-install-" + _id).start();
	}

	/**
	 * A package that's installed but has no library entry (Remove Game used to
	 * take only the entry away, and leave the files): puts it back in the
	 * library with no download.
	 *
	 * @return true if it did, or failed with a message
	 */
	private boolean addAgain() {
		JSONObject rec = _store.readInstalled().optJSONObject(_id);
		if (rec == null || !_store.targetsFor(new File(getFilesDir(), "scummvm.ini"), _id).isEmpty()) {
			return false;
		}
		String version = rec.optString("version");
		setStatus("Checking the copy already on this device...");
		try {
			if (!_store.reusable(_id, version)) {
				return false;
			}
			JSONObject op = new JSONObject();
			op.put("op", "add");
			op.put("id", _id);
			op.put("version", version);
			op.put("sha256", rec.optString("sha256"));
			_store.setPending(op);
		} catch (Exception ex) {
			_store.log("Adding " + _id + " " + version + " again failed: " + ex);
			fail("Couldn't add this game (" + ex.getMessage() + "). Try again.");
			return true;
		}
		_store.log("Install screen: " + _id + " " + version + " is already on this device; restarting ScummVM to add it");
		openLibrary();
		return true;
	}

	/** Back to the library, restarting ScummVM to apply the pending operation. */
	private void openLibrary() {
		_done = true;
		setStatus("Done. Opening the library...");
		ui(new Runnable() {
			@Override
			public void run() {
				Packages.restart(InstallActivity.this);
				finish();
			}
		});
	}

	private void install() {
		if (addAgain()) {
			return;
		}
		if (_cancel) {
			_done = true;
			ui(new Runnable() {
				@Override
				public void run() {
					finish();
				}
			});
			return;
		}
		setStatus("Checking the game server...");
		String url = getSharedPreferences(Packages.PREFS, MODE_PRIVATE).getString(Packages.PREF_MANIFEST_URL, "");
		if (!PackageManifest.isHttpsUrl(url)) {
			fail("This test build has no game server set.");
			return;
		}
		final PackageManifest.Entry e;
		try {
			PackageManifest m = _store.fetchManifest(url);
			AvailableList.write(_store, m);
			e = find(m, _id);
		} catch (PackageStore.HttpStatusException ex) {
			_store.log("Install of " + _id + ": the manifest load failed: " + ex.getMessage());
			if (ex.code == 404) {
				AvailableList.delete(_store, "HTTP 404 on install: the key is revoked or has expired");
				fail("This game isn't available to you any more.");
			} else {
				fail("The game server didn't answer (" + ex.getMessage() + "). Try again later.");
			}
			return;
		} catch (IOException ex) {
			_store.log("Install of " + _id + ": the manifest load failed: " + ex.getClass().getSimpleName());
			fail("Can't reach the game server. Check the TV's network connection, then choose the game again.");
			return;
		} catch (Exception ex) {
			// Only the class: org.json can quote the whole body, URLs and key included.
			_store.log("Install of " + _id + ": the manifest load failed: " + ex.getClass().getSimpleName());
			fail("The game server's list couldn't be read. Try again later.");
			return;
		}
		if (e == null) {
			fail("This game isn't offered any more.");
			return;
		}

		JSONObject installed = _store.readInstalled().optJSONObject(e.id);
		final boolean update = installed != null;
		if (update && PackageManifest.compareVersions(e.version, installed.optString("version")) <= 0) {
			fail(e.title + " is up to date.");
			return;
		}
		final long resumable = _store.resumableBytes(e);
		ui(new Runnable() {
			@Override
			public void run() {
				_title.setText((update ? "Updating " : "Getting ") + e.title);
				_status.setText(String.format(Locale.US, "%.1f MB to download%s", e.size / 1048576.0,
					resumable > 0 ? String.format(Locale.US, ", %.1f MB of it already here", resumable / 1048576.0) : ""));
			}
		});

		try {
			_store.fetch(e, new PackageStore.Progress() {
				private long _lastUi;

				@Override
				void onProgress(String message) {
					if (message.startsWith("Verified")) {
						ui(new Runnable() {
							@Override
							public void run() {
								_bar.setIndeterminate(true);
								_status.setText("Extracting...");
								// Too late to cancel: the download is verified.
								_button.setEnabled(false);
							}
						});
					}
				}

				@Override
				void onBytes(final long done, final long total) throws PackageStore.CancelledException {
					if (_cancel) {
						throw new PackageStore.CancelledException();
					}
					long now = SystemClock.uptimeMillis();
					if (now - _lastUi < 250 && done < total) {
						return;
					}
					_lastUi = now;
					ui(new Runnable() {
						@Override
						public void run() {
							if (_cancel) {
								return;
							}
							_bar.setIndeterminate(false);
							_bar.setProgress((int) (total > 0 ? done * 1000 / total : 0));
							_status.setText(String.format(Locale.US, "%.1f of %.1f MB", done / 1048576.0, total / 1048576.0));
						}
					});
				}
			});
			JSONObject op = new JSONObject();
			op.put("op", update ? "update" : "add");
			op.put("id", e.id);
			op.put("version", e.version);
			op.put("sha256", e.sha256);
			_store.setPending(op);
			_store.log("Install screen: " + e.id + " " + e.version + " is ready; restarting ScummVM to "
				+ (update ? "switch to it" : "add it"));
			openLibrary();
		} catch (PackageStore.CancelledException ex) {
			_done = true;
			ui(new Runnable() {
				@Override
				public void run() {
					finish();
				}
			});
		} catch (PackageStore.RefusedException ex) {
			fail("Couldn't install " + e.title + ": " + ex.getMessage());
		} catch (Exception ex) {
			long kept = _store.resumableBytes(e);
			fail("The download stopped (" + ex.getMessage() + ")."
				+ (kept > 0 ? String.format(Locale.US, " %.1f MB are kept: choose the game again to continue.", kept / 1048576.0) : ""));
		}
	}

	private static PackageManifest.Entry find(PackageManifest m, String id) {
		for (PackageManifest.Entry e : m.entries) {
			if (e.id.equals(id)) {
				return e;
			}
		}
		return null;
	}
}
