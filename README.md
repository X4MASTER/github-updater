# GitHub Updater

**Update your Geode mods straight from GitHub releases.** No index, no waiting.

For Geometry Dash 2.2091 on Android and Windows.

> [!WARNING]
> This mod was made with the help of AI (Claude by Anthropic). Expect bugs and use it at your own risk.

## Features
- **Easy adding:** copy a GitHub link and tap **+**
- **Update your way:** ask first, update all, auto-update or skip a version
- **Safety net:** rollback, compatibility checks and dependency warnings
- **Stays out of the way:** no popups during levels, and checks can be paused
- **The extras:** release notes, mod logos, history, beta releases and private repos
- **Updates itself**

## Install
1. Download the `.geode` file from the [latest release](https://github.com/X4MASTER/github-updater/releases/latest)
2. Put it in your Geode `mods` folder
3. Restart Geometry Dash

## Make your mod work with it
| Needed | Example |
| --- | --- |
| Release tag matching the version in `mod.json` | `v1.0.1` |
| Release file named after the mod ID | `yourname.coolmod.geode` |
| `mod.json` at the repo root or in `mod/` | |
| `logo.png` in the same places (optional) | |

Private repos need a read-only GitHub token in the mod's settings. It is stored as plain text on your device.

> [!CAUTION]
> A mod can run any code on your device. Only add repos you trust.

GitHub limits checks without a token to 60 per hour. With many mods, use a longer check interval.

## Releasing a new version of the updater
1. Raise `version` in `mod.json`
2. Commit and push
3. Push a matching tag: `git tag v1.6.1 && git push origin v1.6.1`

## Links
[Discord](https://discord.gg/88MY4XtsWg) · [Report a bug](https://github.com/X4MASTER/github-updater/issues) · [Changelog](changelog.md)
