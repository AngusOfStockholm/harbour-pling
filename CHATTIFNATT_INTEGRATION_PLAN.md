# Pling and Chattifnatt

Planning draft · 27 December 2026 · No implementation or device testing yet

## What should happen on the Jolla

1. **Start signed in.** After one successful setup, Pling signs in to Chattifnatt automatically on launch, checks immediately and resumes ten-second polling. Preserve manual checks, start and stop, quiet first sync, catch-up, native notifications and independent D2D controls.
2. **Give the screen to the conversation.** After setup, opening Pling normally shows Chattifnatt. There is no address bar, tab strip or permanent Pling header. Use the existing chat picker and composer. Swipe to Pling’s settings and back without reloading the chat.
3. **Open what the alert describes.** Tapping a banner or an individual entry in Events opens the original conversation, brings the exact message into view and briefly highlights it. This works from another chat, from the cover and after closing Pling. A new message alone never switches conversations.

**Example.** A friend posts photo 481 in the walking group. You send 482 in another chat before Pling checks. The notification says who posted the photo and where. Its destination is always 481, even if you open it tomorrow after another 60 posts.

**Proposed batch behaviour.** One entry per affected chat per check, with the count and newest incoming preview for that chat. Request one sound for the batch, respecting the phone’s sound profile. Keep each published target fixed. A system group header has no unique message, so it may bring Pling forward without choosing one.

## What needs to change

| What the current code does | Why it matters |
|---|---|
| `src/chatchecker.cpp` restores the password from ordinary settings, creates an empty cookie jar and starts signed out. `src/pollingcoordinator.cpp` starts the timer after login. | Launching the current app leaves chat polling waiting for sign-in. |
| `app/db.py` selects the highest ID and newest incoming preview separately. `app/main.py` sends the preview without its ID or source chat. | The highest ID in the example is 482. No client can reliably infer 481 from the sender or photo label. |
| `src/chatchecker.cpp` saves progress before publishing. `src/pollingcoordinator.cpp` forwards empty chat event and destination fields. | A failed notification can be skipped, and a successful one still has no destination. |
| `qml/pages/FirstPage.qml` handles clicks through a live page object and opens HTTPS links externally. | Moving settings off screen must preserve notification handling. Taps need to work after process exit too. |
| `app/templates/thread.html` plays a web sound and normally scrolls to the bottom. | The embedded page can ping twice or scroll away from the message just opened. |

## How the pieces fit

| Component | Responsibility |
|---|---|
| Chattifnatt on Relay | Decide which messages qualify, verify access on every open, render the conversation around the target and own read state. |
| Pling | Poll Relay, publish the native alert, remember its destination and bring the right page forward. Keep handling D2D separately. |
| Embedded Chattifnatt | Keep the existing web UI, live updates, unread indicators, replies, likes, photos and events. Leave the audible alert to Pling. |

### Automatic sign-in

Situations already launches Pling at boot. Leave that arrangement alone. Use the same sign-in path whenever Pling starts, including a launch from a notification. Opening the viewer is never a prerequisite for polling.

1. On first setup, sign in once. Bind the saved sign-in to the confirmed HTTPS server and account. Use [Sailfish Secrets](https://sailfishos.org/develop/docs/sailfish-secrets/) for the credential. For existing installs, verify protected storage works before removing the old password from ordinary settings. Never send saved credentials to a newly edited server.
2. On launch, wait for the account credential and connectivity. If the device is locked, retry after unlock. Authenticate once, confirm the account, check immediately from the saved position and start one timer. Keep the viewer idle until needed so background sign-in cannot mark messages read.
3. If connectivity fails, retry with increasing delays without losing the saved position or a pending tap. If an expired session needs renewal, try once. Rejected credentials should show “Sign in required” and stop automatic attempts. Explicit logout clears remembered sign-in for both chat clients and stays effective across launches.
4. Opening the viewer should require no second password entry. Reuse its valid matching session. If the native and WebView sessions are separate, plan a Relay-assisted sign-in that binds the viewer to the authenticated account. Keep [session credentials](https://cheatsheetseries.owasp.org/cheatsheets/Session_Management_Cheat_Sheet.html) out of URLs, page scripts, logs and notification actions. Verify the account before displaying a pending message.

Automatic sign-in applies to Chattifnatt. Keep the D2D bearer token in memory as before.

### One address for a message

Use the proposed same-origin path `/messages/{id}`. Message IDs are already unique across chats. Relay derives the original chat from the row, including messages seen through `masterchatt`. A message link never sets a reply target. A deleted, missing or inaccessible message gives a neutral “Message unavailable” result without falling back to another chat.

Render a bounded slice of history containing the target, even outside the newest 40 messages. Offer older history and a way to reach newer messages or jump to the latest. Position the matching bubble between the sticky header and composer. Explicit focus wins over automatic scrolling, event agenda positioning, saved offsets, late image layout and page refresh. Stop repositioning when the user starts scrolling.

Fetching a notification or opening a hidden page must leave read state alone. Once the target is visible, advance only that chat’s read marker, at most through the target and never backwards. Preserve later unread posts, unrelated likes and the daily agenda. Avoid loading the default `masterchatt` page on the way to a message because it can mark several conversations read.

### One notification owner

Extend the authenticated cross-chat `/poll` response for Pling while keeping existing web clients compatible. The global `latest_message_id` is a retrieval cursor. Each alert needs its own original chat, display title, message ID, sender, plain-text preview or photo label, and count. Select these together within the same poll boundary. Ignore the user's own messages, deleted posts and calendar date headings. Include ordinary event discussion.

Keep the cursor specific to the configured server and account. Record a quiet first sync even when the inbox is empty. Preserve an existing matching cursor on upgrade. Save each notification’s target before publication. Confirm publication before advancing past the batch, and skip already confirmed entries on retry. A failed chat alert must leave D2D independent.

Append a Pling identifier to the [WebView user agent](https://sailfishos.org/develop/docs/sailfish-components-webview/qml-sailfishos-webview-webview.html/) so the presentation choice survives chat switches and redirects. It grants no permissions. In that mode, suppress the web sound, browser notification prompt and push registration. Keep web polling for on-screen updates while visible. Ordinary browsers retain their behaviour. An existing subscription in a separate browser needs its own duplicate-alert check.

### One route into Pling

Give each chat notification a [Nemo default remote action](https://sailfishos.org/develop/docs/nemo-qml-plugin-notifications/qml-nemo-notifications-notification.html/). Use [Sailjail D-Bus activation](https://docs.sailfishos.org/Reference/Core_Areas_and_APIs/Apps_and_MW/Lipstick/Launchers/) to reach one app instance. The action passes a local lookup key. Pling checks the stored server and account, then constructs the message address on the configured HTTPS origin. Do not accept arbitrary URLs or pass credentials through notification actions.

Keep a pending tap until the viewer is ready. If offline, show Retry. If signed out, return directly to the target after sign-in. If the account changes, stop and explain. If a draft, photo or event edit would be lost, offer to stay or discard before navigating. A repeated tap must not open another viewer. A later deliberate tap supersedes an earlier unfinished navigation.

Keep external links in the system browser.

## Development and test sequence

Drew builds and deploys each Jolla version through Qt Creator and reports what happens on the phone. Before each edit, identify the affected files and the expected visible change. Record the tested revision and result here. No SDK, kit or IDE changes are planned.

### 0 · Preserve the starting point

The local Pling checkout includes changes beyond commit `4c6ecf6`. Preserve the working source, including the untracked D2D and coordinator files. Exclude personal IDE settings. Use Chattifnatt baseline `97dd333` for development and preserve Relay’s private settings.

- [ ] Confirm a known working Pling revision and a rollback point before editing.

### 1 · Jolla build A — automatic sign-in, viewer and settings

Start sign-in once from `src/harbour-pling.cpp` after the notification handlers are ready. Keep credential retrieval, login and renewal in `src/chatchecker.cpp`. Use `src/pollingcoordinator.cpp` for scheduling. Keep login separate from the legacy single-chat field since the poll covers all chats.

Add a [WebViewPage with a WebView](https://sailfishos.org/develop/docs/sailfish-components-webview/) under `qml/pages/`. Put notification publication in `qml/harbour-pling.qml` so alerts work even before settings have been visited. Keep `qml/pages/FirstPage.qml` as [attached settings](https://sailfishos.org/develop/docs/silica/qml-sailfishsilica-sailfish-silica-pagestack.html/).

List new files in `harbour-pling.pro`, declare dependencies in `rpm/harbour-pling.spec` and add the [WebView permission](https://github.com/sailfishos/sailjail-permissions) in `harbour-pling.desktop`. Verify version-specific packaging and photo picker access on the Jolla.

- [ ] After initial setup, close and relaunch Pling. Verify a new message produces a ping without choosing Login or opening the viewer. Repeat with connectivity delayed. Do not change Situations.
- [ ] Confirm a rejected sign-in stops retrying and deliberate logout survives a relaunch. Check whether the viewer retains its own session on this Jolla.
- [ ] Switch chats, type with the keyboard visible and send a test photo. Check portrait and landscape.
- [ ] Swipe to settings and back with a draft. Verify manual checks, start, stop, test notification and D2D. Keep this build’s test scope to viewer and existing Pling behaviour.

### 2 · Jolla build B — notification activation

Register the activation handler in `src/harbour-pling.cpp` before the viewer loads. Configure the launcher in `harbour-pling.desktop`. Keep the existing app identity during the trial. Use two labelled local test destinations to isolate Sailfish behaviour from server changes.

- [ ] Publish A, then B. Open A first while Pling is running, covered and closed, using fresh entries for each trial. Test the banner and Events separately.
- [ ] Verify the right ID arrives once, only one window opens, and dismissing a notification never opens a conversation.

### 3 · Chattifnatt — message links and embedded mode

Extend `app/db.py` at `get_latest_message_state_for_user` and the history queries. In `app/main.py`, coordinate `poll_chat`, the new message route, `login_submit` and `home`. Use a validated message ID for the login return. Reuse `app/templates/message_batch.html` markup and coordinate focus with `app/templates/thread.html` and `app/templates/_event_calendar.js`.

If build A confirms separate sessions, coordinate viewer sign-in through `app/auth.py` and `app/main.py`. Test expired and mismatched accounts without changing ordinary browser login.

- [ ] With synthetic data, check the photo example, two chats, more than 40 later posts, an event discussion, expired login, lost membership, deletion and ordinary browser behaviour.
- [ ] Verify independent read markers before and after each tap. Check compatibility with the earlier Pling before releasing the server changes.

### 4 · Jolla build C — real notifications

Carry the target through `src/chatchecker.cpp` at `handlePollReply` and `src/pollingcoordinator.cpp` at notification forwarding and publication callbacks. Update their headers. Use the tested activation route for every chat tap. With an older server, retain the previous alert behaviour and report that exact links are unavailable. Never guess a target.

- [ ] Repeat the A/B test with real messages. Confirm the preview, conversation, highlighted bubble and reply destination agree.
- [ ] With Pling closed and remembered sign-in valid, tap a notification. Confirm it opens directly on the message without a password prompt, an intermediate chat or a second polling timer.
- [ ] Check an empty first sync, an own message, a burst across chats, a failed publication and retry. Listen for duplicates and verify D2D still opens its existing destination.
- [ ] Tap while offline, signed out and drafting. Verify Retry, direct return after login, and the choice to keep the draft. Check that viewing an old post leaves newer messages unread.

**Scope boundary.** Opening an existing notification after Pling exits is included. Receiving new alerts while the process is stopped would require separate delivery work. Keep the existing polling model for this release. No change to other devices’ browser push delivery or to D2D navigation is planned.
