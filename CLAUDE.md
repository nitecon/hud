# hud project rules

- Read `docs/Architecture.md` before changing code. It is the agreed design.
- The module boundaries in section 5.5 of that document are a hard requirement. Each module has one job, depends only on what the table lists, and never forms a circular dependency. If a change seems to need a new dependency, stop and raise it as a design change.
