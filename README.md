# GitHub Updater

Updates your mods straight from GitHub releases.

- Checks when you reach the main menu
- Asks before installing anything
- Updates itself too

Turn Level Replays updates on or off in settings. Add other mods as `mod.id=user/repo`, separated by commas.

**Only add repos you trust.** Their releases run as code on your device.

## Requirements for each mod
- Public GitHub repo
- Release tag matches the version in `mod.json` (such as `v1.0.1`)
- Release asset named `<mod id>.geode`

## Releasing a new version of this updater
1. Raise `version` in `mod.json`
2. Commit and push
3. Push a matching tag: `git tag v1.1.6 && git push origin v1.1.6`
