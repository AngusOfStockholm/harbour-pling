# Pling and Chattifnatt

28 December 2026 · Build C on the Jolla · Polling recovery prepared in 0.1-5 source

## What should happen on the Jolla

1. **Start signed in.** After one successful setup, Pling signs in to Chattifnatt automatically on launch, checks immediately and resumes ten-second polling. Preserve manual checks, start and stop, quiet first sync, catch-up, native notifications and independent D2D controls.
2. **Give the screen to the conversation.** After setup, opening Pling normally shows Chattifnatt. There is no address bar, tab strip or permanent Pling header. Use the existing chat picker and composer. Swipe to Pling’s settings and back without reloading the chat.
3. **Open what the alert describes.** Tapping a banner or an individual entry in Events opens the original conversation, brings the exact message into view and briefly highlights it. This works from another chat, from the cover and after closing Pling. A new message alone never switches conversations.
4. **Make the cover useful.** Show how many chats have unread messages, the last successful check and the last incoming message detected by Pling. Keep names and message contents off the cover. Show when checks are paused or retrying and when sign-in is needed.

**Keep ordinary Chattifnatt working.** Browser users must retain the existing sign-in, chat navigation, notifications, sounds, read behaviour and message features. Keep the Pling viewer changes opt-in and test both modes before any Relay rollout.

**Example.** A friend posts photo 481 in the walking group. You send 482 in another chat before Pling checks. The notification says who posted the photo and where. Its destination is always 481, even if you open it tomorrow after another 60 posts.

**Proposed batch behaviour.** One entry per affected chat per check, with the count and newest incoming preview for that chat. Request one sound for the batch, respecting the phone’s sound profile. Keep each published target fixed. A system group header has no unique message, so it may bring Pling forward without choosing one.

## What needs to change

| Starting point before build A | Why it matters |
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

- [x] Preserved the pre-edit Pling source on local branch `baseline/pling-2026-12-27` at `c8eeaa3`. The snapshot includes the D2D and coordinator files and omits personal Qt Creator settings. It matches the source before editing. Its behaviour on the Jolla has not been reverified.

### 1 · Jolla build A — automatic sign-in, viewer and settings

Start sign-in once from `src/harbour-pling.cpp` after the notification handlers are ready. Keep credential retrieval, login and renewal in `src/chatchecker.cpp`. Use `src/pollingcoordinator.cpp` for scheduling. Keep login separate from the legacy single-chat field since the poll covers all chats.

Add a [WebViewPage with a WebView](https://sailfishos.org/develop/docs/sailfish-components-webview/) under `qml/pages/`. Put notification publication in `qml/harbour-pling.qml` so alerts work even before settings have been visited. Keep `qml/pages/FirstPage.qml` as [attached settings](https://sailfishos.org/develop/docs/silica/qml-sailfishsilica-sailfish-silica-pagestack.html/).

List new files in `harbour-pling.pro`, declare dependencies in `rpm/harbour-pling.spec` and add the [WebView permission](https://github.com/sailfishos/sailjail-permissions) in `harbour-pling.desktop`. Verify version-specific packaging and photo picker access on the Jolla.

**First Jolla run** · RPM version `0.1-2` · Sailfish OS 5.2.0.23

Drew built and deployed the local build A changes with the 5.1.0.11 aarch64 kit. Pling reached the viewer, which requires native sign-in. The phone rejected the D2D field's `onEditingFinished` handler in `qml/pages/FirstPage.qml` and both calls to `load(url)` in `qml/pages/ChatPage.qml`. The chat timed out and settings could not open.

**Jolla retest with the two QML changes** · Same RPM version

The revised settings page saves the D2D address on focus loss. The viewer now assigns `WebView.url` on first open and on an explicit retry. The original QML errors were absent from the new launch log.

- The viewer displayed a separate Chattifnatt login form. After the password prompt was dismissed, the conversation appeared briefly. Qt Creator reported a process crash at 16:53:17. The cause is still open. The earlier exit at 16:48:18 belonged to the previous run.
- On the next ordinary Run, Pling opened the conversation immediately without asking for credentials. The cover showed **Checking chats**. That confirms the native signed-in flag and active timer.
- Pling settings confirmed that Sailfish Secrets stored the sign-in. The last notification matched the test message in Events.
- After a normal close, the first launch from the Jolla app drawer showed the expected Sailjail permission prompts. Chat then opened without a password prompt. Keep sandboxing enabled for ordinary and notification launches.

**Test instructions**

- Reload the project file from disk if Qt Creator prompts. The project already lists `src/pollingcoordinator.cpp` and `src/pollingcoordinator.h`. Look for `src/chatcredentials.cpp`, `src/chatcredentials.h` and `qml/pages/ChatPage.qml` as well. A Git badge and project membership are separate.
- On the original server the old saved sign-in can migrate automatically. On a custom server, open **Pling settings** and sign in once. Check for **Sign-in saved in Sailfish Secrets**. If the warning says the old setting was retained, report that text without sharing any credentials.
- Use **Open chat** or swipe right from settings. If the viewer asks, sign in with the same account. Swipe left from chat to return to settings. The pull-down menu contains the polling controls, test notification and chat reload.
- Try reopening the app before testing logout. Record whether native polling resumes and whether the viewer asks again. The native session and viewer session are separate in this build. Use Chattifnatt's **Logout** to clear its web cookies. Native sign-out closes the viewer and forces a login form next time.
- Keep an ear out for a second sound from the web page. Relay has not been changed. Exact message taps are reserved for the next stages.

- [x] A test message sent from a different account produced a sound and a banner on the Jolla.
- [x] Events showed one Pling notification with the correct sender and message preview.
- [x] Unsent text survived a swipe from chat to Pling settings and back.
- [x] Pling settings showed **Sign-in saved in Sailfish Secrets**.
- [x] **Last notification** matched the test message in Events.
- [x] After closing Pling without signing out, opening it from the Jolla launcher went straight to chat without another password request.
- [ ] After relaunch, leave Pling on its cover and check that another incoming message produces a ping without restarting polling.
- [ ] Test automatic sign-in with delayed connectivity. Leave Situations unchanged.
- [ ] Confirm a rejected sign-in stops retrying and deliberate logout survives a relaunch. Check whether the viewer retains its own session on this Jolla.
- [ ] Switch chats, type with the keyboard visible and send a test photo. Check portrait and landscape.
- [ ] Verify manual checks, start, stop, test notification and D2D. Keep this build’s test scope to viewer and existing Pling behaviour.

### 2 · Jolla build B — cover and notification activation

Build A is saved locally at `checkpoint/pling-viewer-a` (`b21d76f`). Build B is RPM `0.1-3`. Its new actions apply only to **Send A** and **Send B**. Real chat alerts still use the existing sender and preview. No server update is required.

The launcher and notification startup use the existing Sailjail identity and permissions. In Qt Creator, reload `harbour-pling.pro` if asked, run qmake once and use the working Debug configuration and ordinary Run. Close the app and reopen it from the Jolla launcher for the device trial.

1. Swipe left to **Pling settings**. Under **Notifications**, press **Send A**, then **Send B**. Let both banners pass. These are local notifications and do not send anything to a chat.
2. Minimise Pling. Open the individual **Pling test A** entry in Events. Compare its four-character code with the result in Pling. Expect **A** and one test tap. Use **Back to Pling**, then open B. Its own code should appear and the count should increase by one.
3. Use a fresh pair, close Pling completely without signing out, then open A from Events. A should appear before any conversation, with a fresh count of one. B should still work. Check the draft separately while Pling is running.
4. Tap a fresh banner while Pling is running. Dismiss another without tapping it. A group header may bring the app forward without selecting an entry.

- [x] Drew confirmed that the first **A** notification opened its test destination on the Jolla with build B (`0.1-3`).
- [x] Drew confirmed that the existing **B** notification also opened its test destination after A.
- [x] Drew confirmed both A and B could launch Pling from closed. This covers alerts already published to Events. Pling still needs to be running to discover new messages.
- [ ] Test a fresh banner separately while Pling is running.
- [ ] Verify the right ID arrives once, only one window opens, and dismissing a notification never opens a conversation.
- [ ] With an unsent draft, open a test entry, return to Pling and verify the draft and attached settings still work.
- [ ] While covered, receive two real messages in one previously read chat. Expect one unread chat. Read it and check the next successful poll. A test alert must leave the count and **Received** time alone.
- [ ] Check the cover's **Checked** time, pause and restart polling, and check retry behaviour after a connection loss. No sender, preview or account details should appear on the cover.

### 3 · Chattifnatt — message links and embedded mode

The local Chattifnatt checkpoint `checkpoint/pling-message-links` (`ba79965`) starts at `97dd333`. The seven-file runtime patch `pling-chattifnatt-0.1-4.patch` was applied to Relay's own source on 27 December at 23:11 CET. The original source and rollback files are private on Relay. The local Chattifnatt README describes preflight and rollback.

The opt-in poll selects one incoming message per chat. Fetching `/messages/{id}` checks membership and does not change read state. A separate request confirms the visible post. The native and web sessions remain separate. A missing or mismatched web session uses a message-specific login return and may still need a password.

- [x] Local checks passed with temporary databases and mocked push. The 82 Python tests include 12 new Pling cases. The JavaScript checks cover ordinary polling, masterchatt, attention, likes, events, message placement, hidden pages, draft checks and sound suppression.
- [x] Sixteen ordinary responses matched the baseline for status, redirects, cache headers and non-script content. A trial patch application preserved synthetic differences in private settings. Reversal restored a clean baseline.
- [x] A staged copy on Relay passed login, ordinary polling, embedded and browser rendering, the incoming post followed by an own post in another chat, and read acknowledgement with synthetic data. Reversing the patch reproduced the original site files byte for byte.
- [x] The live service retained the same ordinary login form. Public HTTPS checks confirmed sign-in protection, the message-specific login return and invalid target handling. Successful ordinary and Pling polls resumed. No live chat messages were sent during deployment.
- [x] In an isolated test with two alerts for one conversation, the poll reported one unread chat after both arrivals, one after opening the older post and zero after opening the newer one. Opening them in reverse order kept the count at zero after both taps. Neither order produced duplicate alerts.

- [ ] Compare an ordinary browser against the pre-change baseline with synthetic data. Check login and logout, chat switching and `masterchatt`, history, scrolling, replies, likes, photos, calendar discussions and read markers.
- [ ] Check browser sound, notification prompts, push registration and delivery with Pling running and closed. Scope any suppression to the embedded viewer. Verify the default poll response still works with an already open browser tab and the previous Pling.
- [ ] With synthetic data, check the photo example, two chats, more than 40 later posts, an event discussion, expired login, lost membership, deletion and ordinary browser behaviour.
- [ ] Verify independent read markers before and after each tap. Check compatibility with the earlier Pling before releasing the server changes.

### 4 · Jolla build C — real notifications

Build B is saved locally at `checkpoint/pling-activation-b` (`21af92a`). Build C is saved at `checkpoint/pling-message-links-c` (`153b0a9`). The project file, dependencies, launcher and sandbox permissions are unchanged from B.

- [x] Drew built and deployed Pling `0.1-4` to the Jolla on 27 December.
- [x] Pling opened signed in. After a successful check against the previous server, Notifications showed **Message links need a newer chat server**.
- [x] With Pling on its cover, Drew saw **1 unread chat** after the test message.
- [x] Drew confirmed the ping, banner and Events entry for the Build C test message on the previous server.
- [x] Tapping those real entries in Events did nothing. The previous server supplied only a preview and sender for the incoming post. Pling had no message destination to attach. A/B notifications supply their own destinations.
- [x] After the Relay update, Drew confirmed **Message links supported** on the Jolla using the same installed build C.
- [x] The first fresh Events notification opened the intended test message after Drew accepted a warning about unsent work. Relay recorded one successful message view followed by a successful read acknowledgement for the same post.
- [x] Two more Events entries opened directly without the warning. One was for the conversation already open and the other switched to a different conversation. Relay matched all three linked views to successful read acknowledgements for the respective posts.
- [x] Drew tapped an alert for another conversation with unsent text in the composer. **Stay here** preserved the original conversation and text. Relay’s totals stayed at three linked views and three read acknowledgements.
- [x] On the Jolla, two messages sent to the same conversation in separate polling intervals produced two audible notifications and **1 unread chat** on the cover. Opening the older Events entry highlighted the first message. The newer entry highlighted the second. Relay recorded distinct targets, older first, with a matching read acknowledgement after each view.
- [x] After opening both messages, Drew confirmed the cover returned to **No unread chats**.
- [ ] Investigate the polling gap on 27 December. The cover showed **Retrying…**, **Checked 11:29** and **Received 11:25**. Relay received no Pling checks between 23:29:33 and 23:37:50 CET. Browser requests continued. Drew brought Pling forward and swiped to settings at the time checks resumed. The first 15 checks after the gap succeeded at ten-second intervals. Opening settings does not start a check. A successful poll replaces the previous error in the status line.
  - Before the idle trial, 21 Pling requests reached Relay between 23:37:50 and 23:41:10 CET. All succeeded, with intervals of 9.8 to 10.2 seconds.
  - During the ten-minute idle trial from 23:42:30 to 23:52:30 CET, Relay received 38 Pling requests. All returned HTTP 200. Intervals averaged 15.0 seconds, with a median of 10.1 seconds and a maximum of 45.1 seconds. The earlier eight-minute gap did not recur. Relay cannot tell whether an attempt failed before reaching the service.
  - A delayed timer alone cannot set **Retrying…**, which requires a failed attempt. On recurrence, note the screen state, network changes and the last check time before touching Pling. The previous failure reason is lost when the next check succeeds.

1. Swipe left from chat to **Pling settings** and use **Check now** in the pull-down menu. Confirm **Message links supported** under **Notifications**. A page left open from before the update cannot report draft status. If prompted, use **Stay here** to preserve unsent work. Use **Discard and open** only if there is nothing to keep.
2. Send a fresh test message from a second account. Tap its individual entry in Events and check that Pling opens the right conversation and highlights that message. Alerts published before the server update will still have no destination.
3. Keep Pling on its cover. Send a photo from a second account to one chat, then post from your own account in another chat before the next check. Open the photo alert from Events. Look for its original chat and a brief outline around the photo. The composer should be empty.
4. Send to two different chats within one check. Look for one entry per chat and listen for one sound. Tap the older entry first, then test a banner while an unsent draft is open. **Stay here** should preserve the draft. The closed-app check uses alerts already in Events.

- [ ] Repeat the A/B test with real messages. Confirm the preview, conversation, highlighted bubble and reply destination agree.
- [ ] With Pling closed and remembered sign-in valid, tap a notification. Confirm it opens directly on the message without a password prompt, an intermediate chat or a second polling timer.
- [ ] Check an empty first sync, an own message, a burst across chats, a failed publication and retry. Listen for duplicates and verify D2D still opens its existing destination.
- [ ] Tap while offline and signed out in separate trials. Verify Retry and direct return after login. Check that viewing an old post leaves newer messages unread.

**Scope boundary.** Opening an existing notification after Pling exits is included. Receiving new alerts while the process is stopped would require separate delivery work. Keep the existing polling model for this release. No change to other devices’ browser push delivery or to D2D navigation is planned.

### 5 · Jolla polling recovery trial

On 28 December, Relay received no native chat polls between 13:09:05 and 14:35:06 CET. Other chat traffic continued. Three incoming posts in one chat fell inside the gap. After a restart, Pling signed in and polled from its previous position. Ten seconds later the next poll showed that the position had advanced through all six intervening posts. Relay cannot confirm whether the catch-up alert appeared or sounded.

The cover showed **Retrying…**, so at least one check failed. The network address differed across the gap. A change of Wi-Fi while mobile data remained connected is plausible. The precise error on 0.1-4 is unknown.

The recovery candidate is in `checkpoint/pling-poll-recovery`. Use the existing Qt Creator project for the owner’s manual build and deployment. The new dependency is `pkgconfig(keepalive)`. No Relay changes are needed.

- [ ] With 0.1-5 signed in, verify normal checks and note **Checked**. Keep mobile data available, disconnect Wi-Fi while Pling is on its cover and leave the display off. Verify polling continues or resumes without a restart or opening settings.
- [ ] In a separate trial, interrupt connectivity until **Retrying…** appears. Restore it with the screen locked. Compare the time of the first successful Relay poll with the return of connectivity. Check for one catch-up entry per affected chat and no duplicates on subsequent polls.
- [ ] After recovery, check **Pling settings → Notifications → Last failed check**. Verify that the time and reason survive a restart and that explicit sign-out clears the diagnostic.
- [ ] Pause polling during a retry. Reconnect and bring Pling forward. Verify no automatic requests until **Start polling**. Repeat with D2D enabled and verify chat sign-out leaves D2D running.
- [ ] Check battery use during an extended outage and normal screen-off use. A healthy session should have no extra retry wakes.
