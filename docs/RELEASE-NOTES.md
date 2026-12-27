A small update after the first complete check on a laptop with an NVIDIA and an Intel graphics card.

**Which file?** `windows-x64.zip` for nearly every PC. Extract it, double-click `spacepixel.exe` and press **Start**. Windows may warn about an
unknown publisher, because the program is not signed: choose *More info*, then *Run anyway*. The [README](https://github.com/Bharath-5/spacepixel#readme) explains the results.

- **Fixed:** on a computer with two graphics cards, a run could use the other card than the one it named. The report always showed the right one.
- Two faults of Intel's Windows driver are now on the list of known faults: `stream_output` with Direct3D 12 and `tile_copies` with Direct3D 11.
- If a Direct3D driver drops the device, the report says why.

It has not run on an AMD graphics card yet, so reports from one are very welcome.

`SHA256SUMS.txt` is for checking downloads; you do not need it.
