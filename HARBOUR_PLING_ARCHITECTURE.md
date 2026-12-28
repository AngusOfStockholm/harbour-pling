# harbour-pling architecture

## Purpose

harbour-pling presents Chattifnatt in a Sailfish WebView and posts native notifications for chat and D2D activity on Relay. Relay owns conversation state. The notification sources use authenticated APIs and never scrape rendered pages.

## Current structure

- `src/harbour-pling.cpp` registers notification activation before loading QML. Normal launch and a valid cold notification launch start the same window and polling coordinator once. Situations handles phone startup.
- `src/notificationactivation.cpp` owns the session bus receiver, persisted message destinations and local A/B trial destinations. `qml/pages/NotificationTestResult.qml` shows a test result in either chat or settings without replacing the existing WebView.
- `src/chatchecker.cpp` owns the native session, authentication, retries, interpretation of chat responses and a poll position for each HTTPS server and username pair.
- `src/chatcredentials.cpp` writes an owner-only device-lock secret containing the server, account and password. It reads the new entry back before telling the caller to replace an older one. The saved password is never exposed to QML.
- `src/d2dsource.cpp` owns D2D configuration, bearer authentication, feed parsing, page handling and its independent opaque cursor.
- `src/pollingcoordinator.cpp` owns the single repeating poll timer and forwards notifications from both sources. A retry delay for chat leaves D2D running.
- `qml/harbour-pling.qml` owns the notification objects. The attached settings page does not have to be open to publish an alert.
- `qml/pages/ChatPage.qml` creates the WebView when signed in and active. Normal trips to `qml/pages/FirstPage.qml` for settings or to the cover preserve the viewer. Reloading can discard a draft and has an undo interval.
- `harbour-pling.pro` lists the sources and QML pages. `rpm/harbour-pling.spec` lists build and runtime dependencies. `harbour-pling.desktop` retains the existing application identity and requests Internet, WebView, Secrets and Pictures access.

## Sign-in and polling in build A

1. The `ChatChecker` group of `QSettings("harbour-pling", "harbour-pling")` stores the confirmed server and username, a Sailfish Secrets identifier, the automatic sign-in preference, a WebView resume marker and poll positions. The previous positive `lastSeenId` carries over for the existing account.
2. The old application saved edits to the server immediately. Automatic migration of its ordinary password setting is limited to the original HTTPS server. A custom server needs manual confirmation with a fresh password. After successful authentication and verified secret storage, Pling removes the old password setting. A failed transfer leaves it in place with a warning. A new password is never saved in ordinary settings.
3. `POST {baseUrl}/login` sends form-encoded credentials. Pling checks the 303 redirect destination and the authentication and username cookies in its memory-only cookie jar. It does not follow the redirect to the conversation.
4. Pling calls `GET {baseUrl}/poll?after_id={lastSeenId}` immediately and normally every ten seconds. Temporary errors back off to five minutes. A rejected poll allows one renewal with a remembered credential. Rejected sign-in disables automatic attempts until the user signs in again.
5. The first successful result for a new account establishes a quiet baseline, even if `latest_message_id` is zero. A later higher ID advances the position. Pling requests an alert only if `has_unseen_from_others` is true. The server supplies the sender and preview.
6. Signing out clears the credential reference, requests deletion of the secret, disables automatic sign-in, closes the viewer and clears its resume marker. A late native reply cannot restore the session. Positions remain available for catch-up. Signing out of chat leaves separately configured D2D polling alone.

## Notification delivery

```text
Relay JSON response
  -> source parses and applies source policy
  -> PollingCoordinator normalizes the request
  -> qml/harbour-pling.qml Connections handler
  -> Nemo Notification.publish()
  -> publication result returned to PollingCoordinator
```

## Cover and activation trial in build B

`qml/cover/CoverPage.qml` uses the latest successful cross-chat poll in this session. `src/chatchecker.cpp` counts conversations using each chat's `has_unread` flag, excluding the aggregate `masterchatt`. Missing or malformed read flags leave the count unknown. **Received** records when Pling detected a new incoming message after initial sync. **Checked** records the successful poll. The cover has no separate timer or network requests and retains no sender or message data. Signing out clears the summary.

`harbour-pling.desktop` uses [Sailjail activation](https://docs.sailfishos.org/Reference/Core_Areas_and_APIs/Apps_and_MW/Lipstick/Launchers/) with the existing `org.myorg.pling` identity. Only the two test buttons attach [Nemo remote actions](https://sailfishos.org/develop/docs/nemo-qml-plugin-notifications/qml-nemo-notifications-notification.html/). Each individual entry calls `OpenNotification` with a random one-use key. A group can call `Activate` without choosing a destination. A cold D-Bus launch waits for a valid call before showing the window. An ordinary launch can still check chats if registration fails, with the trial unavailable in settings.

The `NotificationTests` settings group holds up to 16 pending keys for each label, so dismissals cannot grow storage indefinitely. Failed publication removes the key. An accepted key is removed before display. The four-character code is for visual comparison only. The count resets when the process restarts. These trial records contain no conversation, URL or account data.

## Real chat taps in build C

`src/chatchecker.cpp` opts into `/poll?after_id=…&pling=1`. An older server still supplies a conventional ping and settings report that message links need a newer server. With a matching server, Pling validates the account, message IDs, chat slugs and recipient labels before requesting alerts. Each affected chat gets one alert for its newest incoming message. Only the first published entry requests sound. D2D keeps its separate callback and external HTTPS destination.

The chat cursor advances after successful publication. Pling records the upper boundary of a batch and confirmed message IDs per account. A retry supplies `through_id` so later messages wait for the next poll. The confirmation relies on the synchronous publication result from Nemo. A process exit between publication and recording the result could replay that alert.

The existing D-Bus action carries only a local key. Before publishing, Pling stores the destination in the `ChatNotifications` settings group. It records an account and server fingerprint, the numeric message ID and a public recipient label. It keeps at most 1,024 entries, preserving a pending tap. A selected key stays pending across sign-in, offline retry and process restart until completed, declined or superseded. Only the configured HTTPS server can receive the constructed address.

`qml/pages/ChatPage.qml` reuses the loaded viewer and requests only a yes/no answer about unsent work. If the page cannot confirm it is safe to leave, the user decides whether to discard the current work. A cold tap opens the message or its login form before any default chat. Chattifnatt checks the viewer's account and membership, positions the post and acknowledges it only once visible. The matching embedded page leaves sound and notification registration to Pling. Ordinary browsers retain their own web behaviour.

## Chat recovery in 0.1-5

`src/chatchecker.cpp` uses [Linux boot time](https://www.man7.org/linux/man-pages/man3/clock_gettime.3.html) to count time spent asleep toward retry delays and the 30-second request timeout. The next check can abort an overdue network request. A pending Sailfish Secrets operation has no network timeout. After a transport error Pling retries with a fresh network manager and keeps the signed-in session cookies in memory. Delays increase from 10 to 20, 40 and 60 seconds. Server, validation, Secrets and notification errors keep their five-minute maximum.

`src/pollingcoordinator.cpp` listens for application activation, return of connectivity and changes while already online. These events can shorten a network retry. Automatic checks use the same busy guard and allow nine seconds between request starts to accommodate the normal ten-second timer's jitter. **Check now** still permits an immediate manual check when idle.

While a chat retry is pending, the coordinator also requests a [Sailfish background wake](https://github.com/sailfishos/nemo-keepalive) through `BackgroundActivity`. The usual window is 60–90 seconds. Longer retry delays move the window later. The wake releases on completion or after a 12-second budget. Success, pause and sign-out cancel the scheduled wake. Healthy polling and D2D have no additional wake schedule. Extended outages can cost battery power. The OS can delay wake-ups.

`qml/pages/FirstPage.qml` shows the last failed check under **Notifications**. The account's settings retain one local timestamp and a short error category or numeric code across successful checks and restarts. Explicit sign-out clears it. The diagnostic excludes message content, request URLs, network addresses and raw error strings.

## Current limitations

- The OS can suspend polling. A closed process cannot receive fresh alerts. Catch-up starts when Pling is running and authenticated again.
- The native session and WebView use separate cookie stores. The viewer can ask for its own login. Use the same username. The resume marker records a visit to the conversation, and cannot prove which account signed in. Clearing the marker forces the web login form next time. Native sign-out does not erase the engine's cookie database. Use Chattifnatt's Logout to clear its server cookies. A return to the web login page after viewing a conversation also signs Pling out, including when a web session expires.
- The previous server can still play a web sound in addition to the native ping. Exact links and embedded sound suppression require the matching Chattifnatt changes. A different browser with its own push subscription remains independent.
- The D2D bearer token is held only in memory and must be re-entered after process restart.
- On the Jolla, real Events entries opened the same chat and switched chats. Two messages in one chat received in separate checks produced two audible alerts and one unread chat on the cover. Each entry highlighted its own post. **Stay here** preserved an unsent draft. Cold starts have been verified with the A/B test entries. Real alerts after process exit and multiple conversations in one polling interval still need a device check.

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
