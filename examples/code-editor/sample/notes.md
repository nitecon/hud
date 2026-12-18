# Garden planner notes

A small program that plans a garden and when to water it.

## Running it

1. Edit `config.json` to describe your beds.
2. Run `python tasks.py` to see what needs doing today.
3. Run `python util/text_stats.py` to count these words.

## Ideas

- Warn when two beds are too close for their **spacing**.
- Add a *frost date* and plan seeds around it.
- Keep a history of what grew where, to rotate crops.

## Open questions

> Should watering follow the weather forecast,
> or only what fell yesterday?

Nobody has answered this yet. The rule in
`watering.skip_if_rain` is good enough for now.
