# Remaining release gates

The current build implements the main still-image editing and export path. It is a development milestone in the 24-week plan. No release date or completed sprint count is implied.

1. The 0.2.0 per-user MSI passed [Windows Server 2022 installer tests](https://github.com/pastemedia/Infinite-Zoom-Video/actions/runs/52588759478). Remaining distribution checks include disconnected consumer Windows 10/11 VMs, upgrade from a prior production release, signing and a full licensing review. Keep development packages separate from production releases.
2. Test crash recovery, failure handling and resource limits on supported hardware. Complete large-image regional decoding, bounded disk eviction, thumbnail virtualization, background import and preview quality adaptation. Benchmark the current Qt backend against alternatives before final selection.
3. Complete advanced editing and review. The current controls expose one intermediate pan/rotation key per segment, numerical polygon vertices and a route tree. Add a freeform keyframe editor, direct vertex manipulation, graphical branching, remaining accessibility and keyboard work, quality warnings, and full color management. Validate seam quality with real photographs.
4. Finish security review, decoder process isolation, schema migration fixtures, package hardening, formal regression and usability testing. The examples are original illustrations. A licensed Manipur photo journey and staff pilot remain outstanding.
5. Evaluate optional MP4, 4K, captions, audio, alignment, video layers and perspective only after the still-image release gates. GPU, AI, map, procedural and mobile work remain separate.
