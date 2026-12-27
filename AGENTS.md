# Working on OpenID4MissionDisks

Start with [the handoff](docs/handoff.md). Record the revision, platform, runner mode, disk number and full input hash with each result.

## Keep the project independent of the game files

- Treat original projectors as read-only data. Use synthetic movies for CI. A private local check can use `ID4_POWERDS_DIR`.
- Use `make BUILD_DIR=/absolute/external/path`. Keep installers, projectors, icons, generated C++, static players with translated scripts, extracted media, gameplay screenshots and local traces outside the checkout. The two README screenshots show the player interface only. Check the actual file list before committing or bundling.
- Share only original code, descriptive metadata, hashes, input events and numerical observations. Distributable builds must run on the user's own files. Keep the credits in README and NOTICE with distributions.

## Evidence

- Identify the executable with [the catalog](data/known-files.json). State whether an offset is file-absolute, movie-relative or relative to a named chunk.
- Keep translation counts, executed handlers, matched observations and original-player fidelity separate. A projector hash identifies the input. It cannot validate a renderer.
- Exercise a regression through [the headless runner](docs/traces.md). Check the first differing observation before changing expected values. Explain any deliberate rebaseline and preserve its input sequence.
- Test the interpreter and AOT build when changing either. A static run must report actual static calls. For real-file changes, use the complete sweep when available and report omissions.
- Keep the plain JSON and MCP tools on the same dispatcher. Test failed loads, valid comparison differences and preservation of live sessions.
