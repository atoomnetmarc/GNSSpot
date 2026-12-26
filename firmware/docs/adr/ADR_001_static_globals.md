# ADR-001: Static Module Instances

**Status**: Accepted

## Context

GNSSpot runs on an ESP32 microcontroller with limited heap memory. Allocating memory during operation can fragment the heap and cause unpredictable failures. The system has a fixed set of modules. They all live as long as the application runs: none are created or destroyed after initialisation.

## Decision

All module instances are static globals. No module object is created on the heap. Modules and libraries can still use the heap while they run, for example for strings, JSON documents and network buffers. Constructors are lightweight; heavy initialisation happens in `begin()` methods, which setup calls.

## Consequences

- The memory for the module objects is known at compile time.
- Creating and destroying modules cannot fragment the heap. Strings, JSON documents and network buffers still can.
- The number of modules is fixed. To add a module, you must recompile.
- You cannot replace a module at runtime. To substitute an adapter at a seam, change the place where dependencies are wired.
