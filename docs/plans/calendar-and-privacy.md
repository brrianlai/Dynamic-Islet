# ICS imports, subscriptions and privacy

[Roadmap](../roadmap.md#calendar-and-privacy) · Phase 4

Show read-only events from local iCalendar (.ics) files and remote subscriptions on the calendar tab. Use one parser for both sources and one fetcher for Google Calendar, Apple iCloud Calendar, holiday calendars and other compatible feeds. Leave reminders and their notifications unchanged. Account sign-in, editing and RSVPs are out of scope.

## 1. Add a calendar

### Import a local file

- Let users choose a local `.ics` file and save a read-only snapshot on the PC. Explain that changes to the original file require another import. Replace the previous snapshot only after a successful reimport. Removing an import deletes the snapshot and leaves the original file alone.
- Keep imports fully offline. Reject network paths, mapped network drives and files that need downloading. Never fetch links or attachments referenced by events.

### Subscribe to a remote feed

- Accept `https://` and `webcal://` links from any compatible provider. Convert `webcal://` to `https://` before fetching. Require HTTPS throughout and reject cross-origin redirects to avoid forwarding a secret. Validate the feed content without requiring a `.ics` suffix.
- Treat every link like a password. Use a separate input outside Windhawk's plain-text settings and store the link in Windows Credential Manager. Keep only a reference in settings. Never log the link, display it on the island or include it in errors. Remove the stored link and cached events when the user unsubscribes.
- Decide how many calendars can be added, and whether one can be marked as holidays.

Explain access before users subscribe. Removing a subscription from Dynamic Islet does not revoke the link elsewhere.

- **[Google Calendar](https://support.google.com/calendar/answer/37648?hl=en)** public links follow public sharing permissions. Anyone with the secret iCal address can read that calendar's feed, including event details even when the calendar is private. If it leaks, use **Integrate calendar → Reset** and update subscriptions that used the old address.
- **[Apple iCloud Calendar](https://support.apple.com/guide/icloud/share-a-calendar-mm6b1a9479/icloud)** requires enabling **Public Calendar** to get a subscription link. Anyone with the link can read the calendar. Turn off public sharing to stop access for all subscribers. Private invitations require an Apple Account and cannot be used as ICS links.

## 2. Prototype the calendar

Start from the three layouts under Calendar in `prototypes/islet-concepts.html`, at the island's real size:

- **Month & Agenda:** the month at one side, and the chosen day with its holiday and reminders at the other.
- **Week Strip:** one week at a time, with the chosen day's holiday above the reminders.
- **Holiday Ribbon:** the month with rings around holidays and the name under it, and a switch to the reminders.

The concepts have gold for holidays and grey for reminders. Find a place and a mark for events, which they don't have yet. Test long titles, many events in a day, events of several days, six-row months, and no events.

## 3. Read and keep only what is needed

- Fetch with the existing `HttpGet` in `src/net/http.cpp` when the calendar is used and the last answer is old, and never while drawing. A calendar of many years can be larger than the shared 4 MiB limit. Back off after a failure and keep what was last read.
- Parse all-day and timed events, time zones, repeats with their exceptions, moved single events, and cancelled ones. Keep only the days that can be shown. Limit how far repeats are worked out.
- Keep all-day dates as year, month, and day. Converting them to UTC can move them to the day before.
- Post a typed result to the reducer with its request generation. Ignore answers to an earlier link.
- With **Block network access** on, cancel pending feed requests, make no new requests and hide cached subscription events. Keep local imports visible and allow users to import, replace and remove them while blocked.

## 4. Privacy disclosure for release

Update both readmes, the description of the privacy setting, and `src/prelude/implementation_notes.cpp`. Explain that local imports stay on the PC and work with **Block network access** on. For subscriptions, explain when Dynamic Islet contacts the chosen calendar host, which receives the feed request and sees the client IP address. Cover the sharing risks above, how to unsubscribe and how to block network access. Dynamic Islet keeps downloaded event details on the PC.

## Release checks

- Fixtures with repeats, exceptions, time zones, daylight saving changes, and leap days show the right days and times.
- Delayed, failed, oversized, redirected, and malformed answers leave the calendar and reminders working.
- No requests without a link or while blocked. Changing the link never shows events of the old one.
- With a subscription and a local import side by side, turn on **Block network access** and verify only the subscription disappears. Import, view, replace and remove local events without network traffic. Check that a failed reimport preserves the previous events and that a successful one creates no duplicates.
- Test Google public and secret feeds, an iCloud `webcal://` link without a file extension and a third-party holiday feed. Use synthetic links in fixtures. Check revoked links, rejected redirects and provider refresh delays.
- Verify that links never appear in plain-text settings, logs, island views or errors and that unsubscribing clears credentials and cached events.
- Keyboard, hover, animations off, and idle behave as on the other tabs.
