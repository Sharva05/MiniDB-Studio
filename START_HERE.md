# Start MiniDB Studio on your Mac

This is a complete replacement source package based on MiniDB-Pro, not an update patch. Extract it to a new folder and keep your old folder as a backup. Do not copy `.git` or database files from your old folder unless you intend to migrate them.

1. Open `MiniDB-Studio` in VS Code. Open Terminal > New Terminal.
2. `make CXX=clang++`
3. `make test`
4. `make studio-test`
5. `make studio`
6. Open http://127.0.0.1:8765 in Safari or Chrome. Leave the terminal open.
7. Click **Primary-key lookup**, **Run query**, **Non-key filter**, **Run query**, **Explain plan**, then **Run benchmark**. Compare the displayed row visits and measured times. Test the **Export CSV** button and restart to check persistence.

Python 3 is required for the HTTP bridge. No third-party dependencies. The original CLI is still available as `./minidb`.

Before uploading: run `git init` only if this folder is not already a Git repository. Run `git add .`, then `git status --short` and `git ls-files include/minidb` to confirm the headers are staged. Never commit database snapshots or compiled binaries. The root-anchored `/minidb` ignore rule prevents excluding the headers by mistake. If you already have a GitHub repository, copy the source changes into its working tree without overwriting its `.git` directory and review `git diff` before committing. Do not force-push.

Read README.md for architecture, metrics, limitations and interview discussion. Keep the project scope stable until after the December 9 online assessment.
