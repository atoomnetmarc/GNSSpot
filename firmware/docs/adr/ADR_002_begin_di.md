# ADR-002: Dependency Injection via begin() Methods

**Status**: Accepted

## Context

The Arduino framework initialises hardware peripherals in `setup()`, after the global constructors have run. A constructor that touches hardware or FreeRTOS primitives before `setup()` causes undefined behaviour.

The system also needs loose coupling: each module receives its dependencies from the outside and does not look them up itself.

## Decision

Modules receive their dependencies through `begin()` methods, not through constructors. The constructor only sets member pointers to null. The `begin()` method takes dependencies as references or pointers. It also does the initialisation that needs the Arduino runtime: creating FreeRTOS tasks and mutexes, and setting up hardware peripherals.

## Consequences

- The initialisation order is explicit and visible in one place: the setup function.
- Modules are testable: a test can call `begin()` with mock dependencies without starting any hardware.
- Callers must remember to call `begin()`. The compiler does not check this. Wiring everything in a single place reduces the risk.
- Every module uses two steps (construct + begin), even a module that does not touch hardware. This keeps the modules consistent.
