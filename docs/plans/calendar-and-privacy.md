# Calendar holidays and privacy

[Roadmap](../roadmap.md#calendar-and-privacy) · Phase 4

Show a small coloured dot for a public holiday in the existing month grid. Reveal its name on hover or keyboard focus. Leave personal calendars, appointments, reminder storage and reminder notifications untouched.

## 1. Confirm the service and region

The original [Nager.Date API page](https://date.nager.at/API) points to [Nager.Holidays v4](https://nagerholidays.com/api). Use the documented v4 contract consistently. Before release, verify coverage for each offered country and review the [terms](https://nagerholidays.com/legal/termsofservice) and [privacy policy](https://nagerholidays.com/legal/privacy). Confirm that the current terms cover distribution of the mod and document any sponsorship or attribution requirements before enabling requests. Keep the prototype fixture-only until the contract and coverage are confirmed.

- Propose **Show public holidays** off by default. Let the user choose a country and optionally a province or state. Offer the Windows region as a suggestion. Never infer it from the weather city, IP geolocation or GPS.
- For British Columbia, request `GET https://nagerholidays.com/api/v4/Holidays/CA/2026` for the 2026 grid and filter `CA-BC` locally. Validate the country against supported ISO alpha-2 codes and the year against the calendar. Never insert arbitrary setting text in a URL.
- Accept valid local calendar dates for the requested year and country, a nonempty English `name` and a `holidayTypes` array containing `Public`. Include `nationalHoliday == true` or an explicit match in `subdivisionCodes`. Without a selected subdivision, show national dates only. Check a Canadian response against known national and provincial dates before shipping.
- Keep dates as year, month and day. UTC conversion can move a holiday to the previous day. Deduplicate identical names on one date, preserve distinct holidays and avoid inventing substitute days or entitlement to time off.

## 2. Prototype the calendar

Use fixtures first. Compare a dot below the number with one near the cell corner, particularly on today's red circle. Reuse the existing accent palette. Show the names in a temporary label or in the left date area. Test narrow layouts, long names, two holidays, weekends, six-row months and reminders taking up room. Choose a design before editing the renderer.

In `src/clock/module.cpp`, keep `DrawUpcoming` and pass the holiday snapshot to `src/clock/calendar_view.cpp`. Position dots and hit areas from the same moving day cells as the numbers. Suppress outgoing hit areas during a month transition. Preserve reminder clicks, avoid adding 31 Tab stops, and provide a keyboard route to the names. Clear the label on pointer exit, focus loss or Escape. Honour reduced motion and avoid idle redraws.

## 3. Fetch and cache only what is needed

1. Add the settings in `mod/settings.yaml`. In `src/core/settings_load.cpp`, compute effective availability from Calendar, holiday opt-in, a valid country and **Block network access**. Preserve the user's saved preference while blocked.
2. The current Calendar shows the local month. Request the displayed year on first Calendar use through the existing async `HttpGet` in `src/net/http.cpp`. Trigger work from tab activation or a date/settings change. Keep networking and parsing out of drawing. Use the fixed HTTPS host. Add an opt-in no-redirect policy to the shared helper before sending the request. Leave the existing Weather and Lyrics policy unchanged. Check the status separately from transport success and accept only a successful holiday response.
3. Allow one outstanding request per country and year. Start with an in-memory cache of two country/year responses and a proposed seven-day freshness period. Refilter locally when only the subdivision changes. Revalidate on next use after expiry. Recheck the year on local midnight and resume.
4. Enforce a holiday-specific byte limit during reads and a row limit while parsing. The shared 4 MiB transport cap alone does not validate the payload. Reject mismatched or malformed responses. Post a typed result to the reducer with its request generation, country and year. Ignore obsolete responses after settings changes, unload or cancellation. If new source files are needed, add them to `build/manifest.txt`.
5. On temporary failure keep a valid same-region snapshot for the displayed year or show the ordinary calendar. Back off retries and respect rate limits. Never retry every frame. A valid empty array is a cacheable result.
6. When blocked, use existing `HttpRequest::CancelAll`, invalidate pending generations and suppress further requests. Hide the holiday label and clear active data on disable or block. On holiday-only disable, retire the request generation and cancel only its request where supported. Recheck opt-in and generation immediately before sending queued work and before publishing results. Never call global cancellation for a holiday-only change.

## 4. Privacy disclosure for release

Update the summary in `readme.md` and the table in `mod/readme.md`. Replace references to “both” or “two” services there, in the privacy setting description and in `src/prelude/implementation_notes.cpp`. Use the same disclosure in both readmes.

| Service | What is sent | When | How to turn it off |
| --- | --- | --- | --- |
| nagerholidays.com | Country code and calendar year. The service can see the connection IP address. | When Calendar needs an uncached or expired year with holidays enabled. | Turn off **Show public holidays** or turn on **Block network access**. |

Keep subdivision selection, hovered dates, reminders, app identities and all user-entered calendar text local. Do not log response bodies or attach identifiers. No telemetry or new persistent history is needed.

## Release checks

| Test | Pass condition |
| --- | --- |
| Fixture with national, BC-only, another province, optional and duplicate entries | Exact dates and names for Canada alone, CA-BC and another subdivision. Changing province makes no request. |
| Leap day, December to January, DST, time-zone change and sleep | Correct local dates and no wrong-year data. |
| Local HTTP test server with delayed, failed, oversized, redirected and malformed replies | No external test traffic, stale publication, retry loop or damage to reminders. |
| Off at startup, blocked before opening, blocked mid-request, rapid country changes and re-enable | No requests while blocked. Late results stay hidden. Only the active region appears after re-enable. |
| Country A, then B, then A with the first A response arriving last | Only the newest generation updates the calendar. An old error cannot overwrite a newer success. |
| Disable holidays while Weather and Lyrics are fetching, then follow a redirect fixture | The other requests finish. The holiday redirect destination receives zero requests. |
| Repeated opening, keyboard, hover, motion off and idle | Cache hits avoid new requests. Names are readable, reminder controls remain usable and idle frames return to baseline. |
