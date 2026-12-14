# GitHub Updater

> [!WARNING]
> This mod was made with the help of AI (Claude by Anthropic). Expect bugs and use it at your own risk.

Keep your mods up to date **straight from GitHub releases**, without waiting on the Geode index.

## Features
- Checks when you open the game, then every 5 minutes (configurable)
- Never interrupts you during a level
- Asks before installing anything
- **Update** button on the mod's page in Geode
- Restart button after installing
- Updates itself
- Add a mod by copying its GitHub link
- Compatibility and dependency checks
- Auto-update, history, private repos and pausing
- Release notes, **Update all** and download progress
- **Skip**, **Rollback** and **Check now** buttons on mod pages
- Optional beta updates and installing missing mods

## Settings
- **Level Replays**: turn its updates on or off
- **Other mods**: `mod.id=user/repo`, separated by commas
- **Check every (minutes)**: from 1 to 60

## Stay safe
Only add repos you trust. Their releases run as code on your device.

## Links
- [Discord server](https://discord.gg/88MY4XtsWg)
- [Source code](https://github.com/X4MASTER/github-updater)
- [Report a bug](https://github.com/X4MASTER/github-updater/issues)

## Adding your own mod
- The GitHub repo must be public
- The release tag must match the version in `mod.json` (such as `v1.0.1`)
- The release needs a file named `<mod id>.geode`
- GitHub limits anonymous checks to 60 per hour, so use a longer interval with many mods

## Releasing a new version of the updater
1. Raise `version` in `mod.json`
2. Commit and push
3. Push a matching tag: `git tag v1.5.1 && git push origin v1.5.1`
