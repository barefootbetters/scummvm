// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

/**
 * Whether a range request's answer may be appended to a partial download.
 * Free of Android classes, so a desktop JVM can exercise the table.
 *
 * <pre>
 *   206, Content-Range starts at the offset, validator unchanged  APPEND
 *   206, Content-Range starts elsewhere or the total differs      RESTART
 *   206, the server's validator differs from the stored one       RESTART
 *   200 (the host ignores Range, or If-Range saw a changed object) RESTART, using this body from byte 0
 *   416 (the range is past the object's end)                       RESTART, with a new request
 *   anything else                                                  an error; the partial file is kept
 * </pre>
 */
final class Resume {
	enum Action {
		/** Append the body to the partial file. */
		APPEND,
		/** Discard the partial file; this response's body is the whole object, from byte 0. */
		RESTART_WITH_BODY,
		/** Discard the partial file and request the whole object again. */
		RESTART_NEW_REQUEST,
		/** Not a usable answer: fail, keeping the partial file. */
		ERROR
	}

	static final class Decision {
		final Action action;
		final String reason;

		Decision(Action action, String reason) {
			this.action = action;
			this.reason = reason;
		}
	}

	private Resume() {
	}

	/**
	 * @param offset        bytes already on disk (the range asked for starts here)
	 * @param total         the object's size from the manifest
	 * @param code          the HTTP status
	 * @param contentRange  the Content-Range header, or null
	 * @param stored        the validator saved with the partial file
	 * @param received      the validator in this response, or null
	 */
	static Decision decide(long offset, long total, int code, String contentRange, String stored, String received) {
		if (code == 200) {
			return new Decision(Action.RESTART_WITH_BODY, "the server sent the whole object (200), so it ignored the range or the object changed");
		}
		if (code == 416) {
			return new Decision(Action.RESTART_NEW_REQUEST, "the server says the range isn't satisfiable (416)");
		}
		if (code != 206) {
			return new Decision(Action.ERROR, "HTTP " + code);
		}
		long[] cr = parseContentRange(contentRange);
		if (cr == null || cr[0] != offset || (cr[2] >= 0 && cr[2] != total)) {
			return new Decision(Action.RESTART_NEW_REQUEST, "Content-Range \"" + contentRange + "\" doesn't start at byte " + offset + " of " + total);
		}
		if (stored != null && received != null && !stored.equals(received)) {
			return new Decision(Action.RESTART_NEW_REQUEST, "the validator changed from " + stored + " to " + received);
		}
		return new Decision(Action.APPEND, "206 from byte " + offset);
	}

	/** @return {first, last, total} (total -1 if "*"), or null if malformed. */
	static long[] parseContentRange(String s) {
		if (s == null || !s.startsWith("bytes ")) {
			return null;
		}
		try {
			String rest = s.substring(6).trim();
			int dash = rest.indexOf('-');
			int slash = rest.indexOf('/');
			if (dash < 0 || slash < dash) {
				return null;
			}
			long first = Long.parseLong(rest.substring(0, dash).trim());
			long last = Long.parseLong(rest.substring(dash + 1, slash).trim());
			String t = rest.substring(slash + 1).trim();
			long total = "*".equals(t) ? -1 : Long.parseLong(t);
			return new long[] { first, last, total };
		} catch (NumberFormatException e) {
			return null;
		}
	}

	/**
	 * The validator to send in If-Range: a strong ETag, else Last-Modified.
	 * A weak ETag ("W/...") isn't allowed in If-Range. Null if neither.
	 */
	static String validator(String etag, String lastModified) {
		if (etag != null && !etag.isEmpty() && !etag.startsWith("W/")) {
			return etag;
		}
		if (lastModified != null && !lastModified.isEmpty()) {
			return lastModified;
		}
		return null;
	}
}
