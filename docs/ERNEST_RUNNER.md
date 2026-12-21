# Ernest builds and releases by itself

Every version goes out with one tap: **Merge** in Maijel.

1. A Claude session pushes a change to a branch and opens its pull request.
2. **Built on Ernest** (`.github/workflows/ernest-build.yml`) builds that commit on Ernest by itself: compile, make the
   sea, the Windows zip, the phone APK and both secret checks. It also fails if the version in
   `game/Config/DefaultGame.ini` is already released, so every change that can be merged is a new version. Maijel shows
   the change as building, built or build failed, and its Merge works only once it is built.
3. **Merge** in Maijel puts it on main, and **Release from Ernest** (`.github/workflows/ernest-release.yml`) publishes
   the files that step 2 already made and checked as release `v<version>`. Maijel then offers Install.

Neither workflow needs a stored key: each run uses the token GitHub gives it. Both start only on a push to this
repository or by hand, never on a pull request, so code from someone else's fork can't run on Ernest. Keep it that way.

## Setting it up on Ernest (once)

GitHub's own runner program does the work. It runs as Jason, in his signed-in desktop, so Unreal, the Android tools
and screenshots work as they do now.

1. Open <https://github.com/jasonhopkinstf-sketch/Fishtank/settings/actions/runners/new?arch=x64&os=win> and pick
   **Windows**, **x64**.
2. In PowerShell on Ernest, run the **Download** commands that page shows, in `C:\actions-runner`.
3. Run the **Configure** command that page shows, with this added on the end:

   ```
   --name Ernest --labels ernest --unattended
   ```

   It doesn't install a Windows service unless asked, which is right: the runner should run in his desktop session.
4. Make it start when he signs in: press Win+R, type `shell:startup`, and put a shortcut to
   `C:\actions-runner\run.cmd` in that folder. Double-click the shortcut once to start it now.
5. On GitHub, Settings, Actions, General, under the setting for fork pull request workflows, keep **Require approval
   for all external contributors** (belt and braces: neither workflow has a pull request trigger).

The runner page on GitHub then lists **Ernest** as Idle.

## Good to know

- Builds happen in their own folder, `%USERPROFILE%\FishtankBuild` (or `FISHTANK_BUILD_DIR`), not in the folder Claude
  sessions work in, so a build never trips over work in progress. Licensed content that git never holds (Megascans,
  Fab) has to be copied into that folder's `game\Content` too, if the game starts using it.
- The kept files are in `%USERPROFILE%\FishtankBuilds\<tree>` (or `FISHTANK_BUILDS`), the newest 4, about 600 MB each.
- When Ernest is asleep or off, builds wait (GitHub keeps a waiting job for a day) and start when it's back.
- Frame rates and screenshots are not part of the automatic build: a Claude session still runs `perf-check.ps1` and
  `shot.ps1` when they're wanted, because those need the screen unlocked.
- To stop it: close the runner window, or remove the shortcut from `shell:startup`. To remove it for good, run
  GitHub's **Remove** command from the runner's page on Settings, Actions, Runners.
