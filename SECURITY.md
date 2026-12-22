[![Quake 4 Reborn — back to the README](docs/media/masthead.svg)](README.md)

# Security

## Supported versions

Security fixes go into the latest release.

## Reporting a problem

Please don't open a public issue for a security problem. Report it privately
through GitHub instead:
[**Report a vulnerability**](https://github.com/Jared-woodruff/Quake-4-Reborn/security/advisories/new)
(also under the repository's **Security** tab).

Say what's affected, how to make it happen, and what an attacker could do
with it. This is a hobby project, so a reply can take a few days, but every
report is read.

## What's in scope

| The launcher | Worth reporting |
| :--- | :--- |
| **Reads** configs, `.pk4` archives, images, saves and screenshots from the game folder | A file that crashes the launcher, or makes it read or write somewhere it shouldn't |
| **Writes** the game's config and startup files | A setting, key binding or player name that sneaks extra commands into them, or onto the game's command line |
| **Unpacks** mod ZIPs into the Quake 4 folder and packs into its own library | An archive that writes outside its own folder, gets a program past the checks or replaces protected settings |
| **Imports** `.q4r` play profiles made by other people | A profile that runs a command, changes a file path or takes more than the settings it lists |
| **Downloads** openQ4 builds and Real-ESRGAN, and asks GitHub about new versions | A download that is unpacked without matching its published SHA-256, or that comes from anywhere but its GitHub release |
| **Starts** `Quake4.exe`, the openQ4 client and Real-ESRGAN | A way to make it start another program |

Anything that makes the launcher read the game's CD key file is worth
reporting too. It never should.

Bugs in Quake 4, openQ4 and Real-ESRGAN themselves are out of scope. Please
report those to their own projects.
