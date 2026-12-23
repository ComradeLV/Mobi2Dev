# Contributing to Mobi2Dev

Start with the [desktop build](README.md#build-on-macos) and [development guide](docs/development.md). Keep bug fixes focused and include a regression test with synthetic data where possible.

For desktop changes, follow the [UI checklist](desktop/AGENTS.md). Use shared themed controls and review both color themes, including keyboard focus and disabled states.

## Report a problem

Include the macOS version, CPU architecture, project revision, build options and connection type. Give the shortest steps that reproduce the problem, what you expected and what happened. For virtual USB timeouts, mention whether the window reopened and whether the game was present after reboot.

Share only redacted error excerpts. Remove personal paths, serial numbers, game artwork and device identifiers. Do not upload entire logs, USB captures, profiles, backups, firmware, vendor software, commercial content, games or credentials. For security-sensitive reports, use a private channel with the maintainer before disclosing details.

## Before submitting

1. Keep game projects and their assets separate. Keep release binaries in GitHub Releases. Submit source, reviewed build instructions and generated test fixtures only. Do not add ROM downloads, SDK files, decompiler output, app bundles or libraries.
2. Run the default tests. For changes to physical operations, exercise the fake connector and Virtual first. Describe what you could and could not test. Hardware writes are never required for a contribution.
3. Review `git diff --cached --stat` and `git diff --cached`, including new files, links and binary resources. Keep all private inputs and build products outside the proposed commit.
4. Confirm you have permission to contribute the material under the [applicable component license](THIRD_PARTY.md). For companion changes, maintain the upstream pin, checksums, attribution, modification dates and GPL notices.
