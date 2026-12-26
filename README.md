# spot-switch

Tells you whether an appliance should be on now, based on the day-ahead electricity price in Finland or Sweden.
Use it from a script, from [Home Assistant](docs/HOME_ASSISTANT.md) or as a C library.

```console
$ spot-switch --area FI
{"area":"FI","price":4.120,"unit":"c/kWh","vat_included":true}
$ spot-switch cheapest --area FI --hours 3 --from 22:00 --to 07:00
{"state":"off","area":"FI","price":4.120,"unit":"c/kWh","vat_included":true,"next_change":"2026-12-27T00:15:00Z"}
```

| Rule | On when | Suits |
|---|---|---|
| `cheapest --hours N` | the price is among the cheapest N hours of the window | water heater, car charger |
| `run --hours N` | in the cheapest unbroken N hours of the window | dishwasher, washing machine |
| `below --price P` | the price is below P cents or öre per kWh | simple heating, dehumidifier |

The window (`--from`, `--to`) repeats daily in the system time zone. It is always planned as a whole, so you can
ask as often as you like and get the same plan. `spot-switch --help` lists every option.

Without a rule you get only the price now. The exit status is 0 for an answer, 1 for an error, 2 for wrong usage and 3 for `unknown`.

## Good to know

- **`unknown` means that prices are missing.** Decide yourself what is safe then. Prices for tomorrow are published
  in the early afternoon, so a window that starts earlier and ends tomorrow is `unknown` until then. A first run
  can also lack the early hours of a window that has already begun.
- **VAT:** Finnish prices include it, Swedish prices do not. Grid fees and electricity tax are never included.
- Prices are cached in `$XDG_CACHE_HOME/spot-switch` (or `~/.cache/spot-switch`). The source is asked at most every
  15 minutes, and only when prices are missing.

## Build

You need a C compiler, make, pkg-config and libcurl with its headers. `make` lists every target.

```sh
make build
make test
make install   # into ~/.local/bin; for all users: sudo make install PREFIX=/usr/local
```

`make test` needs no network, `make coverage` measures how much of the code it runs, and `make test-live` asks the
real price sources.

Tested on x86-64 Linux with glibc, and as a static binary on Alpine. The arm64 build has not been tried on a device.

### In a devcontainer

With Docker and VS Code, open the folder and choose *Reopen in Container*. The compiler, libcurl, clangd and the
checks are all inside. Run `build-static` and `try-home-assistant` outside it, as they need Docker.

## Use as a library

The core, `spot_plan.h` and `spot_plan.c`, needs only the C library: no network, files, clock or heap. Copy the two
files, fill an array with prices from anywhere and ask:

```c
spot_rule_t rule = {
	.kind = SPOT_RULE_CHEAPEST,
	.wanted_slots = 12, /* 3 hours of 15 minutes */
	.window_start_utc = window_start,
	.window_end_utc = window_end,
};
spot_answer_t answer = spot_decide(slots, slot_count, &rule, now);
if (answer.state == SPOT_ON)
{
	relay_on();
}
```

## Add a market

A market is a `spot_provider_t`: one function that lists the URLs and one that parses a response. Write them in
`src/provider_xx.c`, add the areas to the table in `src/provider.c`, and test with an example response in `tests/data`.
`src/provider_se.c` is a complete example.

## Price sources

- Finland: [porssisahko.net](https://porssisahko.net/api)
- Sweden: Elpriser tillhandahålls av [Elpriset just nu.se](https://www.elprisetjustnu.se)

## License

[MPL-2.0](LICENSE). `vendor/jsmn` is MIT. The static binary also contains curl, OpenSSL and musl, see
[THIRD_PARTY_LICENSES](THIRD_PARTY_LICENSES).
