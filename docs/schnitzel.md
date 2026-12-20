# Schnitzel status

Untested. The [reviewed revision](references.md) reports 0.1.0 in VERSION. The installed engine directory identifies 26.3.0-7. No launcher revision, selected renderer or successful launch has been established.

RegistryPlan manages d3d9, d3d10, d3d10_1, d3d10core, d3d11, d3d12 and dxgi. It omits ddraw, d3d8 and Glide. WineRuntime sets WINEDLLPATH to the engine's lib/wine directory. The CrossOver bottle DllPath procedure therefore needs an independent launcher test. A game-local PE alone cannot establish discovery of its Unix partner.

Next, use a disposable Pfanne through the launcher. Log the resolved search path, loaded module and host reply. Verify quit, relaunch, graphics changes and removal before publishing setup instructions. Leave existing assemblies, overrides and Pfannen untouched.
