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

The launcher reads files from the game folder (configs, `.pk4` archives and
the images inside them), writes the game's config files, and starts
`Quake4.exe` with command-line arguments. Things worth reporting include:

- a config file, `.pk4` archive or image that crashes the launcher or makes
  it read or write somewhere it shouldn't;
- a setting value or key binding that sneaks extra commands into the game's
  command line or config;
- anything that makes the launcher read the game's CD key file.

Bugs in Quake 4 itself are out of scope.
