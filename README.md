# GDCC Integration v0.3.0

Browse Geometry Dash Competitive Center from the bottom row of the Geometry Dash main menu. Windows builds are separate for each game version.

## Upload to GitHub

1. Extract the source archive. Open the gdcc-integration repository and choose **Add file → Upload files**.
2. Drop the contents into the repository root. The root must contain mod.json and CMakeLists.txt beside the src and resources folders. Keep the existing .github/workflows/build.yml if your file picker hides the .github folder. This release uses the same workflow as the previous successful build.
3. Commit the upload. Open **Actions → Build GDCC** and select the new run. If a job fails, check the first failing step in that job.
4. Download the matching artifact, extract it, close the game and place the .geode file in Geometry Dash/geode/mods. Keep only one copy of this mod per installation. Back up the old version outside the mods folder.

| Windows game | Geode SDK | Actions artifact |
| --- | --- | --- |
| 2.2081 | 5.11.2 | GDCC-Windows-2.2081 |
| 2.2091 | 6.1.0 | GDCC-Windows-2.2091 |

The workflow sets the manifest for each job. The source defaults to 2.2091. The two builds share the submonsteryoy.gdcc ID. No Discord secrets or database credentials are needed.

## In the game

- **Levels** starts on All. Main covers positions 1–20, Extended covers 21–100 and Legacy starts at 101. Search the active tab by level name, creator, difficulty, ID or exact rank such as #4. Scroll inside the list. Prev and Next appear for more than 30 results.
- **Pin** saves an ID on this device. **Pinned** keeps it accessible even when the website cannot supply its name. Tap Unpin to remove it. Selecting a level opens its game page. If another mod is handling a lookup, GDCC uses the game's ID search.
- **Players** shows official ranks. Tap Sort to cycle through rank, name, wins and best completion. Sorting leaves the original rank numbers intact. Search by name, country code, player ID or #rank. A compatible username replaces display names that the game font cannot display.
- **Profiles** show points, wins and national rank when available. Select a public completion to open the level. Back restores the previous player search and page. Web opens the full profile.
- **GDCC on a level page** checks placement, shows archived or unlisted status, and offers Pin, Copy ID and Retry. The Level, List and Players links open the website. Submit replaces the clipboard with the ID and opens the submission form. Paste the ID, enter the name and video, and finish the submission there.

## Data and privacy

GDCC requests public lists from https://gdcc-sigma.vercel.app/api/v1/levels and /api/v1/leaderboard. The level panel requests /api/v1/levels/{id}. The browser caches successful lists in memory for 90 seconds and retains them if a refresh fails. A manual refresh bypasses the timer. Only pin IDs are stored by this mod between sessions.

Player completions are read from links in the public /players/{id} page. A site layout change or pagination could hide records. Use Web to check the original profile. No website login tokens are held by the mod. Authentication, review, scoring and moderation stay on the website.

Flag artwork uses [flag-icons](https://github.com/lipis/flag-icons) under the MIT license in FLAG-LICENSE.txt. Unsupported country codes are shown as text when supplied.

## Verification

The standalone tests in tests/data.cpp use the SDK's matjson library. They cover pagination, duplicates, invalid responses, search, rank boundaries, ordering, display name fallback and history parsing. The Windows Actions workflow compiles and packages the mod. It does not run the game.

On each target, check the bottom menu with other mods installed. Test search, scroll, pinning across restarts, returning from player and level pages, and an unlisted ID. Try closing a request early and refreshing while offline. Check that Submit opens the form with the correct ID on the clipboard before sending anything.
