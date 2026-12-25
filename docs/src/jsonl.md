JSON Lines
==========

SyMon can read timed words and print matches in [JSON Lines](https://jsonlines.org/),
where each line is a JSON object. The names of the fields and variables come
from the specification. Therefore, the formats are available only with `-n`.
They can be used independently, in any of the [modes](./modes.md).

```
symon -pnf spec.symon --input-format jsonl --output-format jsonl < log.jsonl
```

Input
-----

Consider the following specification:

```
var {
    file: string;
    limit: number;
    period: param;
}

signature put {
    name: string;
    size: number;
}

put(n, s | | file := n);
within (= period) {
    put(n, s | n == file && s > limit)
}
```

With `--input-format jsonl`, an event is given as follows:

```json
{"event": "put", "name": "a.txt", "size": 10, "time": 1.5}
{"event": "put", "name": "a.txt", "size": 20, "time": 4, "user": "alice"}
```

- `event` is the name of the event, and `time` is its timestamp. A `signature`
  cannot have fields of these names, or two fields of the same name.
- The other fields are matched with the `signature` by name. Their order does
  not matter, and fields that are not in the `signature` are ignored.
- Strings can have white spaces.
- In data-parametric and parametric timing modes, decimal numbers are read
  exactly.

SyMon reports the line number and stops if a line is not a JSON object, a field
is missing, duplicated, or of a wrong type, or the timestamps decrease. Events
without a `signature` follow `--unknown-events`.

Output
------

With `--output-format jsonl`, the result for the above input is as follows:

```json
{"time": 4, "index": 1, "values": {"file": "a.txt", "period": 2.5}, "constraints": ["limit < 20"]}
```

- `time` and `index` are the timestamp and the index of the last event of the
  match.
- `values` has the variables and timing parameters with a unique value. They must
  have different names.
- `constraints` has the constraints on the other variables and parameters. A
  match requires all of them. A variable in neither `values` nor `constraints`
  can have any value.

In data-parametric and parametric timing modes, numbers are exact. A number that
is not a finite decimal is a string of a fraction, such as `"1/3"`. In Boolean
mode, a number too large for double precision is the string `"inf"` or `"-inf"`,
and an undefined number is `"nan"`.

If the timed word is in the text format and a string is not valid UTF-8, the
invalid bytes are replaced with U+FFFD. Conversely, the text output shows control
characters in strings with escape sequences, such as `\n` and `\x00`.
