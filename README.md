# GDCC Integration • Windows
Open an online Geometry Dash level and click **GDCC** near the bottom right. The panel requests the current placement and points from the public GDCC API. Use **Copy ID**, then **Submit** to open the website, sign in with Discord if needed, paste the ID, enter the level name and video URL and submit for review. The Level, List and Players buttons open the corresponding web pages. An unlisted level may have no web page yet.

## Build on GitHub
1. Extract the source ZIP. In the gdcc-integration repository use **Add file → Upload files**. Drag the contents of the extracted folder to the repository root. Include the .github folder and src directory. The site's existing README can be kept or replaced.
2. Confirm the upload includes .github/workflows/build.yml. If the browser skipped it, use **Add file → Create new file**, enter that path and paste the contents of the local build.yml. Commit the changes. Do not upload the ZIP itself.
3. Open **Actions → Build GDCC**. Each push runs two independent Windows jobs. Manual runs are also enabled. Open a completed run and download the artifact for your game under **Artifacts**.
4. Extract the artifact, close Geometry Dash and place its .geode file in the matching game's geode/mods folder. Keep only one build of this mod installed in each game folder. Use the corresponding Geode loader. Back up an older copy before replacing it.

| Windows game | Geode SDK | Artifact |
| --- | --- | --- |
| 2.2081 | 5.11.2 | GDCC-Windows-2.2081 |
| 2.2091 | 6.1.0 | GDCC-Windows-2.2091 |

The source manifest defaults to 2.2091. Each job writes its own manifest, installs matching SDK binaries, and compiles the same source with the appropriate timeout API. No repository secrets are required. Avoid mixing the two artifacts. Exact unpatched 2.208 and 2.209, mobile and macOS are outside these targets.

## Smoke test for each build
- Confirm the mod loads without errors. Open Bloodbath (10565740) and compare rank and points with the current website.
- Copy and paste the ID. Open Submit and check the domain before signing in. No form should submit automatically.
- Test an unlisted level, then try with no network. Close the panel during a request and switch levels. Verify the game stays responsive, and that no stale result appears on the new level.
- Inspect placement with your other mods enabled. If a build fails, open its first failing Actions step and copy the first compiler error.

This release does not change the GDCC database, send credentials, or automatically verify completions. The website handles authentication and moderation. The public lookup sends the ID to https://gdcc-sigma.vercel.app/api/v1/levels/{id} on demand.
