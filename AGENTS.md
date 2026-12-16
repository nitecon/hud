# hud project rules

- Read `docs/Architecture.md` before changing code. It is the agreed design.
- The module boundaries in section 5.5 of that document are a hard requirement. Each module has one job, depends only on what the table lists, and never forms a circular dependency. If a change seems to need a new dependency, stop and raise it as a design change.
- Do not create a module, or add a type to a public list (section 5.7), unless the architecture already names it. Propose it instead.

## Who does what

- **Lead architect (the main session):** decides the design, writes the brief for each piece of work, and reviews the result. Delegates implementation to Sonnet or Opus sub-agents, and is the only one who commits and pushes.
- **Sub-agents:** implement one brief. Change only the files it names. If the brief is wrong or incomplete, stop and report back rather than designing around it.

## Every change

- **KISS:** the simplest code that meets the brief.
- **YAGNI:** nothing the brief does not need, including options, hooks and "for later" parameters.
- **DRY:** look for existing code first, especially in `base`. Report duplication rather than building an abstraction for it.
- Each module has a test in `tests/test_<name>.c` that links only what the module may use.
- The build has no warnings, and all tests pass.

## Review checklist

1. Does the code belong in this module, by the "one job" column in section 5.5?
2. Are its dependencies exactly those the table allows?
3. Is the public header as small as it can be?
4. Is there anything the brief did not ask for?
5. Do the tests cover failures as well as success?
