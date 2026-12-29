# Development guidance

Keep project state independent from widgets. Use the same route and renderer for preview and worker output. Keep source images intact and preserve existing projects on failure. Avoid introducing network dependencies in editing or rendering. Document new format fields and test old examples. Exercise CTest and affected integration cases before reporting results. Keep measured results separate from targets. See TESTING.md and ROADMAP.md.
