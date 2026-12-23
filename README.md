# Auto Decorator (Geode mod for Geometry Dash)

Targets Geode 6.1.0 and Geometry Dash 2.2091 on Windows, macOS, Android and iOS.

**Status:** this has not been compiled against the Geode SDK or tried in the game.
The placement logic has its own test, but expect that the first build may need a fix.

## iPad or iPhone only

1. Make a GitHub repository (tick "Add a README").
2. Add file > Upload files, and upload `auto-decorator.zip` still zipped.
3. Add file > Create new file, name it `.github/workflows/build.yml`, and paste:

```yaml
name: Build for iPad
on: [push, workflow_dispatch]
jobs:
  build:
    runs-on: macos-latest
    steps:
      - uses: actions/checkout@v4
      - run: unzip -o auto-decorator.zip
      - uses: geode-sdk/build-geode-mod@main
        id: build
        with:
          target: iOS
          path: auto-decorator
      - uses: actions/upload-artifact@v4
        with:
          name: auto-decorator
          path: ${{ steps.build.outputs.build-output }}
```

4. When the run in the **Actions** tab succeeds, download the artifact and tap it
   in Files to unzip. Share the `.geode` file and choose Geode ("Open in Geode").

## Build it with GitHub (no tools to install)

1. Make a free GitHub account and a new repository.
2. Upload everything inside this folder, so `mod.json` is at the top level.
   The `.github` folder is hidden on some computers. Check it was uploaded.
   If not: Add file > Create new file, name it `.github/workflows/build.yml`,
   and paste the contents in.
3. Open the **Actions** tab and wait for the build to finish.
4. Download the `auto-decorator` artifact and unzip it to get the `.geode` file.

If the build fails, copy the first error from the log and ask for a fix.

## Or build on your own computer

Install the Geode CLI and SDK (https://docs.geode-sdk.org/getting-started), then run
`geode build` in this folder.

## Install

Put the `.geode` file in your Geometry Dash `geode/mods` folder
(in game: Geode button > open mods folder), then restart the game.

## Use

Back up your level first (duplicate it from the level page).

1. Open a level in the editor. The buttons are near the top of the screen.
2. Select some blocks, or nothing for the whole level.
3. Press **Decorate**.
4. Not happy? Press **Remove**, open **Style**, change things, try again.

**Remove** only knows about objects added since you opened the editor. Later,
use the editor layer (50 by default) to find them. The game's own undo button
does not undo decorating.

## Notes

- Only grid-aligned, full-size solid blocks are decorated. Slopes, slabs and
  rotated or small blocks are left alone.
- The object IDs for each style are in `src/Planner.hpp`. If one looks wrong,
  override it with the custom ID settings.
- Change `id` and `developer` in `mod.json` to your own name.

## Test the placement logic

    g++ -std=c++20 -Wall -Wextra tests/test_planner.cpp -o test && ./test
