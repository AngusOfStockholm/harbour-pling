# harbour-pling architecture

## Purpose

harbour-pling is a native Sailfish OS notifier for meaningful activity from services on Relay. Relay and each service's database are authoritative. The app consumes authenticated machine APIs; it must not scrape rendered pages or reconstruct server-side conversation state.

## Current structure

- `src/harbour-pling.cpp` creates the Sailfish application and exposes the chat source, D2D source, and polling coordinator to QML.
- `ChatChecker` owns the existing chat settings, cookie authentication, polling request/response interpretation, and chat cursor.
- `D2DSource` owns D2D configuration, bearer-authenticated feed parsing, page handling, and its independent opaque cursor.
- `PollingCoordinator` owns the single foreground timer and forwards normalized notification requests from both sources.
- `qml/pages/FirstPage.qml` provides configuration/status UI and centrally creates `Nemo.Notifications` notification objects.
- `QSettings("harbour-pling", "harbour-pling")`, group `ChatChecker`, stores configuration and the chat `lastSeenId` cursor.

The present Relay flow is:

1. `POST {baseUrl}/login` sends URL-encoded `user` and `password`.
2. A `303` response is treated as success; a memory-only `QNetworkCookieJar` supplies the session cookie to later requests.
3. A foreground `QTimer` normally calls `GET {baseUrl}/poll?after_id={lastSeenId}` every ten seconds while logged in.
4. The response supplies `latest_message_id`, `has_unseen_from_others`, and optional sender/preview fields.
5. A higher message ID advances the persisted cursor. The first nonzero result establishes a baseline without notifying. Later activity notifies only when Relay reports unseen messages from others.

The notification path is:

```text
Relay JSON response
  -> source parses and applies source policy
  -> PollingCoordinator normalizes the request
  -> FirstPage.qml Connections handler
  -> Nemo Notification.publish()
```

## Current limitations

- Polling is application-process/foreground polling, not a persistent background service. Catch-up starts when the app is running and authenticated again.
- The cookie session and logged-in state do not survive process restart.
- The current working tree persists the password through ordinary `QSettings`; this is configuration storage, not secure secret storage.
- The `chat` setting still gates some operations, but the current `/poll` request does not send it.
- The chat cursor remains an integer associated with the existing chat settings. Changing the chat endpoint/chat does not reset or migrate it.
- The cursor is advanced before notification publication, favoring duplicate suppression but leaving a small notification-loss window on a crash.
- The D2D bearer token is deliberately held in memory only because the project has no established secure-secret dependency. It must be re-entered after process restart.
- Notification tap callbacks depend on the harbour-pling process still running; durable D-Bus activation is not implemented.

## Direction for multiple sources

The app uses one polling coordinator with explicit chat and D2D source components. Each source owns its endpoint contract, response interpretation, authentication needs, and independently persisted cursor. Both emit a small normalized notification request containing source, stable event ID, title, body, and an optional target.

Keep the abstraction modest: two sources do not justify a plugin framework. The coordinator owns scheduling and prevents overlapping poll cycles; QML remains the single native-notification presentation boundary. A failure or reset in one source must not disturb the other source's cursor.

D2D-specific database structure must remain behind Relay's API. A notification target may include a canonical HTTPS URL so tapping a D2D notification can open the relevant D2D conversation in the browser. URLs must not contain credentials or one-time secrets.

## D2D notification feed

Relay should expose a small authenticated, read-only D2D notification feed. Conceptually it accepts an opaque `after` cursor and bounded page size, then returns notification-worthy events in ascending cursor order together with `next_cursor` and `has_more`.

Each event should have a stable immutable event ID, an opaque ordered cursor, a versioned type such as `impression.created`, timestamp, listener display metadata, optional plain-text preview, conversation/release identifiers, and an optional canonical HTTPS target URL. Ordinary listening and KEEP activity do not belong in this feed.

Retrieval is non-destructive and repeatable. Empty results are successful responses. Events must remain available long enough for normal offline catch-up; for this private system, indefinite retention is preferred. If a cursor ever expires, Relay must report that explicitly rather than silently skipping activity. Unknown event types may be skipped by the client while still advancing the feed cursor.

The locally persisted retrieval cursor means only that harbour-pling handled a feed position. It is **not** conversation read state, does not acknowledge that a person saw a notification, and must not mutate D2D messages. Any future read-state operation is separate and user-driven.

Being offline for hours or longer is normal. On reconnection or relaunch, each source resumes strictly after its own saved cursor and pages forward until caught up without destructive server acknowledgement.

## Sailfish development rule

Codex may inspect and edit source and documentation files, but must **not** build, deploy, run qmake or cmake, generate RPMs, modify Sailfish SDK configuration, alter Qt Creator kits, or otherwise operate the Sailfish OS build environment.

All Sailfish builds and deployments are performed manually by the project owner through Qt Creator. This restriction exists because command-line and automated build attempts have previously disrupted the project and its build environment.
