# ADR-001: Static Module Instances — No Dynamic Allocation

**Status**: Accepted

## Context

GNSSpot runs on an ESP32 microcontroller with limited heap memory. Allocating memory during operation can fragment the heap and cause unpredictable failures. The system has a fixed set of modules. They all live as long as the application runs: none are created or destroyed after initialisation.

## Decision

All module instances are static globals. There is no heap allocation after the setup phase. Constructors are lightweight; heavy initialisation happens in `begin()` methods, which setup calls.

## Consequences

- Memory usage is predictable and has a limit that is known at compile time.
- Long uptimes do not cause problems through fragmentation.
- The number of modules is fixed. To add a module, you must recompile.
- You cannot replace a module at runtime. To substitute an adapter at a seam, change the place where dependencies are wired.
