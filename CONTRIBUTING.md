# Contributing to Kairo

Kairo is an early public prototype. The most useful contributions right now are reproducible bugs, Linux compatibility reports and feedback on the engine APIs. The project has not selected a license yet. Please discuss proposed code or asset contributions with the maintainer before submitting them.

## Try the demos

Follow the [build instructions](README.md#build-and-run) and check that `blood --version` reports 0.0.25. Run from the checkout root. The default demo is a lit cube scene. Set `KAIRO_DEMO=3` for the apartment.

If something breaks, [search existing issues](https://github.com/DanXSpace/kairo-engine/issues) first. A good report includes the commit, exact commands, expected and observed behavior, OS, compiler versions and renderer string. For visual problems, attach a screenshot and state the resolution and camera angle. Remove private paths, credentials and unrelated desktop content.

## Find the relevant code

| Area | Location |
|---|---|
| Timing, world state and picking | engine/clock.blood, engine/world.blood, engine/collision.blood |
| Mesh generation, materials and submission | engine/geometry.blood, engine/renderer.blood, shaders/ |
| Window and graphics API calls | native/ and engine/platform.blood |
| Apartment and other examples | examples/ |
| Unit and graphical checks | tests/ and tools/ |

Read [the architecture](ARCHITECTURE.md) and [roadmap](ROADMAP.md) before proposing a new subsystem. Keep engine logic in Blood and platform calls in the narrow native bridge. Keep game-specific rules in examples or games.

## Verify a proposed change

Use a focused branch. Include a small regression test for a bug fix and explain any change in behavior. The following checks run from the repository root.

```sh
. tools/env.sh
make official
make MODE=release test
```

For rendering or input changes, also run `make smoke` and `make window-test`. Inspect the resulting PNGs in build/. Include before and after images for intentional visual changes. For performance claims, run `make bench` and report the renderer and hardware alongside the results.

Describe which checks ran and which were unavailable. Leave generated binaries, local toolchains and raw captures out of Git. Only include original work or material you have permission to contribute, with its source and license identified.
