# 0.2.0 • Windows offline development build

- Added a self-contained, per-user x64 MSI with the Qt runtime, image support, WebM encoder, FFprobe, notices, Start menu shortcut, portable-project Open With entry and examples.
- Replaced std::async preview dispatch with a bounded Qt thread pool. The earlier combination of the cross compiler and newer runtime could abort during preview.
- Preserved LF in the illustrative SVG files to prevent Windows checkouts from invalidating source hashes.
- Added SDK checksums, import and embedded-file checks, and native Windows installation tests. See [the packaging guide](packaging/windows/README.md).

# 0.1.0 development

Initial C++20 application, CPU portal rendering, named routes and loop sampling, editor and timeline, project recovery, portable archives, separate export worker, original examples, test harness, Windows workflow and installer template.
