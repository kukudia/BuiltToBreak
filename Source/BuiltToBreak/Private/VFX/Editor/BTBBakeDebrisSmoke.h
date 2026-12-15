// Deterministic editor recipe for the smoke card and fade + per-instance brightness material; upgrades
// the legacy fade-only material once and preserves existing authored assets.
#pragma once

#if WITH_EDITOR
class UStaticMesh;
UStaticMesh* BakeBTBDebrisSmoke();
#endif
