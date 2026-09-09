# Playing unbound on Windows

This is for someone who has never written a line of code. Follow the numbered
steps in order. Each one tells you exactly what to type or click, and what
"it worked" looks like. If a step fails, it tells you what to send back.

## 1. What you need

- Windows 10 22H2 or Windows 11, 64-bit.
- About 40 GB of free disk space (the build tools, the compiler and the build
  output all add up).
- A graphics card with current drivers that supports Direct3D 12 (any card
  from the last several years, with Windows Update-installed drivers, is
  fine).
- A GitHub account that can open <https://github.com/tumii/unbound-ai>.

## 2. Open PowerShell

Some steps below need a normal PowerShell window, others need an
**administrator** one. Each step says which.

- **Normal**: press the Start key, type `powershell`, press Enter.
- **Administrator**: press the Start key, type `powershell`, then right-click
  the result and choose **Run as administrator**.

## 3. Get the code (normal PowerShell)

Paste each line below on its own, pressing Enter after each, and wait for it
to finish before pasting the next one.

```
winget install --id Git.Git -e
```
Installs Git. It worked if the window prints a line ending in `Successfully
installed`.

```
winget install --id GitHub.cli -e
```
Installs the GitHub command-line tool the same way.

Close the PowerShell window and open a new normal one (step 2), so the two
tools you just installed are on PATH.

```
gh auth login
```
Choose **GitHub.com**, then **HTTPS**, then **Login with a web browser**. A
one-time code appears in the window; copy it, a browser tab opens, paste the
code there and approve.

```
gh repo clone tumii/unbound-ai C:\unbound
```
Downloads the code into `C:\unbound`. It worked if a `C:\unbound` folder now
exists and contains a file named `WINDOWS.md` (this file).

If `winget` is not recognised at any point: install **App Installer** from
the Microsoft Store, then close and reopen PowerShell before continuing.

## 4. Install the build tools (administrator PowerShell)

```
powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\setup.ps1
```
This is the long one: it downloads several gigabytes (the compiler and the
build tools) and can take a long time depending on your connection. It worked
if the last line printed is `SETUP OK - restart the computer, then run
build.ps1`.

This step also picks a specific, slightly older version of one download on
purpose, instead of the newest one — the newest version has a known bug that
breaks this project, so the script deliberately avoids it. You don't need to
do anything about this; it's handled for you. It also sets up a short folder
name (`C:\b`) for the build's working files, because Windows has trouble with
very long file paths and this avoids that problem entirely.

## 5. Restart the computer

Not optional: Developer Mode, long file paths and the new environment
variables the previous step set up all need a restart to take effect.

## 6. Build (normal PowerShell)

```
powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\build.ps1
```
Compiles the game. First build: 30-90 minutes, depending on your machine —
this is the first time this project has ever been compiled on Windows, so
there is nothing wrong with it taking a while. It worked if the last line is
`BUILD OK - next: play.ps1`.

On failure, the last line is `BUILD FAILED`, naming a file. Send
`C:\unbound\windows-build-log.txt`.

## 7. Play

```
powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\play.ps1
```
Starts a local game: a window opens on the default map. Use WASD to move,
the mouse to look, and your jetpack/weapon keys as listed in
[`docs/KEYS.md`](docs/KEYS.md).

```
powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\play.ps1 -Connect <address>
```
Joins a game already running on another machine; replace `<address>` with
that machine's address.

```
powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\play.ps1 -Configure
```
Opens your web browser to a settings page instead of starting the game
directly. Change what you like, then use the page's own buttons to start a
local game, host, connect or serve.

## 8. Run the test suite

```
powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\test.ps1
```
Checks that everything still works correctly on your machine. It worked if
the last line is `TESTS OK`; otherwise it names a count of failures. Either
way, send `C:\unbound\windows-test-report.txt`.

## 9. Get the latest version later

```
powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\build.ps1 -Update
```
Downloads whatever has changed since your last build, then rebuilds. Run
this any time you're told there's something new to try.

## 10. Things Windows will ask you

- **"Windows protected your PC"** (a blue box with a shield): click **More
  info**, then **Run anyway**. This is expected — the game is not yet
  digitally signed.
- **Windows Defender Firewall** (the first time you host a game or run a
  server): click **Allow access**, at minimum for **Private networks**.
  **Denying it breaks hosting silently** — there is no error message,
  other players simply never connect.
- **A black console window opening behind the game window**: normal, leave
  it be.

## 11. If something goes wrong

Attach these three things when you report a problem:

1. `C:\unbound\windows-build-log.txt` (if the problem was in step 6) or
   `C:\unbound\windows-test-report.txt` (if it was in step 8).
2. A screenshot of the PowerShell window showing the error.
3. The output of these two commands, pasted as text:
   ```
   winget list --id LLVM.LLVM
   bazel --version
   ```

A failure here is expected information, not a mistake on your part — this is
the first time this project has been built on Windows at all.
