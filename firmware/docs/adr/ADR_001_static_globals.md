# ADR-001: Static Module Instances — No Dynamic Allocation

**Status**: Accepted

## Context

GNSSpot runs on an ESP32 microcontroller with limited heap memory. Dynamic
memory allocation during operation introduces fragmentation risk and
unpredictable failure modes. The system has a fixed set of modules whose
lifetimes span the entire application runtime — none are created or destroyed
after initialisation.

## Decision

All module instances are declared as static globals. No heap allocation
occurs after the setup phase completes. Module constructors are lightweight;
heavy initialisation is deferred to `begin()` methods called during setup.

## Consequences

- Memory usage is deterministic and bounded at compile time.
- No fragmentation-related degradation over long uptimes.
- Module count is fixed — adding a new module requires a recompile.
- Modules cannot be dynamically replaced at runtime; all seam substitution
  happens at the dependency injection wiring site.
