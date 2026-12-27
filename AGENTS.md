# Working on Kairo

Read README.md, BLOOD_NOTES.md and KNOWN_ISSUES.md before editing. The next milestone is Milestone 8 (persistent Empire neighborhood with visitable lots and streamed visual residents). See CONTRIBUTING.md for the public collaboration workflow.

1. Check git status and preserve unrelated work. Use focused local commits. Keep temporary builds and raw PPMs in build/.
2. Treat package.blood as the version authority. Read the matching upstream [Blood skill](https://github.com/anomalyco/blood/blob/v0.0.25/skills/blood/SKILL.md) and relevant language guide. Verify syntax and ABI with the compiler. Capture an isolated reproduction for any upstream failure.
3. Keep the loop, transforms, world, render submission, geometry, resource policy and camera in Blood. Keep C restricted to device and OS calls. The example owns its layout. Keep Empire state out of the engine.
4. Source tools/env.sh when using a local toolchain, then run make official with Blood 0.0.25. The previous temporary translator has been retired. Keep unpacked toolchains outside the source directory.
5. Run make smoke, make MODE=release test and KAIRO_X11_READBACK=1 make window-test. For graphics changes inspect the actual PNGs under build/ including depth, selection, normals, motion and room cutaways. Refresh docs/captures deliberately. Run make bench before making performance claims. Record renderer identity and compilation route.
6. Update DEVELOPMENT_LOG.md, ROADMAP.md and relevant decision or issue files. Distinguish tested outcomes from future work. Keep a runnable triangle while evolving the 3D path.

Publish changes only with maintainer authorization. Avoid third-party engines, paid tools and proprietary dependencies. Use original or properly licensed assets.
