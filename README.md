# Claude Decorator (Geode mod)

Editor pause menu -> "Claude" button -> describe a style -> Claude sends back decoration objects that get placed in your level (undoable).

## Build (no Mac needed)
1. Create a GitHub repo, upload this folder, push to `main`.
2. Actions tab -> run "Build Claude Decorator". Download the artifact: it contains the `.geode`.
3. Edit `mod.json`: set `id`, `developer`, and the `gd` / `geode` versions to match what your Geode install reports for GD 2.209.

## Install on iOS
Geode on iOS needs a sideloaded GD with the Geode launcher. Put the .geode in the Geode mods folder (Files app -> Geode -> mods), relaunch.

## Use
Mod settings -> paste your Anthropic API key. In the editor: pause -> Claude. Select objects first to decorate just that part.
