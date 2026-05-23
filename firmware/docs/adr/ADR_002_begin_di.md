# ADR-002: Dependency Injection via begin() Methods

**Status**: Accepted

## Context

The Arduino framework initialises hardware peripherals in `setup()`, not in
global constructor scope. Constructors that touch hardware or FreeRTOS
primitives before `setup()` cause undefined behaviour. At the same time, the
system needs loose coupling between modules — each module should receive its
dependencies from the outside rather than reaching for them internally.

## Decision

Module dependencies are injected through `begin()` methods, not through
constructors. The constructor stores nothing beyond null-initialised member
pointers. The `begin()` method receives dependencies as references or
pointers and performs initialisation that requires the Arduino runtime to be
available (FreeRTOS task creation, hardware peripheral setup, mutex
creation).

## Consequences

- Initialisation order is explicit and visible in the wiring site (setup
  function).
- Modules are testable: a test can call `begin()` with mock dependencies
  without triggering hardware initialisation.
- Callers must remember to call `begin()` — there is no compile-time
  guarantee. This is mitigated by the single wiring site pattern.
- Two-phase initialisation (construct + begin) is mandatory even for modules
  that do not touch hardware, for consistency.
