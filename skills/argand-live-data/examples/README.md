# Examples

| Document | Shows | Run |
|---|---|---|
| `threshold.json` | a value bound to a gauge, a rule with hysteresis that changes a label when the value passes 80, and two scheduled writes standing in for a feed | `python3 skills/argand/scripts/look.py skills/argand-live-data/examples/threshold.json --sizes 60x9 --times 500,1500,2500` |

At 500 ms the gauge reads 20 and the label "normal"; at 1500 ms 55; at
2500 ms 91 and "over 80: draining".
[../references/history-and-replay.md](../references/history-and-replay.md)
uses the same document to show a snapshot restored and continued.
