# Bitwise likelihood votes over QAIA endpoints

On the 520 archived frames, one-shot likelihood-weighted information-bit aggregation made more bit errors than submission 09's vote at all three tested temperatures. The output was formed from seven fixed candidates, the original vote and up to six distinct re-encoded terminal words. The selector assigned normalized likelihood weights to these candidates, chose each information bit by its weighted majority, and encoded the resulting information word. This uses the same terminal words as the maximum-likelihood selector.

| Arm | Public information-bit errors | Generated information-bit errors | Total frame errors |
| --- | ---: | ---: | ---: |
| Submission 09 vote | 5,362 | 1,701 | 358 |
| Likelihood selection with one-nat threshold | 5,568 | 1,810 | 348 |
| Bitwise vote, temperature 1 | 5,578 | 1,821 | 348 |
| Bitwise vote, temperature 4 | 5,560 | 1,818 | 348 |
| Bitwise vote, temperature 16 | 5,532 | 1,808 | 354 |

A higher temperature spreads weight across more endpoints. The largest tested temperature still made 277 more bit errors than the original vote. These were reused examples from one half-rate lane. This diagnostic leaves the original vote as the reference for the next new-trajectory experiment. Run `python3 diagnostic.py /path/to/archived-fixtures` with the original trace executable and the six archived cases. [Aggregate](result.json) · [Worker hashes](offhost.log)
